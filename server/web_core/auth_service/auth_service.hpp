#pragma once

#include <errors/errors.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <tuple>

// Forward declaration to avoid heavy includes
namespace pqxx {
class connection;
}

namespace webCore {

class AuthService {
 public:
  AuthService();
  ~AuthService();

  /**
   * @brief Authenticates user from JSON input.
   * @param input Must contain "email" and "password"
   * @return [token, error]
   */
  std::tuple<std::string, error> Authenticate(const nlohmann::json& input);

 private:
  std::unique_ptr<pqxx::connection> dbConnection_;

  // Helper: validate input
  error validateInput(const nlohmann::json& input, std::string& outEmail,
                      std::string& outPassword);
  // Helper: verify credentials in DB
  std::tuple<bool, std::string, error> verifyCredentials(
      const std::string& email, const std::string& password);
  // Helper: generate JWT token (stub)
  std::string generateToken(const std::string& email);
};

}  // namespace webCore