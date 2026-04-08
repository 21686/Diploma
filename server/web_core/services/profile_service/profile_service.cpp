#include "profile_service.hpp"

#include <errors/errors.hpp>
#include <kvalog/kvalog.hpp>
#include <pqxx/pqxx>
#include <string>

#include "config_loader.hpp"

namespace webCore {

// ── Factory
// ─────────────────────────────────────────────────────────────────────

std::tuple<ProfileServicePtr, error> ProfileService::Create(
    const std::string & dbConfigPath) {
  kvalog::Logger::Context context;
  context.appName = "profile";
  context.moduleName = "ProfileService";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  // Load database configuration
  auto [loader, loadErr] = config::ConfigLoader::Load(dbConfigPath);
  if (loadErr) {
    return {nullptr, errors::Wrap(loadErr, "Failed to load DB config")};
  }

  auto [host, hostErr]     = loader.GetString("host");
  auto [dbname, dbErr]     = loader.GetString("dbname");
  auto [user, userErr]     = loader.GetString("user");
  auto [password, passErr] = loader.GetString("password");
  auto [port, portErr]     = loader.GetInt("port");

  const auto fieldErr = errors::Join(hostErr, dbErr, userErr, passErr, portErr);
  if (fieldErr) {
    return {nullptr, errors::Wrap(fieldErr, "DB config missing required fields")};
  }

  const auto connectionString =
      "host=" + host + " port=" + std::to_string(port) + " dbname=" + dbname +
      " user=" + user + " password=" + password;

  const auto serviceConfig = Config{.connectionString = connectionString};
  const auto service = std::make_shared<ProfileService>(serviceConfig);
  return {service, nullptr};
}

// ── Constructor / Destructor
// ─────────────────────────────────────────────────────

ProfileService::ProfileService(const Config & config) {
  kvalog::Logger::Context context;
  context.appName = "profile";
  context.moduleName = "ProfileService";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);
  try {
    this->dbConnection =
        std::make_unique<pqxx::connection>(config.connectionString);
  } catch (const std::exception & exception) {
    logger->Error("Failed to connect to DB: " + std::string(exception.what()));
  }
}

ProfileService::~ProfileService() = default;

// ── GetProfile
// ────────────────────────────────────────────────────────────────────

std::tuple<nlohmann::json, error> ProfileService::GetProfile(int32_t userId) {
  kvalog::Logger::Context context;
  context.appName = "profile";
  context.moduleName = "ProfileService";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return {nlohmann::json{}, errors::New("Database connection is not available")};
  }

  if (userId <= 0) {
    return {nlohmann::json{}, errors::New("Invalid user_id")};
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Fetch employee record by id
    const auto query =
        "SELECT full_name, email, position, accessible_folders "
        "FROM Employees WHERE employee_id = " +
        transaction.quote(userId) + " AND status = 'работает'";

    const auto result = transaction.exec(query);
    transaction.commit();

    if (result.empty()) {
      return {nlohmann::json{},
              errors::New("Employee with id=" + std::to_string(userId) + " not found")};
    }

    const auto & row = result[0];

    nlohmann::json profileData;
    profileData["avatar"]   = "👤";
    profileData["full_name"] = row["full_name"].c_str();
    profileData["email"]    = row["email"].c_str();
    profileData["position"] = row["position"].c_str();

    // Parse accessible_folders JSONB array
    nlohmann::json folders = nlohmann::json::array();
    if (!row["accessible_folders"].is_null()) {
      try {
        folders = nlohmann::json::parse(row["accessible_folders"].c_str());
      } catch (...) {
        logger->Warning("Failed to parse accessible_folders JSON for user_id=" +
                       std::to_string(userId));
      }
    }
    profileData["folders_list"] = folders;

    logger->Info("Profile loaded for employee_id=" + std::to_string(userId));
    return {profileData, nullptr};

  } catch (const std::exception & exception) {
    logger->Error("DB error loading profile: " + std::string(exception.what()));
    return {nlohmann::json{}, errors::New("Database query failed")};
  }
}

// ── ChangePassword
// ────────────────────────────────────────────────────────────

error ProfileService::ChangePassword(int32_t userId,
                                     const std::string & currentPassword,
                                     const std::string & newPassword) {
  kvalog::Logger::Context context;
  context.appName = "profile";
  context.moduleName = "ChangePassword";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return errors::New("Database connection is not available");
  }

  if (userId <= 0) {
    return errors::New("Invalid user_id");
  }

  if (newPassword.empty()) {
    return errors::New("New password must not be empty");
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Verify that the provided current password matches the stored hash
    const auto verifyResult = transaction.exec(
        "SELECT employee_id FROM Employees WHERE employee_id = " +
        transaction.quote(userId) +
        " AND password_hash = " + transaction.quote(currentPassword) +
        " AND status = 'работает'");

    if (verifyResult.empty()) {
      transaction.abort();
      return errors::New("Текущий пароль указан неверно");
    }

    // Update to the new password
    transaction.exec(
        "UPDATE Employees SET password_hash = " + transaction.quote(newPassword) +
        ", updated_at = CURRENT_TIMESTAMP WHERE employee_id = " +
        transaction.quote(userId));
    transaction.commit();

    logger->Info("Password changed for employee_id=" + std::to_string(userId));
    return nullptr;

  } catch (const std::exception & exception) {
    logger->Error("ChangePassword DB error: " + std::string(exception.what()));
    return errors::New("Database query failed");
  }
}

// ── CreateEmployee
// ────────────────────────────────────────────────────────────

std::tuple<int32_t, error> ProfileService::CreateEmployee(
    const NewEmployeeData & data) {
  kvalog::Logger::Context context;
  context.appName = "profile";
  context.moduleName = "CreateEmployee";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return {0, errors::New("Database connection is not available")};
  }

  if (data.fullName.empty() || data.email.empty() ||
      data.position.empty() || data.password.empty()) {
    return {0, errors::New("All fields are required")};
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Ensure email is unique across all employees
    const auto existingEmployee = transaction.exec(
        "SELECT employee_id FROM Employees WHERE email = " +
        transaction.quote(data.email));

    if (!existingEmployee.empty()) {
      transaction.abort();
      return {0, errors::New("Сотрудник с таким email уже существует")};
    }

    // Insert new employee record
    const auto insertResult = transaction.exec(
        "INSERT INTO Employees "
        "(full_name, email, position, password_hash, accessible_folders, status) "
        "VALUES (" +
        transaction.quote(data.fullName) + ", " +
        transaction.quote(data.email)    + ", " +
        transaction.quote(data.position) + ", " +
        transaction.quote(data.password) +
        ", '[]'::jsonb, 'работает') RETURNING employee_id");

    if (insertResult.empty()) {
      transaction.abort();
      return {0, errors::New("Insert returned no rows")};
    }

    const auto newEmployeeId = insertResult[0]["employee_id"].as<int32_t>();

    // Assign to department if a valid department_id was provided
    if (data.departmentId > 0) {
      transaction.exec(
          "INSERT INTO EmployeeDepartments (employee_id, department_id) VALUES (" +
          transaction.quote(newEmployeeId) + ", " +
          transaction.quote(data.departmentId) + ")");
    }

    transaction.commit();

    logger->Info("Created employee id=" + std::to_string(newEmployeeId) +
                " email=" + data.email);
    return {newEmployeeId, nullptr};

  } catch (const std::exception & exception) {
    logger->Error("CreateEmployee DB error: " + std::string(exception.what()));
    return {0, errors::New("Database query failed")};
  }
}

// ── GetDepartments
// ────────────────────────────────────────────────────────────

std::tuple<nlohmann::json, error> ProfileService::GetDepartments() {
  kvalog::Logger::Context context;
  context.appName = "profile";
  context.moduleName = "GetDepartments";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return {nlohmann::json::array(), errors::New("Database connection is not available")};
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Fetch all departments ordered by name
    const auto result = transaction.exec(
        "SELECT department_id, name FROM Departments ORDER BY name");
    transaction.commit();

    nlohmann::json departments = nlohmann::json::array();
    for (const auto & row : result) {
      nlohmann::json department;
      department["department_id"] = row["department_id"].as<int32_t>();
      department["name"]          = row["name"].c_str();
      departments.push_back(department);
    }

    return {departments, nullptr};

  } catch (const std::exception & exception) {
    logger->Error("GetDepartments DB error: " + std::string(exception.what()));
    return {nlohmann::json::array(), errors::New("Database query failed")};
  }
}

// ── CreateDepartment
// ────────────────────────────────────────────────────────────

std::tuple<int32_t, error> ProfileService::CreateDepartment(
    const std::string & name, const std::string & description) {
  kvalog::Logger::Context context;
  context.appName = "profile";
  context.moduleName = "CreateDepartment";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return {0, errors::New("Database connection is not available")};
  }

  if (name.empty()) {
    return {0, errors::New("Department name is required")};
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Ensure department name is unique
    const auto existing = transaction.exec(
        "SELECT department_id FROM Departments WHERE name = " +
        transaction.quote(name));

    if (!existing.empty()) {
      transaction.abort();
      return {0, errors::New("Отдел с таким названием уже существует")};
    }

    // Insert new department record
    const auto insertResult = transaction.exec(
        "INSERT INTO Departments (name, description) VALUES (" +
        transaction.quote(name) + ", " + transaction.quote(description) +
        ") RETURNING department_id");

    if (insertResult.empty()) {
      transaction.abort();
      return {0, errors::New("Insert returned no rows")};
    }

    const auto newDepartmentId = insertResult[0]["department_id"].as<int32_t>();
    transaction.commit();

    logger->Info("Created department id=" + std::to_string(newDepartmentId) +
                 " name=" + name);
    return {newDepartmentId, nullptr};

  } catch (const std::exception & exception) {
    logger->Error("CreateDepartment DB error: " + std::string(exception.what()));
    return {0, errors::New("Database query failed")};
  }
}

}  // namespace webCore
