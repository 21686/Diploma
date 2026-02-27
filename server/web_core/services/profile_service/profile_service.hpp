#pragma once

#include <errors/errors.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <tuple>

namespace pqxx {
class connection;
}

namespace webCore {

// Forward declarations
class ProfileService;

// Type aliases
using ProfileServicePtr = std::shared_ptr<ProfileService>;

///
/// @brief
/// Fetches employee profile data from the PostgreSQL database.
///
class ProfileService {
 public:
  /// [Fabric Methods]

  /// @brief Creates ProfileService, loading DB config from the given path
  static std::tuple<ProfileServicePtr, error> Create(
      const std::string& dbConfigPath = "db_config.json");

  /// [Public Methods]

  /// @brief Returns profile JSON for the given employee_id
  /// @return [{full_name, email, position, folders_list, avatar}, error]
  std::tuple<nlohmann::json, error> GetProfile(int32_t userId);

  /// [Construction & Destruction]

#pragma region ProfileService::Construct

  /// @brief Copy constructor is deleted
  ProfileService(const ProfileService&) = delete;
  /// @brief Copy operator is deleted
  ProfileService& operator=(const ProfileService&) = delete;

  /// @brief Config struct
  struct Config {
    std::string connectionString;
  };

  /// @brief Constructor — use Create()
  explicit ProfileService(const Config& config);
  /// @brief Destructor
  ~ProfileService();

#pragma endregion

 private:
  /// [Properties]

  /// @brief Active database connection
  std::unique_ptr<pqxx::connection> dbConnection = nullptr;
};

}  // namespace webCore