#pragma once

#include <crow.h>
#include <crow/middlewares/cors.h>  // ← обязательный include для crow::CORSHandler

#include <cstdint>
#include <memory>
#include <string>
#include <thread>

#include "errors/errors.hpp"
#include "request_router.hpp"

namespace webCore {

// Forward declarations
class WebServer;

///
/// @brief
/// HTTP server built on Crow with CORSHandler middleware.
/// Requires crow/middlewares/cors.h to be included explicitly.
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

  /// @brief Configures CORSHandler and registers all routes
  void setupRoutes();

#pragma endregion

  /// [Properties]

  /// @brief TCP port the server listens on
  uint16_t port_ = 0;
  /// @brief Directory containing db_config.json / grpc_config.json
  std::string configDir_;
  /// @brief Crow app with CORSHandler middleware
  std::unique_ptr<crow::App<crow::CORSHandler>> app_;
  /// @brief Owns AuthService and MessengerService
  RequestRouterPtr router_;
  /// @brief Background thread running the Crow event loop
  std::thread serverThread_;
  /// @brief True while the server is running
  bool isRunning_ = false;
};

}  // namespace webCore