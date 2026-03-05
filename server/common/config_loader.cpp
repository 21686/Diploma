#include "config_loader.hpp"

#include <fstream>
#include <sstream>

namespace config {

std::tuple<ConfigLoader, error> ConfigLoader::Load(
    const std::string& filePath) {
  std::ifstream file(filePath);
  if (!file.is_open()) {
    return {ConfigLoader{},
            errors::Errorf("Failed to open config file: {}", filePath)};
  }

  std::ostringstream buffer;
  buffer << file.rdbuf();

  ConfigLoader loader;
  try {
    loader.data_ = nlohmann::json::parse(buffer.str());
  } catch (const nlohmann::json::exception& e) {
    return {ConfigLoader{},
            errors::Errorf("Failed to parse config file '{}': {}", filePath,
                           e.what())};
  }

  return {loader, nullptr};
}

std::tuple<std::string, error> ConfigLoader::GetString(
    const std::string& key) const {
  if (!this->data_.contains(key) || !this->data_[key].is_string()) {
    return {"",
            errors::Errorf("Config key '{}' not found or not a string", key)};
  }
  return {this->data_[key].get<std::string>(), nullptr};
}

std::tuple<int, error> ConfigLoader::GetInt(const std::string& key) const {
  if (!this->data_.contains(key) || !this->data_[key].is_number_integer()) {
    return {0,
            errors::Errorf("Config key '{}' not found or not an integer", key)};
  }
  return {this->data_[key].get<int>(), nullptr};
}

const nlohmann::json& ConfigLoader::Raw() const { return this->data_; }

}  // namespace config