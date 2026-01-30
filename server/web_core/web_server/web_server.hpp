#pragma once

#include <crow.h>
#include <crow/middlewares/cors.h>

#include <cstdint>
#include <memory>
#include <thread>

#include "errors/errors.hpp"  // Проверьте путь к вашему классу error

namespace webCore {

// Опережающее объявление, чтобы избежать циклической зависимости
class RequestRouter;

class WebServer {
 public:
  static std::unique_ptr<WebServer> Create(uint16_t port);
  ~WebServer();

  error Start();
  error Stop();

 private:
  explicit WebServer(uint16_t port);
  void setupRoutes();

  uint16_t port_;
  bool isRunning_{false};
  std::thread serverThread_;

  // Указываем CORSHandler как middleware
  std::unique_ptr<crow::App<crow::CORSHandler>> app_;
  std::unique_ptr<RequestRouter> router_;
};

}  // namespace webCore
