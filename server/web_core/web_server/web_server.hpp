#pragma once

#include <crow.h>

#include <errors/errors.hpp>
#include <memory>
#include <string>
#include <thread>

#include "request_router.hpp"

namespace webCore {

class WebServer {
 public:
  static std::unique_ptr<WebServer> Create(uint16_t port = 50501);
  ~WebServer();

  error Start();
  error Stop();

 private:
  explicit WebServer(uint16_t port);

  void setupRoutes();

  uint16_t port_;
  std::unique_ptr<crow::App<>> app_;
  std::unique_ptr<webCore::RequestRouter> router_;
  std::atomic<bool> isRunning_{false};
  std::thread serverThread_;
};

}  // namespace webCore