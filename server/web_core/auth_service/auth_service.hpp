#pragma once

#include <errors/errors.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <pqxx/connection>
#include <string>
#include <tuple>

// Forward declaration to avoid heavy includes
namespace pqxx {
class connection;
}

namespace webCore {

// Forward declarations
class AuthService;

// Type aliases
using AuthServicePtr = std::shared_ptr<AuthService>;

///
/// @brief
/// Authenticates users against the database.
/// Reads DB connection parameters from configs/db_config.json.
///
class AuthService {
 public:
  /// [Fabric Methods]

  /// @brief Creates AuthService, loading DB config from the given path
  static std::tuple<AuthServicePtr, error> Create(
      const std::string& dbConfigPath = "db_config.json");

  /// [Public Methods]

  /// @brief Authenticates user from JSON input { "email": ..., "password": ...
  /// }
  /// @return [jwt_token, error]
  std::tuple<std::string, error> Authenticate(const nlohmann::json& input);

  /// [Construction & Destruction]

#pragma region AuthService::Construct

  /// @brief Copy constructor is deleted
  AuthService(const AuthService&) = delete;
  /// @brief Copy operator is deleted
  AuthService& operator=(const AuthService&) = delete;

  /// @brief Config struct
  struct Config {
    std::string connectionString;
  };

  /// @brief Constructor — use Create()
  explicit AuthService(const Config& config);
  /// @brief Destructor
  ~AuthService();

#pragma endregion

 private:
#pragma region AuthService::PrivateMethods

  /// [Validation]

  /// @brief Validates email and password fields from JSON
  error validateInput(const nlohmann::json& input, std::string& outEmail,
                      std::string& outPassword);

  /// [Database]

  /// @brief Verifies credentials against DB, returns [success, fullName, error]
  std::tuple<bool, std::string, error> verifyCredentials(
      const std::string& email, const std::string& password);

  /// [Token]

  /// @brief Generates a JWT token stub for the given email
  static std::string generateToken(const std::string& email);

#pragma endregion

  /// [Properties]

  /// @brief Active database connection
  std::unique_ptr<pqxx::connection> dbConnection = nullptr;
};

}  // namespace webCore