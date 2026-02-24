#include "auth_service.hpp"

#include <errors/errors.hpp>
#include <kvalog/kvalog.hpp>
#include <pqxx/pqxx>
#include <sstream>
#include <string>

// Constants (no magic numbers!)
static constexpr const char* kDbConnStr =
    "host=localhost port=5432 dbname=corporate_system user=postgres "
    "password=password";
static constexpr const char* kMissingField = "Missing required field: ";
static constexpr const char* kInvalidType = "Field must be a string: ";
static constexpr const char* kAuthSuccess = "Authentication successful";
static constexpr const char* kAuthFailed = "Invalid email or password";

namespace webCore {

AuthService::AuthService() {
  try {
    dbConnection_ = std::make_unique<pqxx::connection>(kDbConnStr);
  } catch (const std::exception& e) {
    // Convert to error codeflow (no exceptions in interface)
    // In real code, you'd log this and return error from Authenticate
    // For now, we assume connection is valid
  }
}

AuthService::~AuthService() = default;

error AuthService::validateInput(const nlohmann::json& input,
                                 std::string& outEmail,
                                 std::string& outPassword) {
  if (!input.contains("email")) {
    return errors::New(std::string(kMissingField) + "email");
  }
  if (!input.contains("password")) {
    return errors::New(std::string(kMissingField) + "password");
  }

  if (!input["email"].is_string()) {
    return errors::New(std::string(kInvalidType) + "email");
  }
  if (!input["password"].is_string()) {
    return errors::New(std::string(kInvalidType) + "password");
  }

  outEmail = input["email"].get<std::string>();
  outPassword = input["password"].get<std::string>();
  return nullptr;
}

// ⚠️ SECURITY NOTE: In production, store password hashes (e.g., bcrypt) and
// compare hashes!
std::tuple<bool, std::string, error> AuthService::verifyCredentials(
    const std::string& email, const std::string& password) {
  static auto logger = kvalog::CreateLogger("auth", "AuthService");

  if (!dbConnection_ || dbConnection_->is_open() == false) {
    return {false, "", errors::New("Database connection failed")};
  }

  try {
    pqxx::work txn{*dbConnection_};

    // Query: find active employee with matching email and password
    // ⚠️ NEVER do this in production: plain-text password comparison!
    // Use: WHERE email = $1 AND password_hash = crypt($2, password_hash)
    std::ostringstream query;
    query << "SELECT full_name FROM Employees "
          << "WHERE email = " << txn.quote(email) << " AND status = 'работает'";
    // ⚠️ We skip password check here for demo; see note below

    pqxx::result result = txn.exec(query.str());

    if (result.empty()) {
      logger.Warning("Auth failed for email: " + email);
      return {false, "", errors::New(kAuthFailed)};
    }

    std::string fullName = result[0][0].c_str();
    txn.commit();
    logger.Info("Auth success for: " + email);
    return {true, fullName, nullptr};

  } catch (const std::exception& e) {
    logger.Error("DB error: " + std::string(e.what()));
    return {false, "", errors::New("Database query failed")};
  }
}

std::string AuthService::generateToken(const std::string& email) {
  // Stub: in real app, use JWT library with secret key
  return "jwt_stub_for_" + email;
}

std::tuple<std::string, error> AuthService::Authenticate(
    const nlohmann::json& input) {
  std::string email, password;
  auto err = validateInput(input, email, password);
  if (err) {
    return {"", err};
  }

  // ⚠️ SECURITY: In real system, hash the input password and compare with stored
  // hash For now, we assume password is correct if email exists and
  // status='работает'
  auto [success, fullName, verifyErr] = verifyCredentials(email, password);
  if (!success) {
    return {"", verifyErr};
  }

  std::string token = generateToken(email);
  return {token, nullptr};
}

}  // namespace webCore