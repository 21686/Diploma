#include "request_router.hpp"

#include "config_loader.hpp"

namespace webCore {

// ── Factory
// ─────────────────────────────────────────────────────────────────────

RequestRouterPtr RequestRouter::Create(const std::string& configDir) {
  const auto routerConfig = Config{
      .dbConfigPath = configDir + "/db_config.json",
      .grpcConfigPath = configDir + "/grpc_config.json",
  };
  return std::make_shared<RequestRouter>(routerConfig);
}

// ── Constructor
// ────────────────────────────────────────────────────────────────

RequestRouter::RequestRouter(const Config& config) {
  static auto logger = kvalog::CreateLogger("web", "RequestRouter");

  // Initialize auth service
  auto [authSvc, authErr] = AuthService::Create(config.dbConfigPath);
  if (authErr) {
    logger.Error("Failed to create AuthService: " + authErr->What());
  } else {
    this->authService = std::move(authSvc);
  }

  // Initialize profile service
  auto [profileSvc, profileErr] = ProfileService::Create(config.dbConfigPath);
  if (profileErr) {
    logger.Error("Failed to create ProfileService: " + profileErr->What());
  } else {
    this->profileService = std::move(profileSvc);
  }

  // Load gRPC config and initialize messenger + mail services
  auto [grpcLoader, grpcLoadErr] =
      config::ConfigLoader::Load(config.grpcConfigPath);
  if (grpcLoadErr) {
    logger.Error("Failed to load gRPC config: " + grpcLoadErr->What());
    return;
  }

  // Initialize messenger gRPC client
  auto [grpcAddress, grpcAddrErr] =
      grpcLoader.GetString("messenger_grpc_address");
  if (grpcAddrErr) {
    logger.Error("Failed to read messenger_grpc_address: " +
                 grpcAddrErr->What());
  } else {
    auto [messengerSvc, messengerErr] =
        messenger::MessengerService::Create(grpcAddress);
    if (messengerErr) {
      logger.Error("Failed to create MessengerService: " +
                   messengerErr->What());
    } else {
      this->messengerService = std::move(messengerSvc);
    }
  }

  // Initialize mail gRPC client
  auto [mailAddress, mailAddrErr] = grpcLoader.GetString("mail_grpc_address");
  if (mailAddrErr) {
    logger.Error("Failed to read mail_grpc_address: " + mailAddrErr->What());
  } else {
    auto [mailSvcInstance, mailErr] = mailSvc::MailService::Create(mailAddress);
    if (mailErr) {
      logger.Error("Failed to create MailService: " + mailErr->What());
    } else {
      this->mailService = std::move(mailSvcInstance);
    }
  }
}

// ── JSON Helpers
// ──────────────────────────────────────────────────────────────────

error RequestRouter::parseJsonBody(const std::string& body,
                                   nlohmann::json& outJson) {
  try {
    outJson = nlohmann::json::parse(body);
    return nullptr;
  } catch (const nlohmann::json::exception&) {
    return errors::New("Invalid JSON format");
  }
}

error RequestRouter::validateRequestType(const nlohmann::json& json,
                                         const std::string& expectedType) {
  if (!json.contains("requestType") || !json["requestType"].is_string()) {
    return errors::New("Missing or invalid 'requestType' field");
  }
  if (json["requestType"] != expectedType) {
    return errors::Errorf("Unexpected requestType: expected '{}'",
                          expectedType);
  }
  return nullptr;
}

void RequestRouter::writeError(crow::response& res, int code,
                               const std::string& message) {
  const nlohmann::json body = {{"error", message}};
  res.code = code;
  res.set_header("Content-Type", "application/json");
  res.body = body.dump();
}

void RequestRouter::writeJson(crow::response& res, int code,
                              const nlohmann::json& body) {
  res.code = code;
  res.set_header("Content-Type", "application/json");
  res.body = body.dump();
}

// ── Auth
// ────────────────────────────────────────────────────────────────────────

error RequestRouter::HandleAuthRequest(const crow::request& req,
                                       crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "AuthHandler");

  if (!this->authService) {
    this->writeError(res, 503, "Auth service unavailable");
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    logger.Warning("Failed to parse JSON in auth request");
    this->writeError(res, 400, "Invalid JSON");
    return nullptr;
  }

  err = this->validateRequestType(jsonBody, "authRequest");
  if (err) {
    logger.Warning(err->What());
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  auto [authResult, authErr] = this->authService->Authenticate(jsonBody);
  if (authErr) {
    logger.Error(authErr->What());
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["token"] = authResult.token;
  response["user_id"] = authResult.userId;
  response["full_name"] = authResult.fullName;

  logger.Info("Authentication successful for user_id=" +
              std::to_string(authResult.userId));
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Profile
// ────────────────────────────────────────────────────────────────────

error RequestRouter::HandleProfileRequest(const crow::request& req,
                                          crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "ProfileHandler");

  if (!this->profileService) {
    this->writeError(res, 503, "Profile service unavailable");
    return nullptr;
  }

  const auto userIdStr = req.url_params.get("user_id");
  if (!userIdStr) {
    this->writeError(res, 400, "Missing query parameter: user_id");
    return nullptr;
  }

  int32_t userId = 0;
  try {
    userId = static_cast<int32_t>(std::stoi(userIdStr));
  } catch (...) {
    this->writeError(res, 400, "Invalid user_id parameter");
    return nullptr;
  }

  auto [profileData, profileErr] = this->profileService->GetProfile(userId);
  if (profileErr) {
    logger.Error("Profile load failed: " + profileErr->What());
    this->writeError(res, 404, profileErr->What());
    return nullptr;
  }

  logger.Info("Profile returned for user_id=" + std::to_string(userId));
  this->writeJson(res, 200, profileData);
  return nullptr;
}

// ── Messenger: Send
// ─────────────────────────────────────────────────────────────────

error RequestRouter::HandleMessengerSend(const crow::request& req,
                                         crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "MessengerSendHandler");

  if (!this->messengerService) {
    this->writeError(res, 503, "Messenger service unavailable");
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    logger.Warning("Failed to parse JSON: " + err->What());
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  err = this->validateRequestType(jsonBody, "sendMessage");
  if (err) {
    logger.Warning(err->What());
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  auto [messageId, sentAt, sendErr] =
      this->messengerService->SendMessage(jsonBody);
  if (sendErr) {
    logger.Error("Send failed: " + sendErr->What());
    this->writeError(res, 500, sendErr->What());
    return nullptr;
  }

  logger.Info("Message sent, id=" + std::to_string(messageId));
  nlohmann::json response = nlohmann::json::object();
  response["message_id"] = messageId;
  response["sent_at"] = sentAt;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Messenger: History
// ────────────────────────────────────────────────────────────

error RequestRouter::HandleMessengerHistory(const crow::request& req,
                                            crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "MessengerHistoryHandler");

  if (!this->messengerService) {
    this->writeError(res, 503, "Messenger service unavailable");
    return nullptr;
  }

  const auto chatIdStr = req.url_params.get("chat_id");
  const auto limitStr = req.url_params.get("limit");
  const auto offsetStr = req.url_params.get("offset");
  const auto afterMessageStr = req.url_params.get("after_message_id");

  if (!chatIdStr) {
    this->writeError(res, 400, "Missing query parameter: chat_id");
    return nullptr;
  }

  const auto chatId = static_cast<int32_t>(std::stoi(chatIdStr));
  const auto limit =
      limitStr ? static_cast<int32_t>(std::stoi(limitStr)) : int32_t{50};
  const auto offset =
      offsetStr ? static_cast<int32_t>(std::stoi(offsetStr)) : int32_t{0};
  const auto afterMessage =
      afterMessageStr ? static_cast<int64_t>(std::stoll(afterMessageStr))
                      : int64_t{0};

  auto [messages, histErr] =
      this->messengerService->GetHistory(chatId, limit, offset, afterMessage);
  if (histErr) {
    logger.Error("History load failed: " + histErr->What());
    this->writeError(res, 500, histErr->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["messages"] = messages;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Mail: Send
// ────────────────────────────────────────────────────────────────────
error RequestRouter::HandleMailSend(const crow::request& req,
                                    crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "MailSendHandler");

  if (!this->mailService) {
    this->writeError(res, 503, "Mail service unavailable");
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    logger.Warning("Failed to parse JSON: " + err->What());
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  // Нормализуем вложения: клиент может прислать как массив ["f1","f2"],
  // так и одиночную строку. Всегда сохраняем JSON-массив в attached_file.
  if (jsonBody.contains("attached_files") &&
      jsonBody["attached_files"].is_array()) {
    // Несколько файлов: сериализуем массив в строку
    jsonBody["attached_file"] = jsonBody["attached_files"].dump();
  } else if (jsonBody.contains("attached_file") &&
             jsonBody["attached_file"].is_string()) {
    // Одиночный файл: оборачиваем в массив для единообразия
    const auto single = jsonBody["attached_file"].get<std::string>();
    if (!single.empty() && single.front() != '[') {
      jsonBody["attached_file"] = nlohmann::json::array({single}).dump();
    }
  } else {
    jsonBody["attached_file"] = "[]";
  }

  auto [mailId, sentAt, sendErr] = this->mailService->SendMail(jsonBody);
  if (sendErr) {
    logger.Error("Mail send failed: " + sendErr->What());
    this->writeError(res, 500, sendErr->What());
    return nullptr;
  }

  logger.Info("Mail sent, id=" + std::to_string(mailId));
  nlohmann::json response = nlohmann::json::object();
  response["mail_id"] = mailId;
  response["sent_at"] = sentAt;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Mail: List
// ────────────────────────────────────────────────────────────────────

error RequestRouter::HandleMailList(const crow::request& req,
                                    crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "MailListHandler");

  if (!this->mailService) {
    this->writeError(res, 503, "Mail service unavailable");
    return nullptr;
  }

  const auto userIdStr = req.url_params.get("user_id");
  const auto folderIdStr = req.url_params.get("folder_id");
  const auto limitStr = req.url_params.get("limit");
  const auto offsetStr = req.url_params.get("offset");

  if (!userIdStr) {
    this->writeError(res, 400, "Missing query parameter: user_id");
    return nullptr;
  }

  int32_t userId = 0;
  try {
    userId = static_cast<int32_t>(std::stoi(userIdStr));
  } catch (...) {
    this->writeError(res, 400, "Invalid user_id parameter");
    return nullptr;
  }

  const auto folderId =
      folderIdStr ? static_cast<int64_t>(std::stoll(folderIdStr)) : int64_t{0};
  const auto limit =
      limitStr ? static_cast<int32_t>(std::stoi(limitStr)) : int32_t{50};
  const auto offset =
      offsetStr ? static_cast<int32_t>(std::stoi(offsetStr)) : int32_t{0};

  auto [mails, listErr] =
      this->mailService->GetMails(userId, folderId, limit, offset);
  if (listErr) {
    logger.Error("Mail list failed: " + listErr->What());
    this->writeError(res, 500, listErr->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["mails"] = mails;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Mail: Delete
// ──────────────────────────────────────────────────────────────────

error RequestRouter::HandleMailDelete(const crow::request& req,
                                      crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "MailDeleteHandler");

  if (!this->mailService) {
    this->writeError(res, 503, "Mail service unavailable");
    return nullptr;
  }

  const auto mailIdStr = req.url_params.get("mail_id");
  if (!mailIdStr) {
    this->writeError(res, 400, "Missing query parameter: mail_id");
    return nullptr;
  }

  int64_t mailId = 0;
  try {
    mailId = static_cast<int64_t>(std::stoll(mailIdStr));
  } catch (...) {
    this->writeError(res, 400, "Invalid mail_id parameter");
    return nullptr;
  }

  const auto err = this->mailService->DeleteMail(mailId);
  if (err) {
    logger.Error("Mail delete failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  logger.Info("Mail deleted: id=" + std::to_string(mailId));
  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Mail: Move
// ────────────────────────────────────────────────────────────────────

error RequestRouter::HandleMailMove(const crow::request& req,
                                    crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "MailMoveHandler");

  if (!this->mailService) {
    this->writeError(res, 503, "Mail service unavailable");
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("mail_id") || !jsonBody.contains("folder_id")) {
    this->writeError(res, 400,
                     "Missing fields: mail_id and folder_id required");
    return nullptr;
  }

  const auto mailId = jsonBody["mail_id"].get<int64_t>();
  const auto folderId = jsonBody["folder_id"].get<int64_t>();

  err = this->mailService->MoveMail(mailId, folderId);
  if (err) {
    logger.Error("Mail move failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Mail: Mark Read
// ───────────────────────────────────────────────────────────────

error RequestRouter::HandleMailMarkRead(const crow::request& req,
                                        crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "MailMarkReadHandler");

  if (!this->mailService) {
    this->writeError(res, 503, "Mail service unavailable");
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("mail_id")) {
    this->writeError(res, 400, "Missing field: mail_id");
    return nullptr;
  }

  const auto mailId = jsonBody["mail_id"].get<int64_t>();

  err = this->mailService->MarkRead(mailId);
  if (err) {
    logger.Error("MarkRead failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Mail: Folders — Get
// ───────────────────────────────────────────────────────────

error RequestRouter::HandleMailGetFolders(const crow::request& req,
                                          crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "MailFoldersHandler");

  if (!this->mailService) {
    this->writeError(res, 503, "Mail service unavailable");
    return nullptr;
  }

  const auto userIdStr = req.url_params.get("user_id");
  if (!userIdStr) {
    this->writeError(res, 400, "Missing query parameter: user_id");
    return nullptr;
  }

  int32_t userId = 0;
  try {
    userId = static_cast<int32_t>(std::stoi(userIdStr));
  } catch (...) {
    this->writeError(res, 400, "Invalid user_id parameter");
    return nullptr;
  }

  auto [folders, foldersErr] = this->mailService->GetFolders(userId);
  if (foldersErr) {
    logger.Error("GetFolders failed: " + foldersErr->What());
    this->writeError(res, 500, foldersErr->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["folders"] = folders;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Mail: Folders — Create
// ────────────────────────────────────────────────────────

error RequestRouter::HandleMailCreateFolder(const crow::request& req,
                                            crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "MailCreateFolderHandler");

  if (!this->mailService) {
    this->writeError(res, 503, "Mail service unavailable");
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("user_id") || !jsonBody.contains("name")) {
    this->writeError(res, 400, "Missing fields: user_id and name required");
    return nullptr;
  }

  const auto userId = jsonBody["user_id"].get<int32_t>();
  const auto name = jsonBody["name"].get<std::string>();

  auto [folderId, createErr] = this->mailService->CreateFolder(userId, name);
  if (createErr) {
    logger.Error("CreateFolder failed: " + createErr->What());
    this->writeError(res, 500, createErr->What());
    return nullptr;
  }

  logger.Info("Folder created: id=" + std::to_string(folderId));
  nlohmann::json response = nlohmann::json::object();
  response["folder_id"] = folderId;
  this->writeJson(res, 201, response);
  return nullptr;
}

// ── Mail: Folders — Rename
// ────────────────────────────────────────────────────────

error RequestRouter::HandleMailRenameFolder(const crow::request& req,
                                            crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "MailRenameFolderHandler");

  if (!this->mailService) {
    this->writeError(res, 503, "Mail service unavailable");
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("folder_id") || !jsonBody.contains("new_name")) {
    this->writeError(res, 400,
                     "Missing fields: folder_id and new_name required");
    return nullptr;
  }

  const auto folderId = jsonBody["folder_id"].get<int64_t>();
  const auto newName = jsonBody["new_name"].get<std::string>();

  err = this->mailService->RenameFolder(folderId, newName);
  if (err) {
    logger.Error("RenameFolder failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Mail: Folders — Delete
// ────────────────────────────────────────────────────────

error RequestRouter::HandleMailDeleteFolder(const crow::request& req,
                                            crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "MailDeleteFolderHandler");

  if (!this->mailService) {
    this->writeError(res, 503, "Mail service unavailable");
    return nullptr;
  }

  const auto folderIdStr = req.url_params.get("folder_id");
  if (!folderIdStr) {
    this->writeError(res, 400, "Missing query parameter: folder_id");
    return nullptr;
  }

  int64_t folderId = 0;
  try {
    folderId = static_cast<int64_t>(std::stoll(folderIdStr));
  } catch (...) {
    this->writeError(res, 400, "Invalid folder_id parameter");
    return nullptr;
  }

  const auto err = this->mailService->DeleteFolder(folderId);
  if (err) {
    logger.Error("DeleteFolder failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

}  // namespace webCore