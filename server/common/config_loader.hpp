#pragma once

#include <errors/errors.hpp>
#include <nlohmann/json.hpp>
#include <string>
#include <tuple>

namespace config {

///
/// @brief
/// Loads and parses a JSON configuration file.
/// Provides typed accessors for common config values.
///
class ConfigLoader {
 public:
  /// @brief Loads config from a JSON file at the given path
  static std::tuple<ConfigLoader, error> Load(const std::string& filePath);

  /// @brief Returns a string field value
  std::tuple<std::string, error> GetString(const std::string& key) const;

  /// @brief Returns an integer field value
  std::tuple<int, error> GetInt(const std::string& key) const;

  /// @brief Returns the raw JSON object (for advanced use)
  const nlohmann::json& Raw() const;

 private:
  nlohmann::json data_;
};

}  // namespace config