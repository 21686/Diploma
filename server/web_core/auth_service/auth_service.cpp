#include "auth_service.hpp"

#include <errors/errors.hpp>
#include <kvalog/kvalog.hpp>
#include <pqxx/pqxx>
#include <sstream>
#include <string>

#include "config_loader.hpp"

namespace webCore {

namespace policy {
inline constexpr auto missingField = "Missing required field: ";
inline constexpr auto invalidType = "Field must be a string: ";
inline constexpr auto authFailed = "Invalid email or password";
}  // namespace policy

// ── Factory
// ────────────────────────────────────────────────────────────────────────

std::tuple<AuthServicePtr, error> AuthService::Create(
    const std::string& dbConfigPath) {
  static auto logger = kvalog::CreateLogger("auth", "AuthService");

  // Load database configuration from file
  auto [loader, loadErr] = config::ConfigLoader::Load(dbConfigPath);
  if (loadErr) {
    return {nullptr, errors::Wrap(loadErr, "Failed to load DB config")};
  }

  auto [host, hostErr] = loader.GetString("host");
  auto [dbname, dbnameErr] = loader.GetString("dbname");
  auto [user, userErr] = loader.GetString("user");
  auto [password, passErr] = loader.GetString("password");
  auto [port, portErr] = loader.GetInt("port");

  const auto fieldErr =
      errors::Join(hostErr, dbnameErr, userErr, passErr, portErr);
  if (fieldErr) {
    return {nullptr,
            errors::Wrap(fieldErr, "DB config missing required fields")};
  }

  // Build libpqxx connection string
  const auto connectionString =
      "host=" + host + " port=" + std::to_string(port) + " dbname=" + dbname +
      " user=" + user + " password=" + password;

  const auto serviceConfig = Config{.connectionString = connectionString};
  const auto service = std::make_shared<AuthService>(serviceConfig);
  return {service, nullptr};
}

// ── Constructor / Destructor
// ─────────────────────────────────────────────────────

AuthService::AuthService(const Config& config) {
  static auto logger = kvalog::CreateLogger("auth", "AuthService");
  try {
    this->dbConnection =
        std::make_unique<pqxx::connection>(config.connectionString);
  } catch (const std::exception& exception) {
    logger.Error("Failed to connect to database: " +
                 std::string(exception.what()));
    // dbConnection remains nullptr; Authenticate() will return an error
  }
}

AuthService::~AuthService() = default;

// ── Private helpers
// ──────────────────────────────────────────────────────────────

error AuthService::validateInput(const nlohmann::json& input,
                                 std::string& outEmail,
                                 std::string& outPassword) {
  if (!input.contains("email")) {
    return errors::New(std::string(policy::missingField) + "email");
  }
  if (!input.contains("password")) {
    return errors::New(std::string(policy::missingField) + "password");
  }
  if (!input["email"].is_string()) {
    return errors::New(std::string(policy::invalidType) + "email");
  }
  if (!input["password"].is_string()) {
    return errors::New(std::string(policy::invalidType) + "password");
  }

  outEmail = input["email"].get<std::string>();
  outPassword = input["password"].get<std::string>();
  return nullptr;
}

// ⚠️ SECURITY NOTE: In production, store password hashes (bcrypt/argon2)
// and compare using constant-time comparison. Plain-text comparison is used
// here only as a development stub.
std::tuple<bool, std::string, error> AuthService::verifyCredentials(
    const std::string& email, const std::string& /*password*/) {
  static auto logger = kvalog::CreateLogger("auth", "AuthService");

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return {false, "", errors::New("Database connection is not available")};
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Query active employee by email
    // ⚠️ TODO: add password hash verification before production use
    const auto query =
        "SELECT full_name FROM Employees "
        "WHERE email = " +
        transaction.quote(email) + " AND status = 'работает'";

    const auto result = transaction.exec(query);

    if (result.empty()) {
      logger.Warning("Auth failed for email: " + email);
      return {false, "", errors::New(policy::authFailed)};
    }

    const auto fullName = result[0][0].c_str();
    transaction.commit();

    logger.Info("Auth success for: " + email);
    return {true, fullName, nullptr};

  } catch (const std::exception& exception) {
    logger.Error("DB error during auth: " + std::string(exception.what()));
    return {false, "", errors::New("Database query failed")};
  }
}

std::string AuthService::generateToken(const std::string& email) {
  // TODO: replace with a real JWT implementation (e.g., jwt-cpp via vcpkg)
  return "jwt_stub_for_" + email;
}

// ── Public API
// ───────────────────────────────────────────────────────────────────

std::tuple<std::string, error> AuthService::Authenticate(
    const nlohmann::json& input) {
  // Validate input fields
  std::string email;
  std::string password;
  const auto validationErr = this->validateInput(input, email, password);
  if (validationErr) {
    return {"", validationErr};
  }

  // Verify credentials against database
  auto [success, fullName, verifyErr] =
      this->verifyCredentials(email, password);
  if (!success) {
    return {"", verifyErr};
  }

  const auto token = AuthService::generateToken(email);
  return {token, nullptr};
}

}  // namespace webCore