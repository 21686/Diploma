#include "request_router.hpp"

#include <crow.h>
#include <errors/errors.hpp>
#include <kvalog/kvalog.hpp>
#include <nlohmann/json.hpp>

namespace webCore {

RequestRouter::RequestRouter()
    : authService_(std::make_unique<AuthService>()) {}

std::unique_ptr<RequestRouter> RequestRouter::Create() {
    return std::unique_ptr<RequestRouter>(new RequestRouter());
}

error RequestRouter::ParseJsonBody(const std::string& body,
                                   nlohmann::json& outJson) {
  try {
    outJson = nlohmann::json::parse(body);
    return nullptr;
  } catch (const nlohmann::json::exception&) {
    return errors::New("Invalid JSON format");
  }
}

error RequestRouter::ValidateRequestType(const nlohmann::json& json,
                                         const std::string& expectedType) {
  if (!json.contains("requestType")) {
    return errors::New("Missing 'requestType' field");
  }

  if (!json["requestType"].is_string()) {
    return errors::New("'requestType' must be a string");
  }

  if (json["requestType"] != expectedType) {
    return errors::New("Unexpected requestType");
  }

  return nullptr;
}

// Вспомогательная функция для безопасного экранирования JSON-строк
std::string escapeJsonString(const std::string& input) {
  std::string output;
  output.reserve(input.size() * 2);
  for (char c : input) {
    switch (c) {
      case '"': output += "\\\""; break;
      case '\\': output += "\\\\"; break;
      case '\b': output += "\\b"; break;
      case '\f': output += "\\f"; break;
      case '\n': output += "\\n"; break;
      case '\r': output += "\\r"; break;
      case '\t': output += "\\t"; break;
      default:
        if (c >= 0 && c <= 0x1F) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          output += buf;
        } else {
          output += c;
        }
    }
  }
  return output;
}
error RequestRouter::HandleAuthRequest(const crow::request& req,
                                       crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "AuthHandler");

  nlohmann::json jsonBody;
  auto err = ParseJsonBody(req.body, jsonBody);
  if (err) {
    res.code = 400;
    res.add_header("Content-Type", "application/json");
    res.write(R"({"error": "Invalid JSON"})");
    logger.Warning("Failed to parse JSON in auth request");
    res.end(); // ← ДОБАВЛЕНО
    return nullptr;
  }

  err = ValidateRequestType(jsonBody, "authRequest");
  if (err) {
    res.code = 400;
    res.add_header("Content-Type", "application/json");
    std::string safeMsg = escapeJsonString(err->What());
    res.write(R"({"error": ")" + safeMsg + "\"}");
    logger.Warning(std::string(err->What()));
    res.end(); // ← ДОБАВЛЕНО
    return nullptr;
  }

  auto [token, authErr] = authService_->Authenticate(jsonBody);
  if (authErr) {
    res.code = 401;
    res.add_header("Content-Type", "application/json");
    std::string safeMsg = escapeJsonString(authErr->What());
    res.write(R"({"error": ")" + safeMsg + "\"}");
    logger.Error(std::string(authErr->What()));
  } else {
    res.code = 200;
    res.add_header("Content-Type", "application/json");
    std::string safeToken = escapeJsonString(token);
    res.write(R"({"token": ")" + safeToken + "\"}");
    logger.Info("Authentication successful");
  }
  res.end(); // ← ДОБАВЛЕНО (для обоих случаев: успех и ошибка)
  return nullptr;
}

error RequestRouter::HandleProfileRequest(const crow::request& req,
                                          crow::response& res) {
  static auto logger = kvalog::CreateLogger("web", "ProfileHandler");

  nlohmann::json profileData = {{"avatar", "👤"},
                                {"full_name", "Иванов Иван Иванович"},
                                {"email", "ivanov@example.com"},
                                {"position", "Разработчик ПО"},
                                {"folders_list",
                                 {"Проекты", "Документация", "Отчёты Q1–Q4",
                                  "HR-документы", "Общие ресурсы"}}};

  res.code = 200;
  res.add_header("Content-Type", "application/json");
  res.write(profileData.dump());
  res.end(); // ← ДОБАВЛЕНО

  logger.Info("Profile data sent");
  return nullptr;
}


}  // namespace webCore