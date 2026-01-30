#pragma once

#include <errors/errors.hpp>
#include <nlohmann/json.hpp>
#include <string>
#include <tuple>

namespace webCore {

class AuthService {
 public:
  /**
   * @brief Authenticates user from JSON input.
   * @param input Must contain "username" and "password"
   * @return [token, error]
   */
  std::tuple<std::string, error> Authenticate(const nlohmann::json& input) {
    // Заглушка: всегда успешная авторизация
    return {"stub_jwt_token_abc123", nullptr};
  }
};

}  // namespace webCore