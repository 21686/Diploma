#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <thread>

#include "crow.h"
#include "errors/errors.hpp"
#include "request_router.hpp"

namespace webCore {

// Forward declarations
class WebServer;

///
/// @brief
/// HTTP server built on Crow.
/// Registers all API routes and dispatches them to RequestRouter.
///
class WebServer {
 public:
  /// [Fabric Methods]

  /// @brief Creates WebServer on the given port, loading configs from configDir
  static std::unique_ptr<WebServer> Create(uint16_t port,
                                           const std::string& configDir = ".");

  /// [Server Control]

  /// @brief Starts the web server in a background thread (non-blocking)
  error Start();

  /// @brief Stops the web server gracefully
  error Stop();

  /// [Construction & Destruction]

#pragma region WebServer::Construct

  /// @brief Copy constructor is deleted
  WebServer(const WebServer&) = delete;
  /// @brief Copy operator is deleted
  WebServer& operator=(const WebServer&) = delete;

  /// @brief Constructor — use Create()
  explicit WebServer(uint16_t port, const std::string& configDir);

  /// @brief Destructor
  ~WebServer();

#pragma endregion

 private:
#pragma region WebServer::PrivateMethods

  /// [Route Setup]

  /// @brief Registers all HTTP routes with combined OPTIONS+method handlers
  void setupRoutes();

  /// [CORS]

  /// @brief Adds CORS headers to a response
  static void addCorsHeaders(crow::response& res);

#pragma endregion

  /// [Properties]

  /// @brief TCP port the server listens on
  uint16_t port_ = 0;
  /// @brief Path to the directory containing JSON config files
  std::string configDir_;
  /// @brief Crow application instance
  std::unique_ptr<crow::App<>> app_;
  /// @brief Router that owns all service instances
  RequestRouterPtr router_;
  /// @brief Background thread running the Crow event loop
  std::thread serverThread_;
  /// @brief True while the server is running
  bool isRunning_ = false;
};

}  // namespace webCore