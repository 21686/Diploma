#include "auth_service.hpp"

#include <errors/errors.hpp>
#include <kvalog/kvalog.hpp>
#include <pqxx/pqxx>
#include <string>

#include "config_loader.hpp"

namespace webCore {

namespace policy {
inline constexpr auto missingField = "Missing required field: ";
inline constexpr auto invalidType = "Field must be a string: ";
inline constexpr auto authFailed = "Invalid email or password";
}  // namespace policy

// ── Factory
// ─────────────────────────────────────────────────────────────────────

std::tuple<AuthServicePtr, error> AuthService::Create(
    const std::string& dbConfigPath) {
  static auto logger = kvalog::CreateLogger("auth", "AuthService");

  // Load database configuration
  auto [loader, loadErr] = config::ConfigLoader::Load(dbConfigPath);
  if (loadErr) {
    return {nullptr, errors::Wrap(loadErr, "Failed to load DB config")};
  }

  auto [host, hostErr] = loader.GetString("host");
  auto [dbname, dbErr] = loader.GetString("dbname");
  auto [user, userErr] = loader.GetString("user");
  auto [password, passErr] = loader.GetString("password");
  auto [port, portErr] = loader.GetInt("port");

  const auto fieldErr = errors::Join(hostErr, dbErr, userErr, passErr, portErr);
  if (fieldErr) {
    return {nullptr,
            errors::Wrap(fieldErr, "DB config missing required fields")};
  }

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
    logger.Error("Failed to connect to DB: " + std::string(exception.what()));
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

// ⚠️ SECURITY: Сравнение паролей в открытом виде — только для разработки.
// В production использовать bcrypt/argon2 и константное сравнение.
std::tuple<int32_t, std::string, error> AuthService::verifyCredentials(
    const std::string& email, const std::string& password) {
  static auto logger = kvalog::CreateLogger("auth", "AuthService");

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return {0, "", errors::New("Database connection is not available")};
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Запрашиваем employee_id и full_name активного сотрудника по email и
    // паролю
    const auto query =
        "SELECT employee_id, full_name FROM Employees "
        "WHERE email = " +
        transaction.quote(email) +
        " AND password_hash = " + transaction.quote(password) +
        " AND status = 'работает'";

    const auto result = transaction.exec(query);
    transaction.commit();

    if (result.empty()) {
      logger.Warning("Auth failed for email: " + email);
      return {0, "", errors::New(policy::authFailed)};
    }

    const auto employeeId = result[0]["employee_id"].as<int32_t>();
    const auto fullName = result[0]["full_name"].c_str();

    logger.Info("Auth success for: " + email +
                " (id=" + std::to_string(employeeId) + ")");
    return {employeeId, fullName, nullptr};

  } catch (const std::exception& exception) {
    logger.Error("DB error during auth: " + std::string(exception.what()));
    return {0, "", errors::New("Database query failed")};
  }
}

std::string AuthService::generateToken(const std::string& email) {
  // TODO: заменить на реальный JWT (например jwt-cpp через vcpkg)
  return "jwt_stub_for_" + email;
}

// ── Public API
// ───────────────────────────────────────────────────────────────────

std::tuple<AuthResult, error> AuthService::Authenticate(
    const nlohmann::json& input) {
  // Валидация входных полей
  std::string email;
  std::string password;
  const auto validationErr = this->validateInput(input, email, password);
  if (validationErr) {
    return {AuthResult{}, validationErr};
  }

  // Проверяем учётные данные в БД
  auto [employeeId, fullName, verifyErr] =
      this->verifyCredentials(email, password);
  if (verifyErr) {
    return {AuthResult{}, verifyErr};
  }

  const auto result = AuthResult{
      .token = AuthService::generateToken(email),
      .userId = employeeId,
      .fullName = fullName,
  };
  return {result, nullptr};
}

}  // namespace webCore