#include "request_router.hpp"

namespace webCore {

namespace config {
inline constexpr auto MessengerGrpcAddress = "localhost:50051";
}  // namespace config

// ── Constructor
// ────────────────────────────────────────────────────────────────

RequestRouter::RequestRouter() {
  this->authService = std::make_unique<AuthService>();

  auto [service, err] =
      messenger::MessengerService::Create(config::MessengerGrpcAddress);
  if (err) {
    auto logger = kvalog::CreateLogger("web", "RequestRouter");
    logger.Error("Failed to create MessengerService: " + err->What());
  } else {
    this->messengerService = std::move(service);
  }
}

RequestRouterPtr RequestRouter::Create() {
  return std::make_shared<RequestRouter>();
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

  auto [token, authErr] = this->authService->Authenticate(jsonBody);
  if (authErr) {
    logger.Error(authErr->What());
    this->writeError(res, 401, authErr->What());
    return nullptr;
  }

  logger.Info("Authentication successful");
  this->writeJson(res, 200, {{"token", token}});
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
  this->writeJson(res, 200, {{"message_id", messageId}, {"sent_at", sentAt}});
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

  const auto chatIdStr = req.url_params.get("chat_id");
  const auto limitStr = req.url_params.get("limit");
  const auto offsetStr = req.url_params.get("offset");
  const auto afterMessageStr = req.url_params.get("after_message_id");

  if (!chatIdStr) {
    this->writeError(res, 400, "Missing query parameter: chat_id");
    return nullptr;
  }

  const int32_t chatId = std::stoi(chatIdStr);
  const int32_t limit = limitStr ? std::stoi(limitStr) : 50;
  const int32_t offset = offsetStr ? std::stoi(offsetStr) : 0;
  const int64_t afterMessageId =
      afterMessageStr ? std::stoll(afterMessageStr) : 0;

  auto [messages, histErr] =
      this->messengerService->GetHistory(chatId, limit, offset, afterMessageId);
  if (histErr) {
    logger.Error("History load failed: " + histErr->What());
    this->writeError(res, 500, histErr->What());
    return nullptr;
  }

  logger.Info("Returned " + std::to_string(messages.size()) + " messages");
  this->writeJson(res, 200, {{"messages", messages}});
  return nullptr;
}

}  // namespace webCore