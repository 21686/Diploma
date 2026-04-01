#pragma once

#include <errors/errors.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <pqxx/connection>
#include <string>
#include <tuple>

namespace pqxx {
class connection;
}

namespace webCore {

// Forward declarations
class AuthService;

// Type aliases
using AuthServicePtr = std::shared_ptr<AuthService>;

/// @brief Result of a successful authentication
struct AuthResult {
  /// @brief JWT token stub
  std::string token;
  /// @brief employee_id from Employees table
  int32_t userId = 0;
  /// @brief full_name from Employees table
  std::string fullName;
};

///
/// @brief
/// Authenticates users against the PostgreSQL database.
/// Reads DB connection parameters from configs/db_config.json.
///
class AuthService {
 public:
  /// [Fabric Methods]

  /// @brief Creates AuthService, loading DB config from the given path
  static std::tuple<AuthServicePtr, error> Create(
      const std::string& dbConfigPath = "db_config.json");

  /// [Public Methods]

  /// @brief Authenticates user from JSON { "email": ..., "password": ... }
  /// @return [AuthResult, error]
  std::tuple<AuthResult, error> Authenticate(const nlohmann::json& input);

  /// @brief Validates a session token from the sessions table
  /// @return [employeeId, fullName, error] — error if token invalid/expired
  std::tuple<int32_t, std::string, error> ValidateToken(
      const std::string& token);

  /// @brief Returns all currently active sessions with employee info
  /// @return [sessions JSON array, error]
  std::tuple<nlohmann::json, error> GetActiveSessions();

  /// @brief Revokes (deletes) a session by its session_id
  error RevokeSession(int32_t sessionId);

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

  /// @brief Verifies credentials and returns [employeeId, fullName, error]
  std::tuple<int32_t, std::string, error> verifyCredentials(
      const std::string& email, const std::string& password);

  /// [Token]

  /// @brief Generates a cryptographically random session token
  static std::string generateToken(const std::string& email);

  /// @brief Saves session token to the sessions table in DB
  /// @return error if save failed
  error saveSession(int32_t employeeId, const std::string& token);

#pragma endregion

  /// [Properties]

  /// @brief Active database connection
  std::unique_ptr<pqxx::connection> dbConnection = nullptr;
};

}  // namespace webCore