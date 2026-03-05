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
    const std::string& dbConfigPath) {
  static auto logger = kvalog::CreateLogger("profile", "ProfileService");

  // Загружаем конфигурацию базы данных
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
  const auto service = std::make_shared<ProfileService>(serviceConfig);
  return {service, nullptr};
}

// ── Constructor / Destructor
// ─────────────────────────────────────────────────────

ProfileService::ProfileService(const Config& config) {
  static auto logger = kvalog::CreateLogger("profile", "ProfileService");
  try {
    this->dbConnection =
        std::make_unique<pqxx::connection>(config.connectionString);
  } catch (const std::exception& exception) {
    logger.Error("Failed to connect to DB: " + std::string(exception.what()));
  }
}

ProfileService::~ProfileService() = default;

// ── GetProfile
// ────────────────────────────────────────────────────────────────────

std::tuple<nlohmann::json, error> ProfileService::GetProfile(int32_t userId) {
  static auto logger = kvalog::CreateLogger("profile", "ProfileService");

  if (!this->dbConnection || !this->dbConnection->is_open()) {
    return {nlohmann::json{},
            errors::New("Database connection is not available")};
  }

  if (userId <= 0) {
    return {nlohmann::json{}, errors::New("Invalid user_id")};
  }

  try {
    pqxx::work transaction{*this->dbConnection};

    // Запрашиваем данные сотрудника
    const auto query =
        "SELECT full_name, email, position, accessible_folders "
        "FROM Employees WHERE employee_id = " +
        transaction.quote(userId) + " AND status = 'работает'";

    const auto result = transaction.exec(query);
    transaction.commit();

    if (result.empty()) {
      return {nlohmann::json{},
              errors::Errorf("Employee with id={} not found", userId)};
    }

    const auto& row = result[0];

    nlohmann::json profileData;
    profileData["avatar"] = "👤";
    profileData["full_name"] = row["full_name"].c_str();
    profileData["email"] = row["email"].c_str();
    profileData["position"] = row["position"].c_str();

    // Разбираем JSONB-массив папок: ["/shared/dev", "/shared/docs", ...]
    nlohmann::json folders = nlohmann::json::array();
    if (!row["accessible_folders"].is_null()) {
      try {
        folders = nlohmann::json::parse(row["accessible_folders"].c_str());
      } catch (...) {
        logger.Warning("Failed to parse accessible_folders JSON for user_id=" +
                       std::to_string(userId));
      }
    }
    profileData["folders_list"] = folders;

    logger.Info("Profile loaded for employee_id=" + std::to_string(userId));
    return {profileData, nullptr};

  } catch (const std::exception& exception) {
    logger.Error("DB error loading profile: " + std::string(exception.what()));
    return {nlohmann::json{}, errors::New("Database query failed")};
  }
}

}  // namespace webCore