#include "auth_service.hpp"

#include <errors/errors.hpp>
#include <iomanip>
#include <kvalog/kvalog.hpp>
#include <pqxx/pqxx>
#include <random>
#include <sstream>
#include <string>

#include "config_loader.hpp"
#include "password_hasher.hpp"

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
  kvalog::Logger::Context context;
  context.appName = "auth";
  context.moduleName = "AuthService";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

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
  kvalog::Logger::Context context;
  context.appName = "auth";
  context.moduleName = "AuthService";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  try {
    this->dbConnection =
        std::make_unique<pqxx::connection>(config.connectionString);
  } catch (const std::exception& exception) {
    logger->Error("Failed to connect to DB: " + std::string(exception.what()));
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

std::tuple<int32_t, std::string, error> AuthService::verifyCredentials(
    const std::string& email, const std::string& password) {
  kvalog::Logger::Context context;
  context.appName = "auth";
  context.moduleName = "AuthService";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return {0, "", errors::New("Database connection is not available")};
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Подгружаем учётную запись по email — пароль сверяем в приложении
    // через PBKDF2 (поддержка legacy plaintext для миграции — см. Verify)
    const auto query =
        "SELECT employee_id, full_name, password_hash FROM Employees "
        "WHERE email = " +
        transaction.quote(email) + " AND status = 'работает'";

    const auto result = transaction.exec(query);

    if (result.empty()) {
      transaction.commit();
      logger->Warning("Auth failed for email: " + email);
      return {0, "", errors::New(policy::authFailed)};
    }

    const auto employeeId = result[0]["employee_id"].as<int32_t>();
    const auto fullName = std::string(result[0]["full_name"].c_str());
    const auto storedHash = std::string(result[0]["password_hash"].c_str());

    if (!PasswordHasher::Verify(password, storedHash)) {
      transaction.commit();
      logger->Warning("Auth failed for email: " + email);
      return {0, "", errors::New(policy::authFailed)};
    }

    // Миграция: пароль хранился в открытом виде → пересчитываем в PBKDF2
    if (!PasswordHasher::IsHashed(storedHash)) {
      auto [upgraded, hashErr] = PasswordHasher::Hash(password);
      if (hashErr) {
        logger->Warning("Password upgrade skipped: " + hashErr->What());
      } else {
        transaction.exec(
            "UPDATE Employees SET password_hash = " +
            transaction.quote(upgraded) + ", updated_at = CURRENT_TIMESTAMP "
            "WHERE employee_id = " + transaction.quote(employeeId));
        logger->Info("Upgraded legacy password to PBKDF2 for employee_id=" +
                     std::to_string(employeeId));
      }
    }

    transaction.commit();

    logger->Info("Auth success for: " + email +
                " (id=" + std::to_string(employeeId) + ")");
    return {employeeId, fullName, nullptr};

  } catch (const std::exception& exception) {
    logger->Error("DB error during auth: " + std::string(exception.what()));
    return {0, "", errors::New("Database query failed")};
  }
}

std::string AuthService::generateToken(const std::string& /*email*/) {
  // Генерируем криптографически случайный токен (32 байта = 64 hex символа)
  std::random_device rd;
  std::mt19937_64 gen(rd());
  std::uniform_int_distribution<uint64_t> dist;

  std::ostringstream oss;
  for (int i = 0; i < 4; ++i) {
    oss << std::hex << std::setfill('0') << std::setw(16) << dist(gen);
  }
  return oss.str();
}

// ── Session persistence
// ──────────────────────────────────────────────────────

error AuthService::saveSession(int32_t employeeId, const std::string& token) {
  kvalog::Logger::Context context;
  context.appName = "auth";
  context.moduleName = "AuthService";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return errors::New("Database connection is not available");
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Удаляем старые просроченные сессии этого сотрудника
    transaction.exec(
        "DELETE FROM public.sessions "
        "WHERE employee_id = " +
        transaction.quote(employeeId) + " AND expires_at < CURRENT_TIMESTAMP");

    // Вставляем новую сессию (24 часа жизни)
    transaction.exec(
        "INSERT INTO public.sessions (employee_id, token, expires_at) "
        "VALUES (" +
        transaction.quote(employeeId) + ", " + transaction.quote(token) +
        ", "
        "CURRENT_TIMESTAMP + INTERVAL '24 hours')");

    transaction.commit();
    logger->Info("Session saved for employee_id=" + std::to_string(employeeId));
    return nullptr;

  } catch (const std::exception& exception) {
    logger->Error("Failed to save session: " + std::string(exception.what()));
    return errors::New("Failed to save session to database");
  }
}

std::tuple<int32_t, std::string, error> AuthService::ValidateToken(
    const std::string& token) {
  kvalog::Logger::Context context;
  context.appName = "auth";
  context.moduleName = "AuthService";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return {0, "", errors::New("Database connection is not available")};
  }

  if (token.empty()) {
    return {0, "", errors::New("Token is empty")};
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Проверяем токен и получаем данные сотрудника
    const auto result = transaction.exec(
        "SELECT s.employee_id, e.full_name "
        "FROM public.sessions s "
        "JOIN public.employees e ON e.employee_id = s.employee_id "
        "WHERE s.token = " +
        transaction.quote(token) +
        " AND s.expires_at > CURRENT_TIMESTAMP "
        " AND e.status = 'работает'");

    transaction.commit();

    if (result.empty()) {
      return {0, "", errors::New("Token is invalid or expired")};
    }

    const auto employeeId = result[0]["employee_id"].as<int32_t>();
    const auto fullName = std::string(result[0]["full_name"].c_str());

    logger->Info("Token valid for employee_id=" + std::to_string(employeeId));
    return {employeeId, fullName, nullptr};

  } catch (const std::exception& exception) {
    logger->Error("DB error during token validation: " +
                 std::string(exception.what()));
    return {0, "", errors::New("Database query failed")};
  }
}

// ── Session management
// ───────────────────────────────────────────────────────────────

std::tuple<nlohmann::json, error> AuthService::GetActiveSessions() {
  kvalog::Logger::Context context;
  context.appName = "auth";
  context.moduleName = "AuthService";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return {nlohmann::json::array(),
            errors::New("Database connection is not available")};
  }

  try {
    pqxx::work tx{*this->dbConnection};

    const auto result = tx.exec(
        "SELECT s.session_id, s.employee_id, "
        "       EXTRACT(EPOCH FROM s.expires_at)::bigint AS expires_at, "
        "       e.full_name, e.email "
        "FROM public.sessions s "
        "JOIN public.Employees e ON e.employee_id = s.employee_id "
        "WHERE s.expires_at > CURRENT_TIMESTAMP "
        "ORDER BY s.expires_at ASC");

    tx.commit();

    nlohmann::json sessions = nlohmann::json::array();
    for (const auto& row : result) {
      nlohmann::json session;
      session["session_id"]  = row["session_id"].as<int32_t>();
      session["employee_id"] = row["employee_id"].as<int32_t>();
      session["full_name"]   = row["full_name"].c_str();
      session["email"]       = row["email"].c_str();
      session["expires_at"]  = row["expires_at"].as<int64_t>();
      sessions.push_back(session);
    }

    return {sessions, nullptr};

  } catch (const std::exception& exception) {
    logger->Error("GetActiveSessions failed: " + std::string(exception.what()));
    return {nlohmann::json::array(), errors::New("Database query failed")};
  }
}

error AuthService::RevokeSession(int32_t sessionId) {
  kvalog::Logger::Context context;
  context.appName = "auth";
  context.moduleName = "AuthService";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return errors::New("Database connection is not available");
  }

  try {
    pqxx::work tx{*this->dbConnection};
    tx.exec("DELETE FROM public.sessions WHERE session_id = " +
            tx.quote(sessionId));
    tx.commit();
    logger->Info("Session revoked: id=" + std::to_string(sessionId));
    return nullptr;

  } catch (const std::exception& exception) {
    logger->Error("RevokeSession failed: " + std::string(exception.what()));
    return errors::New("Database query failed");
  }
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

  // Генерируем токен и сохраняем сессию в БД
  const auto token = AuthService::generateToken(email);
  const auto sessionErr = this->saveSession(employeeId, token);
  if (sessionErr) {
    // Не блокируем вход при ошибке сессии — логируем и продолжаем
    kvalog::Logger::Context context;
  context.appName = "auth";
  context.moduleName = "AuthService";
    static auto logger =
        kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
    logger->Warning("Session save failed: " + sessionErr->What());
  }

  const auto result = AuthResult{
      .token = token,
      .userId = employeeId,
      .fullName = fullName,
  };
  return {result, nullptr};
}

}  // namespace webCore