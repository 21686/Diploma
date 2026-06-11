#include "request_router.hpp"

#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>

#include "config_loader.hpp"

namespace webCore {

namespace policy {
inline constexpr auto MinPasswordLength = 4;
}  // namespace policy

namespace {

int hexDigit(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return 10 + (c - 'a');
  }
  if (c >= 'A' && c <= 'F') {
    return 10 + (c - 'A');
  }
  return -1;
}

std::string percentDecode(const std::string& raw) {
  std::string out;
  out.reserve(raw.size());
  for (std::size_t i = 0; i < raw.size(); ++i) {
    if (raw[i] == '%' && i + 2 < raw.size()) {
      const auto h = hexDigit(raw[i + 1]);
      const auto l = hexDigit(raw[i + 2]);
      if (h >= 0 && l >= 0) {
        out.push_back(static_cast<char>((h << 4) | l));
        i += 2;
        continue;
      }
    }
    out.push_back(raw[i]);
  }
  return out;
}

std::string stripDirComponents(std::string name) {
  const auto lastSlash = name.find_last_of("/\\");
  if (lastSlash != std::string::npos) {
    name = name.substr(lastSlash + 1);
  }
  return name;
}

// Percent-encodes a string for the RFC 5987 `filename*` parameter.
// Only unreserved attr-chars are left as-is, everything else (including
// UTF-8 multibyte sequences) is encoded as %XX.
std::string percentEncodeRfc5987(const std::string& raw) {
  static const char* hex = "0123456789ABCDEF";
  std::string out;
  out.reserve(raw.size() * 3);
  for (const unsigned char c : raw) {
    const bool unreserved =
        (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~';
    if (unreserved) {
      out.push_back(static_cast<char>(c));
    } else {
      out.push_back('%');
      out.push_back(hex[c >> 4]);
      out.push_back(hex[c & 0x0F]);
    }
  }
  return out;
}

// Builds an RFC 6266 Content-Disposition header value that survives
// non-ASCII (e.g. Cyrillic) filenames in every browser: an ASCII-safe
// `filename` fallback plus the RFC 5987 `filename*=UTF-8''…` form.
std::string attachmentContentDisposition(const std::string& fileName) {
  std::string asciiFallback;
  asciiFallback.reserve(fileName.size());
  bool hasNonAscii = false;
  for (const unsigned char c : fileName) {
    if (c >= 0x20 && c < 0x7F && c != '"' && c != '\\') {
      asciiFallback.push_back(static_cast<char>(c));
    } else {
      hasNonAscii = true;
    }
  }
  if (asciiFallback.empty()) {
    asciiFallback = "file";
  }
  if (!hasNonAscii) {
    return "attachment; filename=\"" + asciiFallback + "\"";
  }
  return "attachment; filename=\"" + asciiFallback + "\"; filename*=UTF-8''" +
         percentEncodeRfc5987(fileName);
}

// Returns true when the filename came from a multipart header that did not
// carry any meaningful original name. Used as a hint to fall back to the
// `original_name` form field provided by the client.
bool isGenericUploadName(const std::string& name) {
  if (name.empty()) {
    return true;
  }
  return name == "upload" || name == "untitled" || name == "blob" ||
         name == "attachment";
}

// Maps a Content-Type to a reasonable file extension when no filename
// is available. Returns empty string if mapping is unknown — caller must
// still produce a best-effort fallback.
std::string extensionFromContentType(const std::string& contentType) {
  // Strip parameters: "image/png; charset=..." -> "image/png"
  auto mime = contentType;
  if (const auto semi = mime.find(';'); semi != std::string::npos) {
    mime = mime.substr(0, semi);
  }
  // Trim whitespace
  while (!mime.empty() && (mime.back() == ' ' || mime.back() == '\t')) {
    mime.pop_back();
  }
  std::size_t start = 0;
  while (start < mime.size() && (mime[start] == ' ' || mime[start] == '\t')) {
    ++start;
  }
  mime = mime.substr(start);

  // Lowercase for comparison
  std::string lower;
  lower.reserve(mime.size());
  for (const auto c : mime) {
    lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  }

  static const std::pair<const char*, const char*> kMap[] = {
      {"image/png", ".png"},        {"image/jpeg", ".jpg"},
      {"image/jpg", ".jpg"},        {"image/gif", ".gif"},
      {"image/webp", ".webp"},      {"image/svg+xml", ".svg"},
      {"image/bmp", ".bmp"},        {"image/heic", ".heic"},
      {"application/pdf", ".pdf"},  {"text/plain", ".txt"},
      {"text/html", ".html"},       {"text/csv", ".csv"},
      {"application/zip", ".zip"},  {"application/json", ".json"},
      {"application/msword", ".doc"},
      {"application/vnd.openxmlformats-officedocument.wordprocessingml.document",
       ".docx"},
      {"application/vnd.ms-excel", ".xls"},
      {"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet",
       ".xlsx"},
      {"application/vnd.ms-powerpoint", ".ppt"},
      {"application/vnd.openxmlformats-officedocument.presentationml.presentation",
       ".pptx"},
      {"audio/mpeg", ".mp3"},       {"audio/ogg", ".ogg"},
      {"audio/wav", ".wav"},        {"video/mp4", ".mp4"},
      {"video/webm", ".webm"},
  };
  for (const auto& [m, ext] : kMap) {
    if (lower == m) {
      return ext;
    }
  }
  return "";
}

// Reads the Content-Type header from a multipart part. Returns empty string
// if not present.
std::string partContentType(const crow::multipart::part& part) {
  const auto it = part.headers.find("Content-Type");
  if (it == part.headers.end()) {
    return "";
  }
  return it->second.value;
}

// Extracts the original filename (with extension) from a multipart part's
// Content-Disposition. Prefers RFC 5987 `filename*` when present and
// percent-decodes it. Falls back to "upload" only if nothing is provided.
std::string extractMultipartFilename(const crow::multipart::part& part) {
  const auto cdIt = part.headers.find("Content-Disposition");
  if (cdIt == part.headers.end()) {
    return "upload";
  }
  const auto& params = cdIt->second.params;

  const auto starIt = params.find("filename*");
  if (starIt != params.end() && !starIt->second.empty()) {
    auto raw = starIt->second;
    const auto marker = raw.find("''");
    if (marker != std::string::npos) {
      raw = raw.substr(marker + 2);
    }
    auto decoded = percentDecode(raw);
    decoded = stripDirComponents(std::move(decoded));
    if (!decoded.empty()) {
      return decoded;
    }
  }

  const auto nameIt = params.find("filename");
  if (nameIt != params.end() && !nameIt->second.empty()) {
    auto fileName = stripDirComponents(nameIt->second);
    if (!fileName.empty()) {
      return fileName;
    }
  }
  return "upload";
}

// Resolves the original filename. Prefers the explicit `original_name` form
// field (the client always sets it from File.name) over the multipart
// Content-Disposition header — Crow's parser sometimes loses the latter after
// a preceding binary part, and mobile WebViews (Capacitor, Tauri WKWebView)
// substitute "untitled"/"blob"/"upload" in the header. Only when neither
// source yields a real name do we fall back to the header's value (typically
// "upload"), which the caller turns into a synthetic "attachment_<ts>.<ext>".
std::string resolveOriginalFilename(const crow::multipart::part& filePart,
                                    const crow::multipart::part& originalNamePart) {
  auto formName = stripDirComponents(originalNamePart.body);
  if (!formName.empty() && !isGenericUploadName(formName)) {
    return formName;
  }
  auto headerName = extractMultipartFilename(filePart);
  return headerName;
}

}  // namespace

// ── Factory
// ─────────────────────────────────────────────────────────────────────

RequestRouterPtr RequestRouter::Create(const std::string& configDir) {
  const auto routerConfig = Config{
      .dbConfigPath = configDir + "/db_config.json",
      .grpcConfigPath = configDir + "/grpc_config.json",
      .webConfigPath = configDir + "/web_config.json",
  };
  return std::make_shared<RequestRouter>(routerConfig);
}

// ── Constructor
// ────────────────────────────────────────────────────────────────

RequestRouter::RequestRouter(const Config& config) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "RequestRouter";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  // Initialize auth service
  auto [authSvc, authErr] = AuthService::Create(config.dbConfigPath);
  if (authErr) {
    logger->Error("Failed to create AuthService: " + authErr->What());
  } else {
    this->authService = std::move(authSvc);
  }

  // Initialize profile service
  auto [profileSvc, profileErr] = ProfileService::Create(config.dbConfigPath);
  if (profileErr) {
    logger->Error("Failed to create ProfileService: " + profileErr->What());
  } else {
    this->profileService = std::move(profileSvc);
  }

  // Load gRPC config and initialize messenger + mail services
  auto [grpcLoader, grpcLoadErr] =
      config::ConfigLoader::Load(config.grpcConfigPath);
  if (grpcLoadErr) {
    logger->Error("Failed to load gRPC config: " + grpcLoadErr->What());
    return;
  }

  // Initialize messenger gRPC client
  auto [grpcAddress, grpcAddrErr] =
      grpcLoader.GetString("messenger_grpc_address");
  if (grpcAddrErr) {
    logger->Error("Failed to read messenger_grpc_address: " +
                  grpcAddrErr->What());
  } else {
    auto [messengerSvc, messengerErr] =
        messenger::MessengerService::Create(grpcAddress, config.dbConfigPath);
    if (messengerErr) {
      logger->Error("Failed to create MessengerService: " +
                    messengerErr->What());
    } else {
      this->messengerService = std::move(messengerSvc);
    }
  }

  // Initialize mail gRPC client
  auto [mailAddress, mailAddrErr] = grpcLoader.GetString("mail_grpc_address");
  if (mailAddrErr) {
    logger->Error("Failed to read mail_grpc_address: " + mailAddrErr->What());
  } else {
    auto [mailSvcInstance, mailErr] = mailSvc::MailService::Create(mailAddress);
    if (mailErr) {
      logger->Error("Failed to create MailService: " + mailErr->What());
    } else {
      this->mailService = std::move(mailSvcInstance);
    }
  }

  // Initialize file manager gRPC client
  auto [fileMgrAddress, fileMgrAddrErr] =
      grpcLoader.GetString("file_manager_grpc_address");
  if (fileMgrAddrErr) {
    logger->Error("Failed to read file_manager_grpc_address: " +
                  fileMgrAddrErr->What());
  } else {
    auto [fileMgrSvc, fileMgrErr] =
        fileMgr::FileManagerService::Create(fileMgrAddress);
    if (fileMgrErr) {
      logger->Error("Failed to create FileManagerService: " +
                    fileMgrErr->What());
    } else {
      this->fileManagerService = std::move(fileMgrSvc);
    }
  }

  // Initialize board gRPC client
  auto [boardAddress, boardAddrErr] =
      grpcLoader.GetString("board_grpc_address");
  if (boardAddrErr) {
    logger->Error("Failed to read board_grpc_address: " + boardAddrErr->What());
  } else {
    auto [boardSvcInstance, boardErr] =
        boardSvc::BoardService::Create(boardAddress);
    if (boardErr) {
      logger->Error("Failed to create BoardService: " + boardErr->What());
    } else {
      this->boardService = std::move(boardSvcInstance);
    }
  }

  // Initialize calendar gRPC client
  auto [calendarAddress, calendarAddrErr] =
      grpcLoader.GetString("calendar_grpc_address");
  if (calendarAddrErr) {
    logger->Error("Failed to read calendar_grpc_address: " +
                  calendarAddrErr->What());
  } else {
    auto [calendarSvcInstance, calendarErr] =
        calendarSvc::CalendarService::Create(calendarAddress);
    if (calendarErr) {
      logger->Error("Failed to create CalendarService: " + calendarErr->What());
    } else {
      this->calendarService = std::move(calendarSvcInstance);
    }
  }

  // Initialize telemost gRPC client
  auto [teleMostAddress, teleMostAddrErr] =
      grpcLoader.GetString("telemost_grpc_address");
  if (teleMostAddrErr) {
    logger->Error("Failed to read telemost_grpc_address: " +
                  teleMostAddrErr->What());
  } else {
    auto [teleMostSvcInstance, teleMostErr] =
        teleMostSvc::TeleMostService::Create(teleMostAddress);
    if (teleMostErr) {
      logger->Error("Failed to create TeleMostService: " + teleMostErr->What());
    } else {
      this->teleMostService = std::move(teleMostSvcInstance);
    }
  }

  // Load storage root from web config
  auto [webLoader, webLoadErr] =
      config::ConfigLoader::Load(config.webConfigPath);
  if (webLoadErr) {
    logger->Error("Failed to load web config: " + webLoadErr->What());
  } else {
    auto [storageRoot, storageRootErr] = webLoader.GetString("storage_root");
    if (storageRootErr) {
      logger->Error("Failed to read storage_root: " + storageRootErr->What());
    } else {
      this->storageRoot_ = storageRoot;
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

// ── Auth helpers
// ────────────────────────────────────────────────────────────────

std::tuple<int32_t, error> RequestRouter::requireAuth(
    const crow::request& req) {
  if (!this->authService) {
    return {0, errors::New("Auth service unavailable")};
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.empty() || authHeader.size() < 8 ||
      authHeader.substr(0, 7) != "Bearer ") {
    return {0, errors::New("Missing or invalid Authorization header")};
  }

  const auto token = authHeader.substr(7);
  auto [employeeId, fullName, tokenErr] = this->authService->ValidateToken(token);
  if (tokenErr) {
    return {0, errors::Wrap(tokenErr, "Authentication failed")};
  }

  return {employeeId, nullptr};
}

// ── Auth
// ────────────────────────────────────────────────────────────────────────

error RequestRouter::HandleAuthRequest(const crow::request& req,
                                       crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "AuthHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->authService) {
    this->writeError(res, 503, "Auth service unavailable");
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    logger->Warning("Failed to parse JSON in auth request");
    this->writeError(res, 400, "Invalid JSON");
    return nullptr;
  }

  err = this->validateRequestType(jsonBody, "authRequest");
  if (err) {
    logger->Warning(err->What());
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  auto [authResult, authErr] = this->authService->Authenticate(jsonBody);
  if (authErr) {
    logger->Error(authErr->What());
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["token"] = authResult.token;
  response["user_id"] = authResult.userId;
  response["full_name"] = authResult.fullName;

  logger->Info("Authentication successful for user_id=" +
               std::to_string(authResult.userId));
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Profile
// ────────────────────────────────────────────────────────────────────

error RequestRouter::HandleProfileRequest(const crow::request& req,
                                          crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "ProfileHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->profileService) {
    this->writeError(res, 503, "Profile service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  auto [profileData, profileErr] = this->profileService->GetProfile(userId);
  if (profileErr) {
    logger->Error("Profile load failed: " + profileErr->What());
    this->writeError(res, 404, profileErr->What());
    return nullptr;
  }

  logger->Info("Profile returned for user_id=" + std::to_string(userId));
  this->writeJson(res, 200, profileData);
  return nullptr;
}

// ── Profile: Change Password
// ─────────────────────────────────────────────────

error RequestRouter::HandleProfileChangePassword(const crow::request& req,
                                                 crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "ChangePasswordHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->profileService) {
    this->writeError(res, 503, "Profile service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json body;
  try {
    body = nlohmann::json::parse(req.body);
  } catch (...) {
    this->writeError(res, 400, "Invalid JSON body");
    return nullptr;
  }

  if (!body.contains("current_password") || !body.contains("new_password")) {
    this->writeError(res, 400, "Missing required fields");
    return nullptr;
  }

  const auto currentPassword = body["current_password"].get<std::string>();
  const auto newPassword = body["new_password"].get<std::string>();

  if (newPassword.size() < policy::MinPasswordLength) {
    this->writeError(res, 400, "Новый пароль должен быть не короче 4 символов");
    return nullptr;
  }

  const auto err = this->profileService->ChangePassword(userId, currentPassword,
                                                        newPassword);
  if (err) {
    logger->Warning("ChangePassword failed for user_id=" +
                    std::to_string(userId) + ": " + err->What());
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  logger->Info("Password changed for user_id=" + std::to_string(userId));
  this->writeJson(res, 200, nlohmann::json{{"ok", true}});
  return nullptr;
}

// ── Messenger: Send
// ─────────────────────────────────────────────────────────────────

error RequestRouter::HandleMessengerSend(const crow::request& req,
                                         crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MessengerSendHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->messengerService) {
    this->writeError(res, 503, "Messenger service unavailable");
    return nullptr;
  }

  auto [authedUserId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    logger->Warning("Failed to parse JSON: " + err->What());
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  err = this->validateRequestType(jsonBody, "sendMessage");
  if (err) {
    logger->Warning(err->What());
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  // Sender всегда из сессии — нельзя отправлять сообщения от имени другого
  jsonBody["sender_id"] = authedUserId;

  auto [messageId, sentAt, sendErr] =
      this->messengerService->SendMessage(jsonBody);
  if (sendErr) {
    logger->Error("Send failed: " + sendErr->What());
    this->writeError(res, 500, sendErr->What());
    return nullptr;
  }

  logger->Info("Message sent, id=" + std::to_string(messageId));
  nlohmann::json response = nlohmann::json::object();
  response["message_id"] = messageId;
  response["sent_at"] = sentAt;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Messenger: Edit (в течение 30 минут с момента отправки)
// ────────────────────────────────────────────

error RequestRouter::HandleMessengerEdit(const crow::request& req,
                                         crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MessengerEditHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->messengerService) {
    this->writeError(res, 503, "Messenger service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("message_id") || !jsonBody.contains("text_content")) {
    this->writeError(res, 400,
                     "Missing required fields: message_id, text_content");
    return nullptr;
  }
  if (!jsonBody["message_id"].is_number_integer() ||
      !jsonBody["text_content"].is_string()) {
    this->writeError(res, 400, "Invalid field types");
    return nullptr;
  }

  const auto messageId = jsonBody["message_id"].get<int64_t>();
  const auto newText = jsonBody["text_content"].get<std::string>();

  auto [editedAt, editErr] =
      this->messengerService->EditMessage(messageId, userId, newText);
  if (editErr) {
    logger->Warning("EditMessage failed: " + editErr->What());
    this->writeError(res, 403, editErr->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["message_id"] = messageId;
  response["edited_at"] = editedAt;
  response["text_content"] = newText;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Messenger: History
// ────────────────────────────────────────────────────────────

error RequestRouter::HandleMessengerHistory(const crow::request& req,
                                            crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MessengerHistoryHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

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
    logger->Error("History load failed: " + histErr->What());
    this->writeError(res, 500, histErr->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["messages"] = messages;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Messenger: List Chats
// ────────────────────────────────────────────────────────

error RequestRouter::HandleMessengerListChats(const crow::request& req,
                                              crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MessengerListChatsHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->profileService) {
    this->writeError(res, 503, "Profile service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  auto [chats, err] = this->profileService->ListUserChats(userId);
  if (err) {
    logger->Error("ListUserChats failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["chats"] = chats;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Messenger: Create Chat
// ───────────────────────────────────────────────

error RequestRouter::HandleMessengerCreateChat(const crow::request& req,
                                               crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MessengerCreateChatHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->profileService) {
    this->writeError(res, 503, "Profile service unavailable");
    return nullptr;
  }

  auto [creatorId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    logger->Warning("Failed to parse JSON: " + err->What());
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("name") || !jsonBody["name"].is_string()) {
    this->writeError(res, 400, "Missing required field: name");
    return nullptr;
  }

  const auto name = jsonBody["name"].get<std::string>();

  std::vector<int32_t> memberIds;
  if (jsonBody.contains("member_ids") && jsonBody["member_ids"].is_array()) {
    for (const auto & idVal : jsonBody["member_ids"]) {
      if (idVal.is_number_integer()) {
        memberIds.push_back(idVal.get<int32_t>());
      }
    }
  }

  auto [chatId, createErr] =
      this->profileService->CreateChat(name, creatorId, memberIds);
  if (createErr) {
    logger->Error("CreateChat failed: " + createErr->What());
    this->writeError(res, 500, createErr->What());
    return nullptr;
  }

  logger->Info("Chat created id=" + std::to_string(chatId));
  nlohmann::json response = nlohmann::json::object();
  response["chat_id"] = chatId;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Mail: Send
// ────────────────────────────────────────────────────────────────────
error RequestRouter::HandleMailSend(const crow::request& req,
                                    crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MailSendHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->mailService) {
    this->writeError(res, 503, "Mail service unavailable");
    return nullptr;
  }

  auto [authedUserId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    logger->Warning("Failed to parse JSON: " + err->What());
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  // Sender всегда берётся из аутентифицированной сессии — нельзя отправлять
  // письмо от имени другого пользователя.
  jsonBody["sender_id"] = authedUserId;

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
    logger->Error("Mail send failed: " + sendErr->What());
    this->writeError(res, 500, sendErr->What());
    return nullptr;
  }

  logger->Info("Mail sent, id=" + std::to_string(mailId));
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
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MailListHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->mailService) {
    this->writeError(res, 503, "Mail service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  const auto folderIdStr = req.url_params.get("folder_id");
  const auto limitStr = req.url_params.get("limit");
  const auto offsetStr = req.url_params.get("offset");

  const auto folderId =
      folderIdStr ? static_cast<int64_t>(std::stoll(folderIdStr)) : int64_t{0};
  const auto limit =
      limitStr ? static_cast<int32_t>(std::stoi(limitStr)) : int32_t{50};
  const auto offset =
      offsetStr ? static_cast<int32_t>(std::stoi(offsetStr)) : int32_t{0};

  auto [mails, listErr] =
      this->mailService->GetMails(userId, folderId, limit, offset);
  if (listErr) {
    logger->Error("Mail list failed: " + listErr->What());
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
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MailDeleteHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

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
    logger->Error("Mail delete failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  logger->Info("Mail deleted: id=" + std::to_string(mailId));
  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Mail: Move
// ────────────────────────────────────────────────────────────────────

error RequestRouter::HandleMailMove(const crow::request& req,
                                    crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MailMoveHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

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
    logger->Error("Mail move failed: " + err->What());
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
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MailMarkReadHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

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
    logger->Error("MarkRead failed: " + err->What());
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
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MailFoldersHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->mailService) {
    this->writeError(res, 503, "Mail service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  auto [folders, foldersErr] = this->mailService->GetFolders(userId);
  if (foldersErr) {
    logger->Error("GetFolders failed: " + foldersErr->What());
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
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MailCreateFolderHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->mailService) {
    this->writeError(res, 503, "Mail service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("name")) {
    this->writeError(res, 400, "Missing field: name");
    return nullptr;
  }

  const auto name = jsonBody["name"].get<std::string>();

  auto [folderId, createErr] = this->mailService->CreateFolder(userId, name);
  if (createErr) {
    logger->Error("CreateFolder failed: " + createErr->What());
    this->writeError(res, 500, createErr->What());
    return nullptr;
  }

  logger->Info("Folder created: id=" + std::to_string(folderId));
  nlohmann::json response = nlohmann::json::object();
  response["folder_id"] = folderId;
  this->writeJson(res, 201, response);
  return nullptr;
}

// ── Mail: Folders — Rename
// ────────────────────────────────────────────────────────

error RequestRouter::HandleMailRenameFolder(const crow::request& req,
                                            crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MailRenameFolderHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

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
    logger->Error("RenameFolder failed: " + err->What());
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
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "MailDeleteFolderHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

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
    logger->Error("DeleteFolder failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── File Manager: Folders (user)
// ───────────────────────────────────────────────

error RequestRouter::HandleFileFolders(const crow::request& req,
                                       crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "FileFoldersHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  auto [folders, err] = this->fileManagerService->GetAccessibleFolders(userId);
  if (err) {
    logger->Error("GetAccessibleFolders failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["folders"] = folders;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── File Manager: Folder Contents (user)
// ────────────────────────────────────────

error RequestRouter::HandleFileContents(const crow::request& req,
                                        crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "FileContentsHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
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

  auto [contents, err] =
      this->fileManagerService->GetFolderContents(folderId, userId);
  if (err) {
    logger->Error("GetFolderContents failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  this->writeJson(res, 200, contents);
  return nullptr;
}

// ── File Manager: Upload (user)
// ──────────────────────────────────────────────

error RequestRouter::HandleFileUpload(const crow::request& req,
                                      crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "FileUploadHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  if (this->storageRoot_.empty()) {
    this->writeError(res, 503, "Storage root not configured");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  // Parse multipart form data
  crow::multipart::message mp(req);

  const auto folderIdPart = mp.get_part_by_name("folder_id");
  const auto filePart = mp.get_part_by_name("file");

  if (folderIdPart.body.empty()) {
    this->writeError(res, 400,
                     "Multipart fields required: file, folder_id");
    return nullptr;
  }

  int64_t folderId = 0;
  try {
    folderId = static_cast<int64_t>(std::stoll(folderIdPart.body));
  } catch (...) {
    this->writeError(res, 400, "Invalid folder_id");
    return nullptr;
  }

  // Extract original filename: prefer Content-Disposition, fall back to the
  // `original_name` FormData field (mobile WebViews sometimes strip the real
  // filename and pass "untitled"/"blob" in the multipart header).
  const auto originalNamePart = mp.get_part_by_name("original_name");
  auto fileName = resolveOriginalFilename(filePart, originalNamePart);

  // Если имя так и осталось дженериком ("upload"/"untitled"/"blob") — собираем
  // осмысленное имя из таймстампа и расширения по Content-Type.
  if (isGenericUploadName(fileName)) {
    const auto ts = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::system_clock::now().time_since_epoch())
                        .count();
    const auto ext = extensionFromContentType(partContentType(filePart));
    fileName = "file_" + std::to_string(ts) + ext;
  }

  // Compute unique relative path: {folderId}/{fileName}
  std::string relPath = std::to_string(folderId) + "/" + fileName;
  auto fullFsPath = std::filesystem::path(this->storageRoot_) / relPath;
  std::filesystem::create_directories(fullFsPath.parent_path());

  // Resolve filename collision
  if (std::filesystem::exists(fullFsPath)) {
    const auto stem = fullFsPath.stem().string();
    const auto ext = fullFsPath.extension().string();
    for (int i = 1; std::filesystem::exists(fullFsPath); ++i) {
      const auto newName = stem + "_" + std::to_string(i) + ext;
      relPath = std::to_string(folderId) + "/" + newName;
      fullFsPath = std::filesystem::path(this->storageRoot_) / relPath;
    }
  }

  // Write file bytes to disk
  std::ofstream outFile(fullFsPath, std::ios::binary);
  if (!outFile.is_open()) {
    logger->Error("Cannot write file: " + fullFsPath.string());
    this->writeError(res, 500, "Failed to write file to storage");
    return nullptr;
  }
  outFile.write(filePart.body.data(),
                static_cast<std::streamsize>(filePart.body.size()));
  outFile.close();

  // Register in DB via gRPC
  auto [fileId, regErr] = this->fileManagerService->RegisterUpload(
      folderId, userId, fileName, relPath,
      static_cast<int64_t>(filePart.body.size()));
  if (regErr) {
    std::filesystem::remove(fullFsPath);
    logger->Error("RegisterUpload failed: " + regErr->What());
    this->writeError(res, 500, regErr->What());
    return nullptr;
  }

  logger->Info("File uploaded: " + fileName +
               " by user_id=" + std::to_string(userId));
  nlohmann::json regResp = nlohmann::json::object();
  regResp["file_id"] = fileId;
  regResp["fs_path"] = relPath;
  regResp["name"] = fileName;
  this->writeJson(res, 201, regResp);
  return nullptr;
}

// ── File Manager: Download (user)
// ────────────────────────────────────────────

error RequestRouter::HandleFileDownload(const crow::request& req,
                                        crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "FileDownloadHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  const auto fileIdStr = req.url_params.get("file_id");
  if (!fileIdStr) {
    this->writeError(res, 400, "Missing query parameter: file_id");
    return nullptr;
  }

  int64_t fileId = 0;
  try {
    fileId = static_cast<int64_t>(std::stoll(fileIdStr));
  } catch (...) {
    this->writeError(res, 400, "Invalid file_id parameter");
    return nullptr;
  }

  auto [fileInfo, err] = this->fileManagerService->GetFileInfo(fileId, userId);
  if (err) {
    logger->Error("GetFileInfo failed: " + err->What());
    this->writeError(res, 403, err->What());
    return nullptr;
  }

  const auto fsPath = std::filesystem::path(this->storageRoot_) /
                      fileInfo["fs_path"].get<std::string>();

  std::ifstream inFile(fsPath, std::ios::binary | std::ios::ate);
  if (!inFile.is_open()) {
    logger->Error("File not found on disk: " + fsPath.string());
    this->writeError(res, 404, "File not found");
    return nullptr;
  }

  const auto size = static_cast<std::streamsize>(inFile.tellg());
  inFile.seekg(0, std::ios::beg);
  std::string content(static_cast<size_t>(size), '\0');
  inFile.read(content.data(), size);
  inFile.close();

  const auto fileName = fileInfo["file_name"].get<std::string>();
  res.code = 200;
  res.set_header("Content-Type", "application/octet-stream");
  res.set_header("Content-Disposition", attachmentContentDisposition(fileName));
  res.body = std::move(content);
  return nullptr;
}

// ── File Manager: Raw Download (chat/mail attachments)
// ───────────────────────────────

error RequestRouter::HandleRawFileDownload(const crow::request& req,
                                           crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "RawFileDownloadHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (this->storageRoot_.empty()) {
    this->writeError(res, 503, "Storage root not configured");
    return nullptr;
  }

  const auto relPathStr = req.url_params.get("path");
  if (!relPathStr) {
    this->writeError(res, 400, "Missing query parameter: path");
    return nullptr;
  }

  // Sanitize: forbid path traversal
  const std::string relPath(relPathStr);
  if (relPath.find("..") != std::string::npos) {
    this->writeError(res, 400, "Invalid path");
    return nullptr;
  }

  const auto fsPath = std::filesystem::path(this->storageRoot_) / relPath;

  std::ifstream inFile(fsPath, std::ios::binary | std::ios::ate);
  if (!inFile.is_open()) {
    logger->Warning("Raw download: file not found: " + fsPath.string());
    this->writeError(res, 404, "File not found");
    return nullptr;
  }

  const auto size = static_cast<std::streamsize>(inFile.tellg());
  inFile.seekg(0, std::ios::beg);
  std::string content(static_cast<size_t>(size), '\0');
  inFile.read(content.data(), size);
  inFile.close();

  const auto fileName = fsPath.filename().string();
  res.code = 200;
  res.set_header("Content-Type", "application/octet-stream");
  res.set_header("Content-Disposition", attachmentContentDisposition(fileName));
  res.body = std::move(content);
  return nullptr;
}

// ── Attachments: Upload (chat/mail)
// ────────────────────────────────────────────

error RequestRouter::HandleAttachmentUpload(const crow::request& req,
                                            crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "AttachmentUploadHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (this->storageRoot_.empty()) {
    this->writeError(res, 503, "Storage root not configured");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  // Парсим multipart
  crow::multipart::message mp(req);
  const auto filePart = mp.get_part_by_name("file");

  // Имя исходного файла берём из Content-Disposition парт-хедера, а если он
  // содержит generic-placeholder (untitled/blob/upload) — из FormData-поля
  // `original_name`. Это нужно для мобильных WebView, которые иногда теряют
  // настоящее имя файла.
  const auto originalNamePart = mp.get_part_by_name("original_name");
  auto fileName = resolveOriginalFilename(filePart, originalNamePart);

  // Если ни хедер, ни форма не дали человекочитаемого имени — собираем
  // имя «attachment_<epoch>.<ext>», где расширение определяется по
  // Content-Type загружаемой части.
  if (isGenericUploadName(fileName)) {
    const auto ts = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::system_clock::now().time_since_epoch())
                        .count();
    const auto ext = extensionFromContentType(partContentType(filePart));
    fileName = "attachment_" + std::to_string(ts) + ext;
  }

  fileName = std::filesystem::path(fileName).filename().string();
  if (fileName.empty() || fileName == "." || fileName == "..") {
    const auto ts = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::system_clock::now().time_since_epoch())
                        .count();
    const auto ext = extensionFromContentType(partContentType(filePart));
    fileName = "attachment_" + std::to_string(ts) + ext;
  }

  // Относительный путь: attachments/{userId}/{epochMs}/{fileName}
  // Оригинальное имя сохраняется, уникальность обеспечивается подкаталогом
  // с таймстампом (epoch-мс).
  const auto epochMs =
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count();
  const std::string relDir =
      "attachments/" + std::to_string(userId) + "/" + std::to_string(epochMs);
  const std::string relPath = relDir + "/" + fileName;

  const auto fullFsPath = std::filesystem::path(this->storageRoot_) / relPath;
  std::error_code ec;
  std::filesystem::create_directories(fullFsPath.parent_path(), ec);
  if (ec) {
    logger->Error("Cannot create attachment dir: " + ec.message());
    this->writeError(res, 500, "Failed to prepare storage");
    return nullptr;
  }

  std::ofstream outFile(fullFsPath, std::ios::binary);
  if (!outFile.is_open()) {
    logger->Error("Cannot write attachment: " + fullFsPath.string());
    this->writeError(res, 500, "Failed to write attachment");
    return nullptr;
  }
  outFile.write(filePart.body.data(),
                static_cast<std::streamsize>(filePart.body.size()));
  outFile.close();

  logger->Info("Attachment uploaded: " + relPath +
               " by user_id=" + std::to_string(userId));

  nlohmann::json response = nlohmann::json::object();
  response["path"] = relPath;
  response["name"] = fileName;
  response["size"] = static_cast<int64_t>(filePart.body.size());
  this->writeJson(res, 201, response);
  return nullptr;
}

// ── File Manager: Delete (user)
// ──────────────────────────────────────────────

error RequestRouter::HandleFileDelete(const crow::request& req,
                                      crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "FileDeleteHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  const auto fileIdStr = req.url_params.get("file_id");
  if (!fileIdStr) {
    this->writeError(res, 400, "Missing query parameter: file_id");
    return nullptr;
  }

  int64_t fileId = 0;
  try {
    fileId = static_cast<int64_t>(std::stoll(fileIdStr));
  } catch (...) {
    this->writeError(res, 400, "Invalid file_id parameter");
    return nullptr;
  }

  // Get file info to find fs_path before deleting the DB record
  auto [fileInfo, infoErr] =
      this->fileManagerService->GetFileInfo(fileId, userId);
  if (infoErr) {
    logger->Error("GetFileInfo failed: " + infoErr->What());
    this->writeError(res, 403, infoErr->What());
    return nullptr;
  }

  const auto err = this->fileManagerService->DeleteFile(fileId, userId);
  if (err) {
    logger->Error("DeleteFile failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  // Remove file from disk
  const auto fsPath = std::filesystem::path(this->storageRoot_) /
                      fileInfo["fs_path"].get<std::string>();
  std::error_code ec;
  std::filesystem::remove(fsPath, ec);

  logger->Info("File deleted: id=" + std::to_string(fileId));
  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Admin: Get Active Sessions
// ───────────────────────────────────────────────────

error RequestRouter::HandleAdminGetSessions(const crow::request& req,
                                            crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "AdminSessionsHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  if (!this->authService) {
    this->writeError(res, 503, "Auth service unavailable");
    return nullptr;
  }

  auto [sessions, err] = this->authService->GetActiveSessions();
  if (err) {
    logger->Error("GetActiveSessions failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["sessions"] = sessions;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Admin: Revoke Session
// ────────────────────────────────────────────────────

error RequestRouter::HandleAdminRevokeSession(const crow::request& req,
                                              crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "AdminRevokeSessionHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  if (!this->authService) {
    this->writeError(res, 503, "Auth service unavailable");
    return nullptr;
  }

  const auto sessionIdStr = req.url_params.get("session_id");
  if (!sessionIdStr) {
    this->writeError(res, 400, "Missing session_id");
    return nullptr;
  }

  int32_t sessionId = 0;
  try {
    sessionId = std::stoi(sessionIdStr);
  } catch (...) {
    this->writeError(res, 400, "Invalid session_id");
    return nullptr;
  }

  const auto err = this->authService->RevokeSession(sessionId);
  if (err) {
    logger->Error("RevokeSession failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  logger->Info("Admin revoked session: id=" + std::to_string(sessionId));
  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Admin: Serve Panel
// ───────────────────────────────────────────────────────

error RequestRouter::HandleAdminServePanel(const crow::request& /*req*/,
                                           crow::response& res) {
  // Admin panel HTML is copied next to the binary at admin/index.html
  const auto htmlPath = std::filesystem::path("admin") / "index.html";

  std::ifstream inFile(htmlPath);
  if (!inFile.is_open()) {
    res.code = 404;
    res.body = "Admin panel not found";
    return nullptr;
  }

  const std::string content{std::istreambuf_iterator<char>(inFile),
                            std::istreambuf_iterator<char>()};
  res.code = 200;
  res.set_header("Content-Type", "text/html; charset=utf-8");
  res.body = content;
  return nullptr;
}

// ── SPA Fallback
// ──────────────────────────────────────────────────────────────

error RequestRouter::HandleSpaFallback(const crow::request& /*req*/,
                                       crow::response& res) {
  const auto htmlPath = std::filesystem::path("public") / "index.html";

  std::ifstream inFile(htmlPath);
  if (!inFile.is_open()) {
    res.code = 404;
    res.body = "Not Found";
    return nullptr;
  }

  const std::string content{std::istreambuf_iterator<char>(inFile),
                            std::istreambuf_iterator<char>()};
  res.code = 200;
  res.set_header("Content-Type", "text/html; charset=utf-8");
  res.body = content;
  return nullptr;
}

error RequestRouter::HandleStaticAsset(const std::string& filePath,
                                       crow::response& res) {
  const auto fullPath = std::filesystem::path("public") / filePath;

  std::ifstream inFile(fullPath, std::ios::binary);
  if (!inFile.is_open()) {
    res.code = 404;
    res.body = "Not Found";
    return nullptr;
  }

  const std::string content{std::istreambuf_iterator<char>(inFile),
                            std::istreambuf_iterator<char>()};

  const auto ext = fullPath.extension().string();
  std::string mime = "application/octet-stream";
  if (ext == ".js")
    mime = "application/javascript";
  else if (ext == ".css")
    mime = "text/css";
  else if (ext == ".svg")
    mime = "image/svg+xml";
  else if (ext == ".png")
    mime = "image/png";
  else if (ext == ".ico")
    mime = "image/x-icon";
  else if (ext == ".woff2")
    mime = "font/woff2";
  else if (ext == ".woff")
    mime = "font/woff";

  res.code = 200;
  res.set_header("Content-Type", mime);
  res.body = content;
  return nullptr;
}

// ── Admin: Login
// ─────────────────────────────────────────────────────────────

error RequestRouter::HandleAdminLogin(const crow::request& req,
                                      crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "AdminLoginHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("email") || !jsonBody.contains("password")) {
    this->writeError(res, 400, "Missing fields: email and password required");
    return nullptr;
  }

  const auto email = jsonBody["email"].get<std::string>();
  const auto password = jsonBody["password"].get<std::string>();

  auto [loginResp, loginErr] =
      this->fileManagerService->AdminLogin(email, password);
  if (loginErr) {
    logger->Warning("Admin login failed for: " + email);
    this->writeError(res, 401, loginErr->What());
    return nullptr;
  }

  logger->Info("Admin login success: " + email);
  this->writeJson(res, 200, loginResp);
  return nullptr;
}

// ── Admin: Validate Token
// ────────────────────────────────────────────────────

error RequestRouter::HandleAdminValidate(const crow::request& req,
                                         crow::response& res) {
  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.empty() || authHeader.substr(0, 7) != "Bearer ") {
    this->writeError(res, 401, "Missing or invalid Authorization header");
    return nullptr;
  }

  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["valid"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Admin: Get All Folders
// ───────────────────────────────────────────────────

error RequestRouter::HandleAdminGetFolders(const crow::request& req,
                                           crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "AdminFoldersHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  auto [folders, err] = this->fileManagerService->GetAllFolders();
  if (err) {
    logger->Error("GetAllFolders failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["folders"] = folders;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Admin: Folder Contents
// ───────────────────────────────────────────────────

error RequestRouter::HandleAdminFolderContents(const crow::request& req,
                                               crow::response& res) {
  kvalog::Logger::Context context;
  context.moduleName = "AdminFolderContentsHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfoFolderContents, tokenErrFolderContents] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErrFolderContents) {
    this->writeError(res, 401, tokenErrFolderContents->What());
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
    this->writeError(res, 400, "Invalid folder_id");
    return nullptr;
  }

  // Use GetFolderContents with admin sentinel (userId=-1 bypasses access check)
  auto [contents, err] =
      this->fileManagerService->GetFolderContents(folderId, -1);
  if (err) {
    logger->Error("GetFolderContents failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  this->writeJson(res, 200, contents);
  return nullptr;
}

// ── Admin: Create Folder
// ─────────────────────────────────────────────────────

error RequestRouter::HandleAdminCreateFolder(const crow::request& req,
                                             crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "AdminCreateFolderHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfoCreate, tokenErrCreate] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErrCreate) {
    this->writeError(res, 401, tokenErrCreate->What());
    return nullptr;
  }
  const auto adminIdCreate = adminInfoCreate["admin_id"].get<int32_t>();

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("name")) {
    this->writeError(res, 400, "Missing field: name");
    return nullptr;
  }

  const auto name = jsonBody["name"].get<std::string>();
  const auto parentId = jsonBody.value("parent_id", int64_t{0});
  const auto isShared = jsonBody.value("is_shared", false);
  std::vector<int32_t> allowedIds;
  if (jsonBody.contains("allowed_employee_ids") &&
      jsonBody["allowed_employee_ids"].is_array()) {
    for (const auto& id : jsonBody["allowed_employee_ids"]) {
      allowedIds.push_back(id.get<int32_t>());
    }
  }

  auto [folder, createErr] = this->fileManagerService->CreateFolder(
      name, parentId, allowedIds, isShared, adminIdCreate);
  if (createErr) {
    logger->Error("CreateFolder failed: " + createErr->What());
    this->writeError(res, 500, createErr->What());
    return nullptr;
  }

  logger->Info("Admin created folder: " + name);
  this->writeJson(res, 201, folder);
  return nullptr;
}

// ── Admin: Edit Folder
// ───────────────────────────────────────────────────────

error RequestRouter::HandleAdminEditFolder(const crow::request& req,
                                           crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "AdminEditFolderHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfoEdit, tokenErrEdit] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErrEdit) {
    this->writeError(res, 401, tokenErrEdit->What());
    return nullptr;
  }
  const auto adminIdEdit = adminInfoEdit["admin_id"].get<int32_t>();

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("folder_id") || !jsonBody.contains("name")) {
    this->writeError(res, 400, "Missing fields: folder_id and name required");
    return nullptr;
  }

  const auto folderId = jsonBody["folder_id"].get<int64_t>();
  const auto name = jsonBody["name"].get<std::string>();
  const auto isShared = jsonBody.value("is_shared", false);
  std::vector<int32_t> allowedIds;
  if (jsonBody.contains("allowed_employee_ids") &&
      jsonBody["allowed_employee_ids"].is_array()) {
    for (const auto& id : jsonBody["allowed_employee_ids"]) {
      allowedIds.push_back(id.get<int32_t>());
    }
  }

  auto [folder, editErr] = this->fileManagerService->EditFolder(
      folderId, name, allowedIds, isShared, adminIdEdit);
  if (editErr) {
    logger->Error("EditFolder failed: " + editErr->What());
    this->writeError(res, 500, editErr->What());
    return nullptr;
  }

  logger->Info("Admin edited folder: id=" + std::to_string(folderId));
  this->writeJson(res, 200, folder);
  return nullptr;
}

// ── Admin: Delete Folder
// ─────────────────────────────────────────────────────

error RequestRouter::HandleAdminDeleteFolder(const crow::request& req,
                                             crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "AdminDeleteFolderHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfoDel, tokenErrDel] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErrDel) {
    this->writeError(res, 401, tokenErrDel->What());
    return nullptr;
  }
  const auto adminIdDel = adminInfoDel["admin_id"].get<int32_t>();

  const auto folderIdStr = req.url_params.get("folder_id");
  if (!folderIdStr) {
    this->writeError(res, 400, "Missing query parameter: folder_id");
    return nullptr;
  }

  int64_t folderId = 0;
  try {
    folderId = static_cast<int64_t>(std::stoll(folderIdStr));
  } catch (...) {
    this->writeError(res, 400, "Invalid folder_id");
    return nullptr;
  }

  const auto err = this->fileManagerService->DeleteFolder(folderId, adminIdDel);
  if (err) {
    logger->Error("DeleteFolder failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  logger->Info("Admin deleted folder: id=" + std::to_string(folderId));
  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Admin: Get Employees
// ─────────────────────────────────────────────────────

error RequestRouter::HandleAdminGetEmployees(const crow::request& req,
                                             crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "AdminEmployeesHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService || !this->profileService) {
    this->writeError(res, 503, "Service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfoEmp, tokenErrEmp] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErrEmp) {
    this->writeError(res, 401, tokenErrEmp->What());
    return nullptr;
  }

  auto [employees, err] = this->profileService->GetAllEmployees();
  if (err) {
    logger->Error("GetAllEmployees failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["employees"] = employees;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Admin: Create Employee
// ────────────────────────────────────────────────

error RequestRouter::HandleAdminCreateEmployee(const crow::request& req,
                                               crow::response& res) {
  kvalog::Logger::Context context;
  context.moduleName = "AdminCreateEmployeeHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService || !this->profileService) {
    this->writeError(res, 503, "Service unavailable");
    return nullptr;
  }

  // Verify admin token
  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  nlohmann::json body;
  try {
    body = nlohmann::json::parse(req.body);
  } catch (...) {
    this->writeError(res, 400, "Invalid JSON body");
    return nullptr;
  }

  if (!body.contains("full_name") || !body.contains("email") ||
      !body.contains("position") || !body.contains("password")) {
    this->writeError(
        res, 400,
        "Missing required fields: full_name, email, position, password");
    return nullptr;
  }

  const auto employeeData = NewEmployeeData{
      .fullName = body["full_name"].get<std::string>(),
      .email = body["email"].get<std::string>(),
      .position = body["position"].get<std::string>(),
      .password = body["password"].get<std::string>(),
      .departmentId = body.value("department_id", int32_t{0}),
  };

  auto [newEmployeeId, createErr] =
      this->profileService->CreateEmployee(employeeData);
  if (createErr) {
    logger->Warning("CreateEmployee failed: " + createErr->What());
    this->writeError(res, 400, createErr->What());
    return nullptr;
  }

  logger->Info("Employee created: id=" + std::to_string(newEmployeeId) +
               " email=" + employeeData.email);
  this->writeJson(res, 200,
                  nlohmann::json{{"ok", true}, {"employee_id", newEmployeeId}});
  return nullptr;
}

// ── Admin: Get Departments
// ───────────────────────────────────────────────────

error RequestRouter::HandleAdminGetDepartments(const crow::request& req,
                                               crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "AdminDepartmentsHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->profileService) {
    this->writeError(res, 503, "Profile service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  auto [departments, err] = this->profileService->GetDepartments();
  if (err) {
    logger->Error("GetDepartments failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  this->writeJson(res, 200, nlohmann::json{{"departments", departments}});
  return nullptr;
}

// ── Admin: Create Department
// ─────────────────────────────────────────────────

error RequestRouter::HandleAdminCreateDepartment(const crow::request& req,
                                                 crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "AdminCreateDepartmentHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService || !this->profileService) {
    this->writeError(res, 503, "Service unavailable");
    return nullptr;
  }

  // Verify admin token
  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  nlohmann::json body;
  try {
    body = nlohmann::json::parse(req.body);
  } catch (...) {
    this->writeError(res, 400, "Invalid JSON body");
    return nullptr;
  }

  if (!body.contains("name")) {
    this->writeError(res, 400, "Missing required field: name");
    return nullptr;
  }

  const auto name        = body["name"].get<std::string>();
  const auto description = body.value("description", std::string{});

  auto [newDepartmentId, createErr] =
      this->profileService->CreateDepartment(name, description);
  if (createErr) {
    logger->Warning("CreateDepartment failed: " + createErr->What());
    this->writeError(res, 400, createErr->What());
    return nullptr;
  }

  logger->Info("Department created: id=" + std::to_string(newDepartmentId) +
               " name=" + name);

  // Optionally assign initial members
  if (body.contains("member_ids") && body["member_ids"].is_array()) {
    std::vector<int32_t> memberIds;
    for (const auto & id : body["member_ids"]) {
      if (id.is_number_integer()) {
        memberIds.push_back(id.get<int32_t>());
      }
    }
    if (!memberIds.empty()) {
      const auto membersErr =
          this->profileService->SetDepartmentMembers(newDepartmentId, memberIds);
      if (membersErr) {
        logger->Warning("SetDepartmentMembers failed: " + membersErr->What());
      }
    }
  }

  this->writeJson(res, 200,
                  nlohmann::json{{"ok", true}, {"department_id", newDepartmentId}});
  return nullptr;
}

// ── Admin: Update Employee
// ───────────────────────────────────────────────────

error RequestRouter::HandleAdminUpdateEmployee(const crow::request& req,
                                               crow::response& res) {
  kvalog::Logger::Context context;
  context.moduleName = "AdminUpdateEmployeeHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService || !this->profileService) {
    this->writeError(res, 503, "Service unavailable");
    return nullptr;
  }

  // Verify admin token
  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  nlohmann::json body;
  try {
    body = nlohmann::json::parse(req.body);
  } catch (...) {
    this->writeError(res, 400, "Invalid JSON body");
    return nullptr;
  }

  if (!body.contains("employee_id") || !body["employee_id"].is_number_integer()) {
    this->writeError(res, 400, "Missing required field: employee_id");
    return nullptr;
  }

  const auto updateData = UpdateEmployeeData{
      .employeeId   = body["employee_id"].get<int32_t>(),
      .fullName     = body.value("full_name", std::string{}),
      .email        = body.value("email",     std::string{}),
      .position     = body.value("position",  std::string{}),
      .status       = body.value("status",    std::string{}),
      .password     = body.value("password",  std::string{}),
      .departmentId = body.contains("department_id") && body["department_id"].is_number_integer()
                          ? body["department_id"].get<int32_t>()
                          : int32_t{-1},
  };

  const auto updateErr = this->profileService->UpdateEmployee(updateData);
  if (updateErr) {
    logger->Warning("UpdateEmployee failed: " + updateErr->What());
    this->writeError(res, 400, updateErr->What());
    return nullptr;
  }

  logger->Info("Employee updated: id=" + std::to_string(updateData.employeeId));
  this->writeJson(res, 200, nlohmann::json{{"ok", true}});
  return nullptr;
}

// ── Admin: Delete Employee
// ───────────────────────────────────────────────────

error RequestRouter::HandleAdminDeleteEmployee(const crow::request& req,
                                               crow::response& res) {
  kvalog::Logger::Context context;
  context.moduleName = "AdminDeleteEmployeeHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService || !this->profileService) {
    this->writeError(res, 503, "Service unavailable");
    return nullptr;
  }

  // Verify admin token
  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  const auto employeeIdParam = req.url_params.get("employee_id");
  if (!employeeIdParam) {
    this->writeError(res, 400, "Missing query param: employee_id");
    return nullptr;
  }

  int32_t employeeId = 0;
  try {
    employeeId = static_cast<int32_t>(std::stoi(employeeIdParam));
  } catch (...) {
    this->writeError(res, 400, "Invalid employee_id");
    return nullptr;
  }

  const auto deleteErr = this->profileService->DeleteEmployee(employeeId);
  if (deleteErr) {
    logger->Warning("DeleteEmployee failed: " + deleteErr->What());
    this->writeError(res, 400, deleteErr->What());
    return nullptr;
  }

  logger->Info("Employee deleted: id=" + std::to_string(employeeId));
  this->writeJson(res, 200, nlohmann::json{{"ok", true}});
  return nullptr;
}

// ── Admin: Set Department Members
// ────────────────────────────────────────────

error RequestRouter::HandleAdminSetDepartmentMembers(const crow::request& req,
                                                     crow::response& res) {
  kvalog::Logger::Context context;
  context.moduleName = "AdminSetDeptMembersHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService || !this->profileService) {
    this->writeError(res, 503, "Service unavailable");
    return nullptr;
  }

  // Verify admin token
  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  nlohmann::json body;
  try {
    body = nlohmann::json::parse(req.body);
  } catch (...) {
    this->writeError(res, 400, "Invalid JSON body");
    return nullptr;
  }

  if (!body.contains("department_id") || !body["department_id"].is_number_integer()) {
    this->writeError(res, 400, "Missing required field: department_id");
    return nullptr;
  }

  const auto departmentId = body["department_id"].get<int32_t>();
  std::vector<int32_t> memberIds;
  if (body.contains("member_ids") && body["member_ids"].is_array()) {
    for (const auto & id : body["member_ids"]) {
      if (id.is_number_integer()) {
        memberIds.push_back(id.get<int32_t>());
      }
    }
  }

  const auto setErr =
      this->profileService->SetDepartmentMembers(departmentId, memberIds);
  if (setErr) {
    logger->Warning("SetDepartmentMembers failed: " + setErr->What());
    this->writeError(res, 400, setErr->What());
    return nullptr;
  }

  logger->Info("Members updated for department id=" + std::to_string(departmentId));
  this->writeJson(res, 200, nlohmann::json{{"ok", true}});
  return nullptr;
}

// ── Profile: Upload Avatar
// ────────────────────────────────────────────────────

error RequestRouter::HandleProfileUploadAvatar(const crow::request& req,
                                               crow::response& res) {
  kvalog::Logger::Context context;
  context.moduleName = "ProfileAvatarHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->profileService) {
    this->writeError(res, 503, "Profile service unavailable");
    return nullptr;
  }

  if (this->storageRoot_.empty()) {
    this->writeError(res, 503, "Storage root not configured");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  // Parse multipart form data
  crow::multipart::message mp(req);
  const auto filePart = mp.get_part_by_name("avatar");

  if (filePart.body.empty()) {
    this->writeError(res, 400, "Multipart field required: avatar");
    return nullptr;
  }

  // Extract filename (with extension) via shared multipart helper.
  auto fileName = extractMultipartFilename(filePart);
  if (fileName.empty() || fileName == "upload") {
    fileName = "avatar.jpg";
  }

  // Determine extension and build destination path
  const auto ext     = std::filesystem::path(fileName).extension().string();
  const auto outName = "avatar_" + std::to_string(userId) + ext;

  // "Вложения/avatars/{userId}{ext}" relative to storageRoot
  constexpr auto attachmentsPath = "\xD0\x92\xD0\xBB\xD0\xBE\xD0\xB6\xD0\xB5\xD0\xBD\xD0\xB8\xD1\x8F";  // "Вложения"
  const auto avatarDir  = std::filesystem::path(this->storageRoot_) / attachmentsPath / "avatars";
  std::error_code ec;
  std::filesystem::create_directories(avatarDir, ec);
  if (ec) {
    this->writeError(res, 500, "Cannot create avatars directory");
    return nullptr;
  }

  const auto outPath = avatarDir / outName;

  // Write file to disk
  std::ofstream outFile(outPath, std::ios::binary);
  if (!outFile.is_open()) {
    this->writeError(res, 500, "Failed to write avatar to storage");
    return nullptr;
  }
  outFile.write(filePart.body.data(),
                static_cast<std::streamsize>(filePart.body.size()));
  outFile.close();

  // Relative path stored in DB (served via /api/v1/files/rawdownload)
  const auto relativePath =
      std::string(attachmentsPath) + "/avatars/" + outName;

  const auto updateErr = this->profileService->UpdateAvatar(userId, relativePath);
  if (updateErr) {
    logger->Error("UpdateAvatar failed: " + updateErr->What());
    this->writeError(res, 500, updateErr->What());
    return nullptr;
  }

  logger->Info("Avatar uploaded for user_id=" + std::to_string(userId));
  this->writeJson(res, 200,
                  nlohmann::json{{"ok", true}, {"avatar_path", relativePath}});
  return nullptr;
}

// ── Admin: Get Logs
// ────────────────────────────────────────────────────────

error RequestRouter::HandleAdminGetLogs(const crow::request& req,
                                        crow::response& res) {
  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  int maxLines = 200;
  const auto linesParam = req.url_params.get("lines");
  if (linesParam) {
    try {
      maxLines = std::stoi(linesParam);
    } catch (...) {
    }
  }

  const auto logPath =
      std::filesystem::canonical("/proc/self/exe").parent_path() / "server.log";

  std::vector<std::string> lines;
  std::ifstream file(logPath);
  if (file.is_open()) {
    std::string line;
    while (std::getline(file, line)) {
      lines.push_back(std::move(line));
    }
  }

  if (static_cast<int>(lines.size()) > maxLines) {
    lines.erase(lines.begin(), lines.end() - maxLines);
  }

  nlohmann::json response = nlohmann::json::object();
  response["lines"] = lines;
  response["total"] = static_cast<int>(lines.size());
  response["log_path"] = logPath.string();
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Admin: Get Log Size
// ──────────────────────────────────────────────────────

error RequestRouter::HandleAdminGetLogSize(const crow::request& req,
                                           crow::response& res) {
  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  const auto logPath =
      std::filesystem::canonical("/proc/self/exe").parent_path() / "server.log";

  std::uintmax_t size = 0;
  std::error_code ec;
  if (std::filesystem::exists(logPath, ec)) {
    size = std::filesystem::file_size(logPath, ec);
    if (ec) size = 0;
  }

  nlohmann::json response = nlohmann::json::object();
  response["size_bytes"] = size;
  response["log_path"] = logPath.string();
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Admin: Clear Logs
// ──────────────────────────────────────────────────────

error RequestRouter::HandleAdminClearLogs(const crow::request& req,
                                          crow::response& res) {
  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  const auto logPath =
      std::filesystem::canonical("/proc/self/exe").parent_path() / "server.log";

  std::error_code ec;
  if (std::filesystem::exists(logPath, ec)) {
    std::ofstream ofs(logPath, std::ios::trunc);
    if (!ofs.is_open()) {
      this->writeError(res, 500, "Failed to clear log file");
      return nullptr;
    }
  }

  nlohmann::json response = nlohmann::json::object();
  response["ok"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Admin: Server Action (start/stop/restart the pulse container)
// ─────────────

namespace {

constexpr auto kDockerSocketPath = "/var/run/docker.sock";
// Имя контейнера в docker-compose (см. packaging/docker-compose.yml).
// Можно переопределить через env-переменную PULSE_CONTAINER_NAME.
constexpr auto kDefaultPulseContainer = "pulse_server";
constexpr auto kRestartExitDelayMs = 400;
constexpr auto kDockerSocketRecvBuf = 2048;

struct DockerApiResult {
  bool ok = false;
  int status = 0;
  std::string message;
};

DockerApiResult callDockerApi(const std::string& container,
                              const std::string& action) {
  DockerApiResult result;
  const auto fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) {
    result.message = std::string("socket(): ") + std::strerror(errno);
    return result;
  }
  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  std::strncpy(addr.sun_path, kDockerSocketPath, sizeof(addr.sun_path) - 1);
  if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
    result.message =
        std::string("connect(") + kDockerSocketPath + "): " + std::strerror(errno);
    ::close(fd);
    return result;
  }
  const auto request =
      "POST /v1.41/containers/" + container + "/" + action +
      " HTTP/1.1\r\nHost: localhost\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
  ssize_t sent = 0;
  while (sent < static_cast<ssize_t>(request.size())) {
    const auto n = ::send(fd, request.data() + sent, request.size() - sent, 0);
    if (n <= 0) {
      result.message = std::string("send(): ") + std::strerror(errno);
      ::close(fd);
      return result;
    }
    sent += n;
  }
  std::string response;
  char buf[kDockerSocketRecvBuf];
  while (true) {
    const auto n = ::recv(fd, buf, sizeof(buf), 0);
    if (n <= 0) {
      break;
    }
    response.append(buf, static_cast<std::size_t>(n));
  }
  ::close(fd);
  const auto spaceIdx = response.find(' ');
  if (spaceIdx == std::string::npos) {
    result.message = "Invalid Docker API response";
    return result;
  }
  try {
    result.status = std::stoi(response.substr(spaceIdx + 1, 3));
  } catch (...) {
    result.message = "Failed to parse status code";
    return result;
  }
  result.ok = result.status >= 200 && result.status < 300;
  if (!result.ok) {
    const auto bodyIdx = response.find("\r\n\r\n");
    if (bodyIdx != std::string::npos) {
      result.message = response.substr(bodyIdx + 4);
    } else {
      result.message = "Docker API returned status " + std::to_string(result.status);
    }
  }
  return result;
}

std::string pulseContainerName() {
  const auto envVar = std::getenv("PULSE_CONTAINER_NAME");
  if (envVar && *envVar) {
    return envVar;
  }
  return kDefaultPulseContainer;
}

// Fallback path: run `docker <action> <container>` via subprocess and capture
// stderr. Used when /var/run/docker.sock is not mounted into the pulse-server
// container, but the host still has a working docker CLI on PATH.
DockerApiResult runDockerCli(const std::string& container,
                             const std::string& action) {
  DockerApiResult result;
  const auto command = "docker " + action + " " + container + " 2>&1";
  auto* pipe = ::popen(command.c_str(), "r");
  if (pipe == nullptr) {
    result.message =
        std::string("popen(): ") + std::strerror(errno);
    return result;
  }
  std::string output;
  char buf[kDockerSocketRecvBuf];
  while (std::fgets(buf, sizeof(buf), pipe) != nullptr) {
    output.append(buf);
  }
  const auto closeStatus = ::pclose(pipe);
  if (closeStatus == -1) {
    result.message =
        std::string("pclose(): ") + std::strerror(errno);
    return result;
  }
  if (WIFEXITED(closeStatus) && WEXITSTATUS(closeStatus) == 0) {
    result.ok = true;
    result.status = 200;
    return result;
  }
  result.status =
      WIFEXITED(closeStatus) ? WEXITSTATUS(closeStatus) : -1;
  result.message = output.empty() ? "docker CLI failed" : output;
  return result;
}

}  // namespace

error RequestRouter::HandleAdminServerAction(const crow::request& req,
                                             crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "AdminServerActionHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }

  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  nlohmann::json body;
  try {
    body = nlohmann::json::parse(req.body);
  } catch (...) {
    this->writeError(res, 400, "Invalid JSON");
    return nullptr;
  }
  const auto action = body.value("action", std::string{});
  if (action != "start" && action != "stop" && action != "restart") {
    this->writeError(res, 400, "action must be start|stop|restart");
    return nullptr;
  }

  const auto container = pulseContainerName();
  logger->Info("Admin requested server action: " + action + " on " + container);

  nlohmann::json response = nlohmann::json::object();
  response["action"] = action;
  response["container"] = container;

  // Try the Docker Engine API first (works only if /var/run/docker.sock is
  // mounted into the pulse-server container).
  const auto apiResult = callDockerApi(container, action);
  if (apiResult.ok) {
    response["ok"] = true;
    response["via"] = "docker-api";
    response["status"] = apiResult.status;
    this->writeJson(res, 200, response);
    return nullptr;
  }

  logger->Error("Docker API " + action + " failed: " + apiResult.message);

  // Fall back to running `docker <action> <container>` via subprocess. This
  // covers deployments where the unix socket is not mounted but the docker
  // CLI is reachable (e.g. server runs as a systemd unit on the host).
  const auto cliResult = runDockerCli(container, action);
  if (cliResult.ok) {
    response["ok"] = true;
    response["via"] = "docker-cli";
    response["status"] = cliResult.status;
    this->writeJson(res, 200, response);
    return nullptr;
  }

  logger->Error("Docker CLI " + action + " failed: " + cliResult.message);

  // Last-resort fallback: handle 'restart' by exiting the current process —
  // compose restart policy (unless-stopped) will bring the container back up.
  if (action == "restart") {
    response["ok"] = true;
    response["via"] = "self-exit";
    response["note"] =
        "Docker API and CLI unreachable; relying on restart policy";
    this->writeJson(res, 200, response);
    std::thread([]() {
      std::this_thread::sleep_for(
          std::chrono::milliseconds(kRestartExitDelayMs));
      std::_Exit(0);
    }).detach();
    return nullptr;
  }

  response["ok"] = false;
  response["error"] = cliResult.message;
  response["api_error"] = apiResult.message;
  response["hint"] =
      "Mount /var/run/docker.sock into the pulse-server container or make "
      "the docker CLI reachable on PATH to enable start/stop from the admin "
      "panel.";
  this->writeJson(res, 503, response);
  return nullptr;
}

// ── Board: Get Boards
// ───────────────────────────────────────────────────────

error RequestRouter::HandleBoardGetBoards(const crow::request& req,
                                          crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "BoardGetBoardsHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  auto [boards, err] = this->boardService->GetBoards(userId);
  if (err) {
    logger->Error("GetBoards failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["boards"] = boards;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Board: Get Board (full contents)
// ────────────────────────────────────

error RequestRouter::HandleBoardGetBoard(const crow::request& req,
                                         crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "BoardGetBoardHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  const auto boardIdStr = req.url_params.get("board_id");
  if (!boardIdStr) {
    this->writeError(res, 400, "Missing query parameter: board_id");
    return nullptr;
  }

  int64_t boardId = 0;
  try {
    boardId = std::stoll(boardIdStr);
  } catch (...) {
    this->writeError(res, 400, "Invalid board_id parameter");
    return nullptr;
  }

  auto [contents, err] = this->boardService->GetBoard(boardId, userId);
  if (err) {
    logger->Error("GetBoard failed: " + err->What());
    this->writeError(res, 403, err->What());
    return nullptr;
  }

  this->writeJson(res, 200, contents);
  return nullptr;
}

// ── Board: Create
// ────────────────────────────────────────────────────────────

error RequestRouter::HandleBoardCreate(const crow::request& req,
                                       crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "BoardCreateHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [creatorId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("name")) {
    this->writeError(res, 400, "Missing required field: name");
    return nullptr;
  }

  const auto name = jsonBody["name"].get<std::string>();

  std::vector<int32_t> memberIds;
  std::vector<int32_t> adminIds;
  if (jsonBody.contains("member_ids") && jsonBody["member_ids"].is_array()) {
    for (const auto& id : jsonBody["member_ids"]) {
      if (id.is_number_integer()) {
        memberIds.push_back(id.get<int32_t>());
      }
    }
  }
  if (jsonBody.contains("admin_ids") && jsonBody["admin_ids"].is_array()) {
    for (const auto& id : jsonBody["admin_ids"]) {
      if (id.is_number_integer()) {
        adminIds.push_back(id.get<int32_t>());
      }
    }
  }

  auto [board, createErr] =
      this->boardService->CreateBoard(name, memberIds, adminIds, creatorId);
  if (createErr) {
    logger->Error("CreateBoard failed: " + createErr->What());
    this->writeError(res, 500, createErr->What());
    return nullptr;
  }

  logger->Info("Board created: " + name);
  this->writeJson(res, 201, board);
  return nullptr;
}

// ── Board: Update
// ────────────────────────────────────────────────────────────

error RequestRouter::HandleBoardUpdate(const crow::request& req,
                                       crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "BoardUpdateHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  try {
    if (!this->boardService) {
      this->writeError(res, 503, "Board service unavailable");
      return nullptr;
    }

    auto [userId, authErr] = this->requireAuth(req);
    if (authErr) {
      this->writeError(res, 401, authErr->What());
      return nullptr;
    }

    nlohmann::json jsonBody;
    auto err = this->parseJsonBody(req.body, jsonBody);
    if (err) {
      this->writeError(res, 400, err->What());
      return nullptr;
    }

    if (!jsonBody.contains("board_id") || !jsonBody.contains("name")) {
      this->writeError(res, 400, "Missing required fields: board_id, name");
      return nullptr;
    }

    // board_id может прийти как строкой, так и числом — нормализуем.
    int64_t boardId = 0;
    if (jsonBody["board_id"].is_number_integer()) {
      boardId = jsonBody["board_id"].get<int64_t>();
    } else if (jsonBody["board_id"].is_string()) {
      try {
        boardId = std::stoll(jsonBody["board_id"].get<std::string>());
      } catch (...) {
        this->writeError(res, 400, "board_id must be a valid integer");
        return nullptr;
      }
    } else {
      this->writeError(res, 400, "board_id must be a valid integer");
      return nullptr;
    }

    if (!jsonBody["name"].is_string()) {
      this->writeError(res, 400, "name must be a string");
      return nullptr;
    }
    const auto name = jsonBody["name"].get<std::string>();

    auto parseIds = [](const nlohmann::json& arr,
                       std::vector<int32_t>& out) {
      if (!arr.is_array()) {
        return;
      }
      for (const auto& id : arr) {
        if (id.is_number_integer()) {
          out.push_back(id.get<int32_t>());
        } else if (id.is_string()) {
          try {
            out.push_back(std::stoi(id.get<std::string>()));
          } catch (...) {
          }
        }
      }
    };

    std::vector<int32_t> memberIds;
    std::vector<int32_t> adminIds;
    if (jsonBody.contains("member_ids")) {
      parseIds(jsonBody["member_ids"], memberIds);
    }
    if (jsonBody.contains("admin_ids")) {
      parseIds(jsonBody["admin_ids"], adminIds);
    }

    // Убираем дубликаты, сохраняя порядок.
    auto dedupe = [](std::vector<int32_t>& v) {
      std::vector<int32_t> seen;
      v.erase(std::remove_if(v.begin(), v.end(),
                             [&seen](int32_t id) {
                               if (std::ranges::find(seen, id) != seen.end()) {
                                 return true;
                               }
                               seen.push_back(id);
                               return false;
                             }),
              v.end());
    };
    dedupe(memberIds);
    dedupe(adminIds);

    // Инициатор обновления должен оставаться участником и админом,
    // иначе следующий вызов UpdateBoard провалит проверку isAdmin.
    if (std::ranges::find(memberIds, userId) == memberIds.end()) {
      memberIds.push_back(userId);
    }
    if (std::ranges::find(adminIds, userId) == adminIds.end()) {
      adminIds.push_back(userId);
    }

    logger->Info("UpdateBoard: board_id=" + std::to_string(boardId) +
                 " user_id=" + std::to_string(userId) +
                 " members=" + std::to_string(memberIds.size()) +
                 " admins=" + std::to_string(adminIds.size()));

    auto [board, updateErr] = this->boardService->UpdateBoard(
        boardId, name, memberIds, adminIds, userId);
    if (updateErr) {
      logger->Error("UpdateBoard failed: " + updateErr->What());
      this->writeError(res, 403, updateErr->What());
      return nullptr;
    }

    this->writeJson(res, 200, board);
    return nullptr;
  } catch (const std::exception& ex) {
    logger->Error(std::string("UpdateBoard exception: ") + ex.what());
    this->writeError(res, 500, std::string("Internal error: ") + ex.what());
    return nullptr;
  } catch (...) {
    logger->Error("UpdateBoard: unknown exception");
    this->writeError(res, 500, "Internal error");
    return nullptr;
  }
}

// ── Board: Delete
// ────────────────────────────────────────────────────────────

error RequestRouter::HandleBoardDelete(const crow::request& req,
                                       crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "BoardDeleteHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  const auto boardIdStr = req.url_params.get("board_id");
  if (!boardIdStr) {
    this->writeError(res, 400, "Missing query parameter: board_id");
    return nullptr;
  }

  int64_t boardId = 0;
  try {
    boardId = std::stoll(boardIdStr);
  } catch (...) {
    this->writeError(res, 400, "Invalid board_id parameter");
    return nullptr;
  }

  const auto err = this->boardService->DeleteBoard(boardId, userId);
  if (err) {
    logger->Error("DeleteBoard failed: " + err->What());
    this->writeError(res, 403, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Column: Create
// ───────────────────────────────────────────────────────────

error RequestRouter::HandleColumnCreate(const crow::request& req,
                                        crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "ColumnCreateHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("board_id") || !jsonBody.contains("name")) {
    this->writeError(res, 400, "Missing required fields: board_id, name");
    return nullptr;
  }

  const auto boardId = jsonBody["board_id"].get<int64_t>();
  const auto name = jsonBody["name"].get<std::string>();

  auto [column, createErr] =
      this->boardService->CreateColumn(boardId, name, userId);
  if (createErr) {
    logger->Error("CreateColumn failed: " + createErr->What());
    this->writeError(res, 403, createErr->What());
    return nullptr;
  }

  this->writeJson(res, 201, column);
  return nullptr;
}

// ── Column: Update
// ───────────────────────────────────────────────────────────

error RequestRouter::HandleColumnUpdate(const crow::request& req,
                                        crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "ColumnUpdateHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("column_id") || !jsonBody.contains("board_id") ||
      !jsonBody.contains("name")) {
    this->writeError(res, 400, "Missing required fields");
    return nullptr;
  }

  const auto columnId = jsonBody["column_id"].get<int64_t>();
  const auto boardId = jsonBody["board_id"].get<int64_t>();
  const auto name = jsonBody["name"].get<std::string>();

  auto [column, updateErr] =
      this->boardService->UpdateColumn(columnId, boardId, name, userId);
  if (updateErr) {
    logger->Error("UpdateColumn failed: " + updateErr->What());
    this->writeError(res, 403, updateErr->What());
    return nullptr;
  }

  this->writeJson(res, 200, column);
  return nullptr;
}

// ── Column: Delete
// ───────────────────────────────────────────────────────────

error RequestRouter::HandleColumnDelete(const crow::request& req,
                                        crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "ColumnDeleteHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  const auto columnIdStr = req.url_params.get("column_id");
  const auto boardIdStr = req.url_params.get("board_id");

  if (!columnIdStr || !boardIdStr) {
    this->writeError(
        res, 400, "Missing query parameters: column_id, board_id required");
    return nullptr;
  }

  int64_t columnId = 0;
  int64_t boardId = 0;
  try {
    columnId = std::stoll(columnIdStr);
    boardId = std::stoll(boardIdStr);
  } catch (...) {
    this->writeError(res, 400, "Invalid parameter");
    return nullptr;
  }

  const auto err = this->boardService->DeleteColumn(columnId, boardId, userId);
  if (err) {
    logger->Error("DeleteColumn failed: " + err->What());
    this->writeError(res, 403, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Card: Create
// ─────────────────────────────────────────────────────────────

error RequestRouter::HandleCardCreate(const crow::request& req,
                                      crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CardCreateHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [creatorId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("column_id") || !jsonBody.contains("board_id") ||
      !jsonBody.contains("title")) {
    this->writeError(res, 400,
                     "Missing required fields: column_id, board_id, title");
    return nullptr;
  }

  const auto columnId = jsonBody["column_id"].get<int64_t>();
  const auto boardId = jsonBody["board_id"].get<int64_t>();
  const auto title = jsonBody["title"].get<std::string>();
  const auto description = jsonBody.value("description", std::string{});
  const auto priority = jsonBody.value("priority", std::string{"medium"});
  const auto deadline = jsonBody.value("deadline", int64_t{0});
  const auto assigneeId = jsonBody.value("assignee_id", int32_t{0});

  auto [card, createErr] =
      this->boardService->CreateCard(columnId, boardId, title, description,
                                     priority, deadline, assigneeId, creatorId);
  if (createErr) {
    logger->Error("CreateCard failed: " + createErr->What());
    this->writeError(res, 403, createErr->What());
    return nullptr;
  }

  this->writeJson(res, 201, card);
  return nullptr;
}

// ── Card: Update
// ─────────────────────────────────────────────────────────────

error RequestRouter::HandleCardUpdate(const crow::request& req,
                                      crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CardUpdateHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("card_id") || !jsonBody.contains("board_id") ||
      !jsonBody.contains("title")) {
    this->writeError(res, 400,
                     "Missing required fields: card_id, board_id, title");
    return nullptr;
  }

  const auto cardId = jsonBody["card_id"].get<int64_t>();
  const auto boardId = jsonBody["board_id"].get<int64_t>();
  const auto title = jsonBody["title"].get<std::string>();
  const auto description = jsonBody.value("description", std::string{});
  const auto priority = jsonBody.value("priority", std::string{"medium"});
  const auto deadline = jsonBody.value("deadline", int64_t{0});
  const auto assigneeId = jsonBody.value("assignee_id", int32_t{0});

  auto [card, updateErr] =
      this->boardService->UpdateCard(cardId, boardId, title, description,
                                     priority, deadline, assigneeId, userId);
  if (updateErr) {
    logger->Error("UpdateCard failed: " + updateErr->What());
    this->writeError(res, 403, updateErr->What());
    return nullptr;
  }

  this->writeJson(res, 200, card);
  return nullptr;
}

// ── Card: Move
// ───────────────────────────────────────────────────────────────

error RequestRouter::HandleCardMove(const crow::request& req,
                                    crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CardMoveHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!jsonBody.contains("card_id") || !jsonBody.contains("board_id") ||
      !jsonBody.contains("new_column_id")) {
    this->writeError(
        res, 400,
        "Missing required fields: card_id, board_id, new_column_id");
    return nullptr;
  }

  const auto cardId = jsonBody["card_id"].get<int64_t>();
  const auto boardId = jsonBody["board_id"].get<int64_t>();
  const auto newColumnId = jsonBody["new_column_id"].get<int64_t>();
  const auto newPosition = jsonBody.value("new_position", int32_t{0});

  auto [card, moveErr] = this->boardService->MoveCard(
      cardId, boardId, newColumnId, newPosition, userId);
  if (moveErr) {
    logger->Error("MoveCard failed: " + moveErr->What());
    this->writeError(res, 403, moveErr->What());
    return nullptr;
  }

  this->writeJson(res, 200, card);
  return nullptr;
}

// ── Card: Delete
// ─────────────────────────────────────────────────────────────

error RequestRouter::HandleCardDelete(const crow::request& req,
                                      crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CardDeleteHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  const auto cardIdStr = req.url_params.get("card_id");
  const auto boardIdStr = req.url_params.get("board_id");

  if (!cardIdStr || !boardIdStr) {
    this->writeError(res, 400,
                     "Missing query parameters: card_id, board_id required");
    return nullptr;
  }

  int64_t cardId = 0;
  int64_t boardId = 0;
  try {
    cardId = std::stoll(cardIdStr);
    boardId = std::stoll(boardIdStr);
  } catch (...) {
    this->writeError(res, 400, "Invalid parameter");
    return nullptr;
  }

  const auto err = this->boardService->DeleteCard(cardId, boardId, userId);
  if (err) {
    logger->Error("DeleteCard failed: " + err->What());
    this->writeError(res, 403, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Board: Get Employees
// ─────────────────────────────────────────────────────

error RequestRouter::HandleBoardGetEmployees(const crow::request& /*req*/,
                                             crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "BoardEmployeesHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [employees, err] = this->boardService->GetEmployees();
  if (err) {
    logger->Error("GetEmployees failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["employees"] = employees;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Board: Card details (checklist + comments)
// ────────────────────────────────────

error RequestRouter::HandleCardGetDetails(const crow::request& req,
                                          crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CardGetDetailsHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  const auto cardIdStr = req.url_params.get("card_id");
  const auto boardIdStr = req.url_params.get("board_id");

  if (!cardIdStr || !boardIdStr) {
    this->writeError(res, 400,
                     "Missing query parameters: card_id, board_id required");
    return nullptr;
  }

  int64_t cardId = 0;
  int64_t boardId = 0;
  try {
    cardId = std::stoll(cardIdStr);
    boardId = std::stoll(boardIdStr);
  } catch (...) {
    this->writeError(res, 400, "Invalid parameter");
    return nullptr;
  }

  auto [details, err] =
      this->boardService->GetCardDetails(cardId, boardId, userId);
  if (err) {
    logger->Error("GetCardDetails failed: " + err->What());
    this->writeError(res, 403, err->What());
    return nullptr;
  }
  this->writeJson(res, 200, details);
  return nullptr;
}

error RequestRouter::HandleCardAddChecklistItem(const crow::request& req,
                                                crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CardAddChecklistItemHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json body;
  try {
    body = nlohmann::json::parse(req.body);
  } catch (...) {
    this->writeError(res, 400, "Invalid JSON body");
    return nullptr;
  }

  if (!body.contains("card_id") || !body.contains("board_id") ||
      !body.contains("text")) {
    this->writeError(res, 400, "Missing fields: card_id, board_id, text");
    return nullptr;
  }

  const auto cardId = body["card_id"].get<int64_t>();
  const auto boardId = body["board_id"].get<int64_t>();
  const auto text = body["text"].get<std::string>();

  auto [item, err] =
      this->boardService->AddChecklistItem(cardId, boardId, text, userId);
  if (err) {
    logger->Error("AddChecklistItem failed: " + err->What());
    this->writeError(res, 403, err->What());
    return nullptr;
  }
  this->writeJson(res, 201, item);
  return nullptr;
}

error RequestRouter::HandleCardUpdateChecklistItem(const crow::request& req,
                                                   crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CardUpdateChecklistItemHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json body;
  try {
    body = nlohmann::json::parse(req.body);
  } catch (...) {
    this->writeError(res, 400, "Invalid JSON body");
    return nullptr;
  }

  if (!body.contains("item_id") || !body.contains("card_id") ||
      !body.contains("board_id")) {
    this->writeError(res, 400,
                     "Missing fields: item_id, card_id, board_id");
    return nullptr;
  }

  const auto itemId = body["item_id"].get<int64_t>();
  const auto cardId = body["card_id"].get<int64_t>();
  const auto boardId = body["board_id"].get<int64_t>();
  const auto text = body.value("text", std::string{});
  const auto isDone = body.value("is_done", false);

  auto [item, err] = this->boardService->UpdateChecklistItem(
      itemId, cardId, boardId, text, isDone, userId);
  if (err) {
    logger->Error("UpdateChecklistItem failed: " + err->What());
    this->writeError(res, 403, err->What());
    return nullptr;
  }
  this->writeJson(res, 200, item);
  return nullptr;
}

error RequestRouter::HandleCardDeleteChecklistItem(const crow::request& req,
                                                   crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CardDeleteChecklistItemHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  const auto itemIdStr = req.url_params.get("item_id");
  const auto cardIdStr = req.url_params.get("card_id");
  const auto boardIdStr = req.url_params.get("board_id");

  if (!itemIdStr || !cardIdStr || !boardIdStr) {
    this->writeError(
        res, 400,
        "Missing query parameters: item_id, card_id, board_id required");
    return nullptr;
  }

  int64_t itemId = 0;
  int64_t cardId = 0;
  int64_t boardId = 0;
  try {
    itemId = std::stoll(itemIdStr);
    cardId = std::stoll(cardIdStr);
    boardId = std::stoll(boardIdStr);
  } catch (...) {
    this->writeError(res, 400, "Invalid parameter");
    return nullptr;
  }

  const auto err = this->boardService->DeleteChecklistItem(itemId, cardId,
                                                           boardId, userId);
  if (err) {
    logger->Error("DeleteChecklistItem failed: " + err->What());
    this->writeError(res, 403, err->What());
    return nullptr;
  }
  nlohmann::json response = nlohmann::json::object();
  response["success"] = true;
  this->writeJson(res, 200, response);
  return nullptr;
}

error RequestRouter::HandleCardAddComment(const crow::request& req,
                                          crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CardAddCommentHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json body;
  try {
    body = nlohmann::json::parse(req.body);
  } catch (...) {
    this->writeError(res, 400, "Invalid JSON body");
    return nullptr;
  }

  if (!body.contains("card_id") || !body.contains("board_id") ||
      !body.contains("text")) {
    this->writeError(res, 400, "Missing fields: card_id, board_id, text");
    return nullptr;
  }

  const auto cardId = body["card_id"].get<int64_t>();
  const auto boardId = body["board_id"].get<int64_t>();
  const auto text = body["text"].get<std::string>();

  auto [comment, err] =
      this->boardService->AddComment(cardId, boardId, text, userId);
  if (err) {
    logger->Error("AddComment failed: " + err->What());
    this->writeError(res, 403, err->What());
    return nullptr;
  }
  this->writeJson(res, 201, comment);
  return nullptr;
}

error RequestRouter::HandleCardUpdateComment(const crow::request& req,
                                             crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CardUpdateCommentHandler";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->boardService) {
    this->writeError(res, 503, "Board service unavailable");
    return nullptr;
  }

  nlohmann::json body;
  try {
    body = nlohmann::json::parse(req.body);
  } catch (...) {
    this->writeError(res, 400, "Invalid JSON body");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  if (!body.contains("comment_id") || !body.contains("card_id") ||
      !body.contains("board_id") || !body.contains("text")) {
    this->writeError(
        res, 400, "Missing fields: comment_id, card_id, board_id, text");
    return nullptr;
  }

  const auto commentId = body["comment_id"].get<int64_t>();
  const auto cardId = body["card_id"].get<int64_t>();
  const auto boardId = body["board_id"].get<int64_t>();
  const auto text = body["text"].get<std::string>();

  auto [comment, err] = this->boardService->UpdateComment(commentId, cardId,
                                                          boardId, text, userId);
  if (err) {
    logger->Error("UpdateComment failed: " + err->What());
    this->writeError(res, 403, err->What());
    return nullptr;
  }
  this->writeJson(res, 200, comment);
  return nullptr;
}

// ── Calendar
// ──────────────────────────────────────────────────────────────────

error RequestRouter::HandleCalendarCreateEvent(const crow::request& req,
                                               crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CalendarCreateEvent";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->calendarService) {
    this->writeError(res, 503, "Calendar service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json body;
  if (const auto err = this->parseJsonBody(req.body, body); err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!body.contains("title") || !body.contains("event_date") ||
      !body.contains("event_time")) {
    this->writeError(res, 400, "Missing required fields");
    return nullptr;
  }

  const std::string title = body["title"].get<std::string>();
  const int64_t eventDate = body["event_date"].get<int64_t>();
  const std::string eventTime = body["event_time"].get<std::string>();
  const int32_t departmentId =
      body.contains("department_id") ? body["department_id"].get<int32_t>() : 0;

  auto [event, err] = this->calendarService->CreateEvent(
      userId, title, eventDate, eventTime, departmentId);
  if (err) {
    logger->Error("CreateEvent failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  this->writeJson(res, 200, event);
  return nullptr;
}

error RequestRouter::HandleCalendarGetEvents(const crow::request& req,
                                             crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CalendarGetEvents";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->calendarService) {
    this->writeError(res, 503, "Calendar service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  const auto dateFromStr = req.url_params.get("date_from");
  const auto dateToStr = req.url_params.get("date_to");

  if (!dateFromStr || !dateToStr) {
    this->writeError(res, 400, "Missing date_from or date_to");
    return nullptr;
  }

  const int64_t dateFrom = std::stoll(dateFromStr);
  const int64_t dateTo = std::stoll(dateToStr);

  auto [events, err] =
      this->calendarService->GetEvents(userId, dateFrom, dateTo);
  if (err) {
    logger->Error("GetEvents failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["events"] = events;
  this->writeJson(res, 200, response);
  return nullptr;
}

error RequestRouter::HandleCalendarUpcoming(const crow::request& req,
                                            crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CalendarUpcoming";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->calendarService) {
    this->writeError(res, 503, "Calendar service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  const auto daysStr = req.url_params.get("days");
  const int32_t days = daysStr ? std::stoi(daysStr) : 3;

  auto [events, err] = this->calendarService->GetUpcomingEvents(userId, days);
  if (err) {
    logger->Error("GetUpcomingEvents failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  nlohmann::json response = nlohmann::json::object();
  response["events"] = events;
  this->writeJson(res, 200, response);
  return nullptr;
}

error RequestRouter::HandleCalendarMarkRead(const crow::request& req,
                                            crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CalendarMarkRead";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->calendarService) {
    this->writeError(res, 503, "Calendar service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json body;
  if (const auto err = this->parseJsonBody(req.body, body); err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!body.contains("event_id")) {
    this->writeError(res, 400, "Missing event_id");
    return nullptr;
  }

  const int64_t eventId = body["event_id"].get<int64_t>();

  auto [result, err] = this->calendarService->MarkEventRead(eventId, userId);
  if (err) {
    logger->Error("MarkEventRead failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  this->writeJson(res, 200, result);
  return nullptr;
}

error RequestRouter::HandleCalendarDeleteEvent(const crow::request& req,
                                               crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CalendarDeleteEvent";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->calendarService) {
    this->writeError(res, 503, "Calendar service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  const auto eventIdStr = req.url_params.get("event_id");
  if (!eventIdStr) {
    this->writeError(res, 400, "Missing event_id");
    return nullptr;
  }

  const int64_t eventId = std::stoll(eventIdStr);

  if (const auto err = this->calendarService->DeleteEvent(eventId, userId);
      err) {
    logger->Error("DeleteEvent failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  this->writeJson(res, 200, nlohmann::json{{"ok", true}});
  return nullptr;
}

error RequestRouter::HandleCalendarDeptHead(const crow::request& req,
                                            crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "CalendarDeptHead";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  if (!this->calendarService) {
    this->writeError(res, 503, "Calendar service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  auto [result, err] = this->calendarService->IsUserDepartmentHead(userId);
  if (err) {
    logger->Error("IsUserDepartmentHead failed: " + err->What());
    this->writeError(res, 500, err->What());
    return nullptr;
  }

  this->writeJson(res, 200, result);
  return nullptr;
}

// ── Ping (public availability check)
// ────────────────────────────────────────────────────────────────────────────

error RequestRouter::HandlePing(const crow::request& /*req*/,
                                crow::response& res) {
  this->writeJson(res, 200,
                  nlohmann::json{{"status", "ok"}, {"app", "pulse"}});
  return nullptr;
}

// ── Client Config (public GET + admin POST)
// ─────────────────────────────────────────

error RequestRouter::HandleGetClientConfig(const crow::request& /*req*/,
                                           crow::response& res) {
  const auto configPath =
      std::filesystem::canonical("/proc/self/exe").parent_path() /
      "client_config.json";
  nlohmann::json config = nlohmann::json::object();
  std::ifstream f(configPath);
  if (f.is_open()) {
    try {
      config = nlohmann::json::parse(f);
    } catch (...) {
    }
  }
  if (!config.contains("api_base")) config["api_base"] = "";
  this->writeJson(res, 200, config);
  return nullptr;
}

error RequestRouter::HandleAdminSaveClientConfig(const crow::request& req,
                                                 crow::response& res) {
  if (!this->fileManagerService) {
    this->writeError(res, 503, "File manager service unavailable");
    return nullptr;
  }
  const auto authHeader = req.get_header_value("Authorization");
  if (authHeader.size() < 8) {
    this->writeError(res, 401, "Missing Authorization header");
    return nullptr;
  }
  const auto token = authHeader.substr(7);
  auto [adminInfo, tokenErr] =
      this->fileManagerService->ValidateAdminToken(token);
  if (tokenErr) {
    this->writeError(res, 401, tokenErr->What());
    return nullptr;
  }

  nlohmann::json body;
  try {
    body = nlohmann::json::parse(req.body);
  } catch (...) {
    this->writeError(res, 400, "Invalid JSON");
    return nullptr;
  }

  if (!body.contains("api_base") || !body["api_base"].is_string()) {
    this->writeError(res, 400, "Missing api_base field");
    return nullptr;
  }

  const auto configPath =
      std::filesystem::canonical("/proc/self/exe").parent_path() /
      "client_config.json";
  try {
    if (std::filesystem::exists(configPath))
      std::filesystem::remove(configPath);
    std::ofstream f(configPath);
    nlohmann::json cfg;
    cfg["api_base"] = body["api_base"].get<std::string>();
    f << cfg.dump(2);
  } catch (const std::exception& e) {
    this->writeError(res, 500, e.what());
    return nullptr;
  }

  this->writeJson(res, 200, nlohmann::json{{"ok", true}});
  return nullptr;
}

// ── TeleMost: Create room
// ─────────────────────────────────────────────────────

error RequestRouter::HandleTeleMostCreateRoom(const crow::request& req,
                                              crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "TeleMostCreateRoom";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->teleMostService) {
    this->writeError(res, 503, "TeleMost service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  auto [room, cErr] = this->teleMostService->CreateRoom(userId);
  if (cErr) {
    logger->Error("CreateRoom failed: " + cErr->What());
    this->writeError(res, 500, cErr->What());
    return nullptr;
  }

  logger->Info("Room created: " + room["room_id"].get<std::string>());
  this->writeJson(res, 201, room);
  return nullptr;
}

// ── TeleMost: Join room
// ───────────────────────────────────────────────────────

error RequestRouter::HandleTeleMostJoinRoom(const crow::request& req,
                                            crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "TeleMostJoinRoom";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->teleMostService) {
    this->writeError(res, 503, "TeleMost service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  nlohmann::json body;
  if (const auto err = this->parseJsonBody(req.body, body); err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!body.contains("room_id")) {
    this->writeError(res, 400, "Missing field: room_id");
    return nullptr;
  }

  const auto roomId = body["room_id"].get<std::string>();

  auto [room, jErr] = this->teleMostService->JoinRoom(roomId, userId);
  if (jErr) {
    logger->Error("JoinRoom failed: " + jErr->What());
    this->writeError(res, 500, jErr->What());
    return nullptr;
  }

  logger->Info("User " + std::to_string(userId) + " joined room " + roomId);
  this->writeJson(res, 200, room);
  return nullptr;
}

// ── TeleMost: Get room
// ────────────────────────────────────────────────────────

error RequestRouter::HandleTeleMostGetRoom(const crow::request& req,
                                           crow::response& res) {
  if (!this->teleMostService) {
    this->writeError(res, 503, "TeleMost service unavailable");
    return nullptr;
  }

  const auto roomId = req.url_params.get("room_id");
  if (!roomId) {
    this->writeError(res, 400, "Missing query param: room_id");
    return nullptr;
  }

  auto [room, err] = this->teleMostService->GetRoom(roomId);
  if (err) {
    this->writeError(res, 404, err->What());
    return nullptr;
  }

  this->writeJson(res, 200, room);
  return nullptr;
}

// ── TeleMost: Send signal
// ─────────────────────────────────────────────────────

error RequestRouter::HandleTeleMostSendSignal(const crow::request& req,
                                              crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "TeleMostSendSignal";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->teleMostService) {
    this->writeError(res, 503, "TeleMost service unavailable");
    return nullptr;
  }

  nlohmann::json body;
  if (const auto err = this->parseJsonBody(req.body, body); err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!body.contains("room_id") || !body.contains("from_user_id") ||
      !body.contains("type") || !body.contains("payload")) {
    this->writeError(res, 400,
                     "Missing fields: room_id, from_user_id, type, payload");
    return nullptr;
  }

  const auto roomId = body["room_id"].get<std::string>();
  const auto fromUserId = body["from_user_id"].get<int32_t>();
  const auto toUserId = body.value("to_user_id", 0);
  const auto type = body["type"].get<std::string>();
  const auto payload = body["payload"].get<std::string>();

  const auto sErr = this->teleMostService->SendSignal(roomId, fromUserId,
                                                      toUserId, type, payload);
  if (sErr) {
    logger->Error("SendSignal failed: " + sErr->What());
    this->writeError(res, 500, sErr->What());
    return nullptr;
  }

  this->writeJson(res, 200, nlohmann::json{{"ok", true}});
  return nullptr;
}

// ── TeleMost: Get signals (polling) ──────────────────────────────────────────

error RequestRouter::HandleTeleMostGetSignals(const crow::request& req,
                                              crow::response& res) {
  if (!this->teleMostService) {
    this->writeError(res, 503, "TeleMost service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  auto [signals, gErr] = this->teleMostService->GetSignals(userId);
  if (gErr) {
    this->writeError(res, 500, gErr->What());
    return nullptr;
  }

  this->writeJson(res, 200, nlohmann::json{{"signals", signals}});
  return nullptr;
}

// ── TeleMost: Close room
// ──────────────────────────────────────────────────────

error RequestRouter::HandleTeleMostCloseRoom(const crow::request& req,
                                             crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "TeleMostCloseRoom";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->teleMostService) {
    this->writeError(res, 503, "TeleMost service unavailable");
    return nullptr;
  }

  auto [userId, authErr] = this->requireAuth(req);
  if (authErr) {
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  const auto roomIdParam = req.url_params.get("room_id");
  if (!roomIdParam) {
    this->writeError(res, 400, "Missing query param: room_id");
    return nullptr;
  }

  const auto lErr = this->teleMostService->CloseRoom(roomIdParam, userId);
  if (lErr) {
    logger->Error("CloseRoom failed: " + lErr->What());
    this->writeError(res, 500, lErr->What());
    return nullptr;
  }

  logger->Info("User " + std::to_string(userId) + " left room " +
               std::string(roomIdParam));
  this->writeJson(res, 200, nlohmann::json{{"ok", true}});
  return nullptr;
}

// ── TeleMost: Notify callee about incoming call
// ──────────────────────────────────────────────

error RequestRouter::HandleTeleMostNotify(const crow::request& req,
                                          crow::response& res) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "TeleMostNotify";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->calendarService) {
    this->writeError(res, 503, "Calendar service unavailable");
    return nullptr;
  }

  nlohmann::json body;
  if (const auto err = this->parseJsonBody(req.body, body); err) {
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  if (!body.contains("callee_id") || !body["callee_id"].is_number_integer() ||
      !body.contains("caller_name") || !body.contains("room_id")) {
    this->writeError(res, 400, "Missing fields: callee_id, caller_name, room_id");
    return nullptr;
  }

  const auto calleeId   = body["callee_id"].get<int32_t>();
  const auto callerName = body["caller_name"].get<std::string>();
  const auto roomId     = body["room_id"].get<std::string>();

  // Create an unread calendar notification visible only to the callee
  const auto title = callerName + " приглашает вас в видеозвонок. ID комнаты: " + roomId;
  const auto nowUnix =
      std::chrono::duration_cast<std::chrono::seconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count();

  auto [eventJson, createErr] = this->calendarService->CreateEvent(
      calleeId, title, nowUnix, "00:00", 0);
  if (createErr) {
    logger->Warning("Failed to create call notification: " + createErr->What());
    this->writeError(res, 500, createErr->What());
    return nullptr;
  }

  logger->Info("Call notification sent to user_id=" + std::to_string(calleeId));
  this->writeJson(res, 200, nlohmann::json{{"ok", true}});
  return nullptr;
}

}  // namespace webCore
