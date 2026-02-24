#pragma once

#include <cstdint>
#include <memory>
#include <thread>

#include "crow.h"
#include "errors/errors.hpp"
#include "request_router.hpp"

namespace webCore {

class WebServer {
 public:
  /// @brief Factory method for controlled creation
  static std::unique_ptr<WebServer> Create(uint16_t port);

  /// @brief Constructor — use Create() instead
  explicit WebServer(uint16_t port);

  /// @brief Destructor with graceful shutdown
  ~WebServer();

  /// @brief Copy constructor is deleted
  WebServer(const WebServer&) = delete;
  /// @brief Copy operator is deleted
  WebServer& operator=(const WebServer&) = delete;

  /// @brief Starts the web server (non-blocking)
  error Start();

  /// @brief Stops the web server gracefully
  error Stop();

 private:
  /// @brief Sets up all HTTP routes with CORS headers
  void setupRoutes();

  /// @brief Adds CORS headers to response
  static void addCorsHeaders(crow::response& res);

  /// @brief TCP port for HTTP server
  uint16_t port_;
  /// @brief Crow application instance
  std::unique_ptr<crow::App<>> app_;
  /// @brief Request router (shared ownership)
  RequestRouterPtr router_;
  /// @brief Thread running the HTTP server loop
  std::thread serverThread_;
  /// @brief Flag indicating server running state
  bool isRunning_ = false;
};

}  // namespace webCore