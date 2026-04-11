#pragma once

#include <errors/errors.hpp>
#include <cstdint>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <tuple>
#include <vector>

namespace pqxx {
class connection;
}

namespace webCore {

// Forward declarations
class ProfileService;

// Type aliases
using ProfileServicePtr = std::shared_ptr<ProfileService>;

/// @brief Data required to create a new employee (CS-04: groups >3 params into a struct)
struct NewEmployeeData {
  /// @brief Full name
  std::string fullName;
  /// @brief Corporate email
  std::string email;
  /// @brief Job position
  std::string position;
  /// @brief Initial password (plain text — same storage convention as auth)
  std::string password;
  /// @brief Department id to assign the employee to (0 = no department)
  int32_t departmentId = 0;
};

/// @brief Data required to update an existing employee
struct UpdateEmployeeData {
  /// @brief Employee id to update
  int32_t employeeId = 0;
  /// @brief New full name (empty = unchanged)
  std::string fullName;
  /// @brief New email (empty = unchanged)
  std::string email;
  /// @brief New position (empty = unchanged)
  std::string position;
  /// @brief New status ('работает' or 'уволен'; empty = unchanged)
  std::string status;
  /// @brief New password (empty = unchanged)
  std::string password;
  /// @brief New department id (-1 = unchanged, 0 = remove from department, >0 = assign)
  int32_t departmentId = -1;
};

///
/// @brief
/// Fetches and manages employee profile data via a direct PostgreSQL connection.
///
class ProfileService {
 public:
  /// [Fabric Methods]

  /// @brief Creates ProfileService, loading DB config from the given path
  static std::tuple<ProfileServicePtr, error> Create(
      const std::string & dbConfigPath = "db_config.json");

  /// [Public Methods]

  /// @brief Returns profile JSON for the given employee_id
  /// @return [{full_name, email, position, folders_list, avatar}, error]
  std::tuple<nlohmann::json, error> GetProfile(int32_t userId);

  /// @brief Changes password for the given employee after verifying currentPassword.
  /// @return error on wrong current password or DB failure
  error ChangePassword(int32_t userId, const std::string & currentPassword,
                       const std::string & newPassword);

  /// @brief Creates a new employee record and optionally assigns them to a department.
  /// @return [new employee_id, error]
  std::tuple<int32_t, error> CreateEmployee(const NewEmployeeData & data);

  /// @brief Updates an existing employee's fields (only non-empty fields are changed).
  /// @return error
  error UpdateEmployee(const UpdateEmployeeData & data);

  /// @brief Deletes an employee by id (cascades via FK).
  /// @return error
  error DeleteEmployee(int32_t employeeId);

  /// @brief Returns all departments as a JSON array with member lists.
  std::tuple<nlohmann::json, error> GetDepartments();

  /// @brief Creates a new department and returns its id.
  /// @return [new department_id, error]
  std::tuple<int32_t, error> CreateDepartment(const std::string & name,
                                              const std::string & description);

  /// @brief Assigns a list of employees to a department (replaces existing members).
  /// @return error
  error SetDepartmentMembers(int32_t departmentId,
                             const std::vector<int32_t> & employeeIds);

  /// @brief Updates an employee's avatar path in DB.
  /// @return error
  error UpdateAvatar(int32_t userId, const std::string & avatarPath);

  /// @brief Returns all employees as a JSON array with full fields for admin panel.
  /// Each entry: {employee_id, full_name, email, position, status}
  std::tuple<nlohmann::json, error> GetAllEmployees();

  /// @brief Returns all chats the user participates in as a JSON array [{chat_id, name}].
  std::tuple<nlohmann::json, error> ListUserChats(int32_t userId);

  /// @brief Creates a new chat with the given name and adds creator + memberIds as participants.
  /// @return [new chat_id, error]
  std::tuple<int32_t, error> CreateChat(const std::string & name, int32_t creatorId,
                                         const std::vector<int32_t> & memberIds);

  /// [Construction & Destruction]

#pragma region ProfileService::Construct

  /// @brief Copy constructor is deleted
  ProfileService(const ProfileService &) = delete;
  /// @brief Copy operator is deleted
  ProfileService & operator=(const ProfileService &) = delete;

  /// @brief Config struct
  struct Config {
    std::string connectionString;
  };

  /// @brief Constructor — use Create()
  explicit ProfileService(const Config & config);
  /// @brief Destructor
  ~ProfileService();

#pragma endregion

 private:
  /// [Properties]

  /// @brief Active database connection
  std::unique_ptr<pqxx::connection> dbConnection = nullptr;
};

}  // namespace webCore
