#pragma once

#include <crow.h>

#include <errors/errors.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>

#include "auth_service.hpp"
#include "kvalog/kvalog.hpp"

namespace webCore {

class RequestRouter {
 public:
  static std::unique_ptr<RequestRouter> Create();

  // Обработка /api/v1/auth/login (POST)
  error HandleAuthRequest(const crow::request& req, crow::response& res);

  // Обработка /api/v1/profile (GET)
  error HandleProfileRequest(const crow::request& req, crow::response& res);

 private:
  RequestRouter();
  std::unique_ptr<AuthService> authService_;

  // Вспомогательные функции без исключений
  error ParseJsonBody(const std::string& body, nlohmann::json& outJson);
  error ValidateRequestType(const nlohmann::json& json,
                            const std::string& expectedType);
};

}  // namespace webCore