#include "request_router.hpp"

#include "config_loader.hpp"

namespace webCore {

// ── Factory
// ────────────────────────────────────────────────────────────────────────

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

  // Load gRPC config and initialize messenger service
  auto [grpcLoader, grpcLoadErr] =
      config::ConfigLoader::Load(config.grpcConfigPath);
  if (grpcLoadErr) {
    logger.Error("Failed to load gRPC config: " + grpcLoadErr->What());
  } else {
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
  }
}

// ── JSON Helpers
// ───────────────────────────────────────────────────────────────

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
  res.add_header("Content-Type", "application/json");
  res.write(body.dump());
  res.end();
}

void RequestRouter::writeJson(crow::response& res, int code,
                              const nlohmann::json& body) {
  res.code = code;
  res.add_header("Content-Type", "application/json");
  res.write(body.dump());
  res.end();
}

// ── Auth
// ───────────────────────────────────────────────────────────────────────

error RequestRouter::HandleAuthRequest(const crow::request& req,
                                       crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "AuthHandler");

  if (!this->authService) {
    this->writeError(res, 503, "Auth service unavailable");
    return nullptr;
  }

  // Parse request body
  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    logger.Warning("Failed to parse JSON in auth request");
    this->writeError(res, 400, "Invalid JSON");
    return nullptr;
  }

  // Validate request type
  err = this->validateRequestType(jsonBody, "authRequest");
  if (err) {
    logger.Warning(err->What());
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  // Authenticate
  auto [token, authErr] = this->authService->Authenticate(jsonBody);
  if (authErr) {
    logger.Error(authErr->What());
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  logger.Info("Authentication successful");
  nlohmann::json response = nlohmann::json::object();
  response["token"] = token;
  this->writeJson(res, 200, response);
  return nullptr;
}

// ── Profile
// ────────────────────────────────────────────────────────────────────

error RequestRouter::HandleProfileRequest(const crow::request& /*req*/,
                                          crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "ProfileHandler");

  const nlohmann::json profileData = {
      {"avatar", "👤"},
      {"full_name", "Иванов Иван Иванович"},
      {"email", "ivanov@example.com"},
      {"position", "Разработчик ПО"},
      {"folders_list",
       {"Проекты", "Документация", "Отчёты Q1–Q4", "HR-документы",
        "Общие ресурсы"}},
  };

  logger.Info("Profile data sent");
  this->writeJson(res, 200, profileData);
  return nullptr;
}

// ── Messenger: Send
// ────────────────────────────────────────────────────────────

error RequestRouter::HandleMessengerSend(const crow::request& req,
                                         crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "MessengerSendHandler");

  if (!this->messengerService) {
    this->writeError(res, 503, "Messenger service unavailable");
    return nullptr;
  }

  // Parse request body
  nlohmann::json jsonBody;
  auto err = this->parseJsonBody(req.body, jsonBody);
  if (err) {
    logger.Warning("Failed to parse JSON: " + err->What());
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  // Validate request type
  err = this->validateRequestType(jsonBody, "sendMessage");
  if (err) {
    logger.Warning(err->What());
    this->writeError(res, 400, err->What());
    return nullptr;
  }

  // Send message via gRPC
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
// ─────────────────────────────────────────────────────────

error RequestRouter::HandleMessengerHistory(const crow::request& req,
                                            crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "MessengerHistoryHandler");

  if (!this->messengerService) {
    this->writeError(res, 503, "Messenger service unavailable");
    return nullptr;
  }

  // Read query parameters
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
  const auto afterMessageId =
      afterMessageStr ? static_cast<int64_t>(std::stoll(afterMessageStr))
                      : int64_t{0};

  // Fetch history from gRPC
  auto [messages, histErr] =
      this->messengerService->GetHistory(chatId, limit, offset, afterMessageId);
  if (histErr) {
    logger.Error("History load failed: " + histErr->What());
    this->writeError(res, 500, histErr->What());
    return nullptr;
  }

  logger.Info("Returned " + std::to_string(messages.size()) + " messages");
  nlohmann::json response = nlohmann::json::object();
  response["messages"] = messages;
  this->writeJson(res, 200, response);
  return nullptr;
}

}  // namespace webCore