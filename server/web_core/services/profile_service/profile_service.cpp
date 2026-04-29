#include "profile_service.hpp"

#include <errors/errors.hpp>
#include <kvalog/kvalog.hpp>
#include <pqxx/pqxx>
#include <string>

#include "config_loader.hpp"
#include "password_hasher.hpp"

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

#include <vector>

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

    // Fetch employee record by id. Use COALESCE to stay compatible with
    // databases from older installs that may miss avatar_path/status columns.
    const auto query =
        "SELECT full_name, email, position, accessible_folders, "
        "COALESCE(avatar_path, '') AS avatar_path, "
        "COALESCE(status, 'работает') AS status "
        "FROM Employees WHERE employee_id = " +
        transaction.quote(userId);

    const auto result = transaction.exec(query);
    transaction.commit();

    if (result.empty()) {
      return {nlohmann::json{},
              errors::New("Employee with id=" + std::to_string(userId) + " not found")};
    }

    const auto & row = result[0];

    nlohmann::json profileData;
    profileData["full_name"] = row["full_name"].c_str();
    profileData["email"]     = row["email"].c_str();
    profileData["position"]  = row["position"].c_str();
    profileData["status"]    = row["status"].c_str();
    profileData["avatar_path"] = row["avatar_path"].c_str();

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

    // Подгружаем сохранённое значение password_hash и сверяем через PBKDF2
    const auto verifyResult = transaction.exec(
        "SELECT password_hash FROM Employees WHERE employee_id = " +
        transaction.quote(userId) + " AND status = 'работает'");

    if (verifyResult.empty()) {
      transaction.abort();
      return errors::New("Сотрудник не найден");
    }

    const auto storedHash =
        std::string(verifyResult[0]["password_hash"].c_str());
    if (!PasswordHasher::Verify(currentPassword, storedHash)) {
      transaction.abort();
      return errors::New("Текущий пароль указан неверно");
    }

    auto [newHash, hashErr] = PasswordHasher::Hash(newPassword);
    if (hashErr) {
      transaction.abort();
      return errors::Wrap(hashErr, "Failed to hash new password");
    }

    transaction.exec(
        "UPDATE Employees SET password_hash = " + transaction.quote(newHash) +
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

    auto [hashedPassword, hashErr] = PasswordHasher::Hash(data.password);
    if (hashErr) {
      transaction.abort();
      return {0, errors::Wrap(hashErr, "Failed to hash password")};
    }

    // Insert new employee record (password stored as PBKDF2 hash)
    const auto insertResult = transaction.exec(
        "INSERT INTO Employees "
        "(full_name, email, position, password_hash, accessible_folders, status) "
        "VALUES (" +
        transaction.quote(data.fullName) + ", " +
        transaction.quote(data.email)    + ", " +
        transaction.quote(data.position) + ", " +
        transaction.quote(hashedPassword) +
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

    // Add to "Общий чат" (chat_id=1) if it exists
    transaction.exec(
        "INSERT INTO ChatParticipants (chat_id, employee_id) "
        "SELECT 1, " + transaction.quote(newEmployeeId) +
        " WHERE EXISTS (SELECT 1 FROM Chats WHERE chat_id = 1) "
        "ON CONFLICT DO NOTHING");

    transaction.commit();

    logger->Info("Created employee id=" + std::to_string(newEmployeeId) +
                " email=" + data.email);
    return {newEmployeeId, nullptr};

  } catch (const std::exception & exception) {
    logger->Error("CreateEmployee DB error: " + std::string(exception.what()));
    return {0, errors::New("Database query failed")};
  }
}

// ── UpdateEmployee
// ────────────────────────────────────────────────────────────

error ProfileService::UpdateEmployee(const UpdateEmployeeData & data) {
  kvalog::Logger::Context context;
  context.appName = "profile";
  context.moduleName = "UpdateEmployee";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return errors::New("Database connection is not available");
  }

  if (data.employeeId <= 0) {
    return errors::New("Invalid employee_id");
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Build SET clauses only for non-empty fields
    std::string setClauses;
    if (!data.fullName.empty()) {
      setClauses += "full_name = " + transaction.quote(data.fullName) + ", ";
    }
    if (!data.email.empty()) {
      setClauses += "email = " + transaction.quote(data.email) + ", ";
    }
    if (!data.position.empty()) {
      setClauses += "position = " + transaction.quote(data.position) + ", ";
    }
    if (!data.status.empty()) {
      setClauses += "status = " + transaction.quote(data.status) + ", ";
    }
    if (!data.password.empty()) {
      auto [hashedPassword, hashErr] = PasswordHasher::Hash(data.password);
      if (hashErr) {
        transaction.abort();
        return errors::Wrap(hashErr, "Failed to hash password");
      }
      setClauses += "password_hash = " + transaction.quote(hashedPassword) + ", ";
    }

    if (!setClauses.empty()) {
      // Remove trailing comma+space
      setClauses += "updated_at = CURRENT_TIMESTAMP";
      transaction.exec(
          "UPDATE Employees SET " + setClauses +
          " WHERE employee_id = " + transaction.quote(data.employeeId));
    }

    // Update department if requested (0 = remove, >0 = assign, -1 = unchanged)
    if (data.departmentId >= 0) {
      transaction.exec(
          "DELETE FROM EmployeeDepartments WHERE employee_id = " +
          transaction.quote(data.employeeId));
      if (data.departmentId > 0) {
        transaction.exec(
            "INSERT INTO EmployeeDepartments (employee_id, department_id) VALUES (" +
            transaction.quote(data.employeeId) + ", " +
            transaction.quote(data.departmentId) +
            ") ON CONFLICT DO NOTHING");
      }
    }

    transaction.commit();

    logger->Info("Updated employee id=" + std::to_string(data.employeeId));
    return nullptr;

  } catch (const std::exception & exception) {
    logger->Error("UpdateEmployee DB error: " + std::string(exception.what()));
    return errors::New("Database query failed");
  }
}

// ── DeleteEmployee
// ────────────────────────────────────────────────────────────

error ProfileService::DeleteEmployee(int32_t employeeId) {
  kvalog::Logger::Context context;
  context.appName = "profile";
  context.moduleName = "DeleteEmployee";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return errors::New("Database connection is not available");
  }

  if (employeeId <= 0) {
    return errors::New("Invalid employee_id");
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Revoke all active sessions first
    transaction.exec(
        "DELETE FROM public.sessions WHERE employee_id = " +
        transaction.quote(employeeId));

    // Delete the employee (FK cascades handle related records)
    transaction.exec(
        "DELETE FROM Employees WHERE employee_id = " +
        transaction.quote(employeeId));

    transaction.commit();

    logger->Info("Deleted employee id=" + std::to_string(employeeId));
    return nullptr;

  } catch (const std::exception & exception) {
    logger->Error("DeleteEmployee DB error: " + std::string(exception.what()));
    return errors::New("Database query failed");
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
        "SELECT department_id, name, description FROM Departments ORDER BY name");

    nlohmann::json departments = nlohmann::json::array();
    for (const auto & row : result) {
      const auto departmentId = row["department_id"].as<int32_t>();

      // Fetch members for this department
      const auto membersResult = transaction.exec(
          "SELECT e.employee_id, e.full_name, e.email, e.position "
          "FROM Employees e "
          "JOIN EmployeeDepartments ed ON ed.employee_id = e.employee_id "
          "WHERE ed.department_id = " + transaction.quote(departmentId) +
          " ORDER BY e.full_name");

      nlohmann::json members = nlohmann::json::array();
      for (const auto & member : membersResult) {
        nlohmann::json memberEntry;
        memberEntry["employee_id"] = member["employee_id"].as<int32_t>();
        memberEntry["full_name"]   = member["full_name"].c_str();
        memberEntry["email"]       = member["email"].c_str();
        memberEntry["position"]    = member["position"].c_str();
        members.push_back(memberEntry);
      }

      nlohmann::json department;
      department["department_id"] = departmentId;
      department["name"]          = row["name"].c_str();
      department["description"]   = row["description"].is_null() ? "" : row["description"].c_str();
      department["members"]       = members;
      departments.push_back(department);
    }

    transaction.commit();
    return {departments, nullptr};

  } catch (const std::exception & exception) {
    logger->Error("GetDepartments DB error: " + std::string(exception.what()));
    return {nlohmann::json::array(), errors::New("Database query failed")};
  }
}

// ── SetDepartmentMembers
// ─────────────────────────────────────────────────────

error ProfileService::SetDepartmentMembers(int32_t departmentId,
                                           const std::vector<int32_t> & employeeIds) {
  kvalog::Logger::Context context;
  context.appName = "profile";
  context.moduleName = "SetDepartmentMembers";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return errors::New("Database connection is not available");
  }

  if (departmentId <= 0) {
    return errors::New("Invalid department_id");
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Remove existing members
    transaction.exec(
        "DELETE FROM EmployeeDepartments WHERE department_id = " +
        transaction.quote(departmentId));

    // Insert new members
    for (const auto employeeId : employeeIds) {
      transaction.exec(
          "INSERT INTO EmployeeDepartments (employee_id, department_id) "
          "VALUES (" +
          transaction.quote(employeeId) + ", " +
          transaction.quote(departmentId) +
          ") ON CONFLICT DO NOTHING");
    }

    transaction.commit();
    logger->Info("Updated members for department id=" + std::to_string(departmentId));
    return nullptr;

  } catch (const std::exception & exception) {
    logger->Error("SetDepartmentMembers DB error: " + std::string(exception.what()));
    return errors::New("Database query failed");
  }
}

// ── UpdateAvatar
// ─────────────────────────────────────────────────────────────

error ProfileService::UpdateAvatar(int32_t userId, const std::string & avatarPath) {
  kvalog::Logger::Context context;
  context.appName = "profile";
  context.moduleName = "UpdateAvatar";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return errors::New("Database connection is not available");
  }

  if (userId <= 0) {
    return errors::New("Invalid user_id");
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    transaction.exec(
        "UPDATE Employees SET avatar_path = " + transaction.quote(avatarPath) +
        ", updated_at = CURRENT_TIMESTAMP WHERE employee_id = " +
        transaction.quote(userId));

    transaction.commit();
    logger->Info("Avatar updated for employee_id=" + std::to_string(userId));
    return nullptr;

  } catch (const std::exception & exception) {
    logger->Error("UpdateAvatar DB error: " + std::string(exception.what()));
    return errors::New("Database query failed");
  }
}

// ── GetAllEmployees
// ──────────────────────────────────────────────────────────────

std::tuple<nlohmann::json, error> ProfileService::GetAllEmployees() {
  kvalog::Logger::Context context;
  context.appName    = "profile";
  context.moduleName = "GetAllEmployees";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return {nlohmann::json::array(), errors::New("Database connection is not available")};
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    const auto result = transaction.exec(
        "SELECT e.employee_id, e.full_name, e.email, e.position, e.status, "
        "       d.department_id, d.name AS department_name "
        "FROM Employees e "
        "LEFT JOIN EmployeeDepartments ed ON ed.employee_id = e.employee_id "
        "LEFT JOIN Departments d ON d.department_id = ed.department_id "
        "ORDER BY e.employee_id");

    transaction.commit();

    nlohmann::json employees = nlohmann::json::array();
    for (const auto & row : result) {
      nlohmann::json employee;
      employee["employee_id"]     = row["employee_id"].as<int32_t>();
      employee["full_name"]       = row["full_name"].c_str();
      employee["email"]           = row["email"].is_null()            ? "" : row["email"].c_str();
      employee["position"]        = row["position"].is_null()         ? "" : row["position"].c_str();
      employee["status"]          = row["status"].is_null()           ? "работает" : row["status"].c_str();
      employee["department_id"]   = row["department_id"].is_null()   ? 0  : row["department_id"].as<int32_t>();
      employee["department_name"] = row["department_name"].is_null() ? "" : row["department_name"].c_str();
      employees.push_back(employee);
    }
    return {employees, nullptr};

  } catch (const std::exception & exception) {
    logger->Error("GetAllEmployees DB error: " + std::string(exception.what()));
    return {nlohmann::json::array(), errors::New("Database query failed")};
  }
}

// ── ListUserChats
// ────────────────────────────────────────────────────────────────

std::tuple<nlohmann::json, error> ProfileService::ListUserChats(int32_t userId) {
  kvalog::Logger::Context context;
  context.appName = "profile";
  context.moduleName = "ListUserChats";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return {nlohmann::json::array(), errors::New("Database connection is not available")};
  }

  if (userId <= 0) {
    return {nlohmann::json::array(), errors::New("Invalid user_id")};
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    const auto result = transaction.exec(
        "SELECT c.chat_id, c.name "
        "FROM Chats c "
        "JOIN ChatParticipants cp ON c.chat_id = cp.chat_id "
        "WHERE cp.employee_id = " + transaction.quote(userId) +
        " ORDER BY c.chat_id");

    transaction.commit();

    nlohmann::json chats = nlohmann::json::array();
    for (const auto & row : result) {
      nlohmann::json chat;
      chat["id"]   = row["chat_id"].as<int32_t>();
      chat["name"] = row["name"].c_str();
      chats.push_back(chat);
    }
    return {chats, nullptr};

  } catch (const std::exception & exception) {
    logger->Error("ListUserChats DB error: " + std::string(exception.what()));
    return {nlohmann::json::array(), errors::New("Database query failed")};
  }
}

// ── CreateChat
// ───────────────────────────────────────────────────────────────

std::tuple<int32_t, error> ProfileService::CreateChat(
    const std::string & name, int32_t creatorId,
    const std::vector<int32_t> & memberIds) {
  kvalog::Logger::Context context;
  context.appName = "profile";
  context.moduleName = "CreateChat";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return {0, errors::New("Database connection is not available")};
  }

  if (name.empty()) {
    return {0, errors::New("Chat name cannot be empty")};
  }

  if (creatorId <= 0) {
    return {0, errors::New("Invalid creator_id")};
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    const auto insertResult = transaction.exec(
        "INSERT INTO Chats (name) VALUES (" +
        transaction.quote(name) +
        ") RETURNING chat_id");

    if (insertResult.empty()) {
      transaction.abort();
      return {0, errors::New("Insert returned no rows")};
    }

    const auto chatId = insertResult[0]["chat_id"].as<int32_t>();

    // Collect unique participant ids (creator always included)
    std::vector<int32_t> allParticipants = memberIds;
    if (std::find(allParticipants.begin(), allParticipants.end(), creatorId)
        == allParticipants.end()) {
      allParticipants.push_back(creatorId);
    }

    for (const auto empId : allParticipants) {
      transaction.exec(
          "INSERT INTO ChatParticipants (chat_id, employee_id) VALUES (" +
          transaction.quote(chatId) + ", " +
          transaction.quote(empId) +
          ") ON CONFLICT DO NOTHING");
    }

    transaction.commit();
    logger->Info("Created chat id=" + std::to_string(chatId) + " name=" + name);
    return {chatId, nullptr};

  } catch (const std::exception & exception) {
    logger->Error("CreateChat DB error: " + std::string(exception.what()));
    return {0, errors::New("Database query failed")};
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
