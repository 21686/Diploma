#pragma once

#include <atomic>
#include <errors/errors.hpp>
#include <memory>
#include <string>

#include "web_server.hpp"

namespace webCore {

///
/// @brief
/// Lifecycle manager for the HTTP server.
/// Reads port from web_config.json in the provided config directory.
///
class WebInitializer {
 public:
  /// @brief Creates a WebInitializer loading config from configDir
  static std::unique_ptr<WebInitializer> Create(
      const std::string& configDir = ".");

  /// @brief Starts the web server
  virtual error Start() = 0;

  /// @brief Stops the web server gracefully
  virtual error Stop() = 0;

  /// @brief Returns true if the server is currently running
  virtual bool IsRunning() const = 0;

  virtual ~WebInitializer() = default;
};

}  // namespace webCore