#include "web_server.hpp"

#include "kvalog/kvalog.hpp"
#include "request_router.hpp"  // ОБЯЗАТЕЛЬНО: здесь должен быть RequestRouter

namespace webCore {

WebServer::WebServer(uint16_t port)
    : port_(port),
      app_(std::make_unique<crow::App<crow::CORSHandler>>()),
      router_(RequestRouter::Create()) {}

WebServer::~WebServer() { Stop(); }

std::unique_ptr<WebServer> WebServer::Create(uint16_t port) {
  return std::unique_ptr<WebServer>(new WebServer(port));
}

void WebServer::setupRoutes() {
  // 1. Настройка CORS через Middleware (автоматически отвечает на OPTIONS)
  auto& cors = app_->get_middleware<crow::CORSHandler>();
  cors.global()
      .origin("*")
      .methods("POST"_method, "OPTIONS"_method)
      .headers("Content-Type", "Accept", "Authorization");

  // 2. Определение POST маршрута
  CROW_ROUTE((*app_), "/api/v1/auth/login")
      .methods("POST"_method)(
          [this](const crow::request& req, crow::response& res) {
            // Передаем запрос в роутер
            this->router_->HandleRequest(req, res, "auth/login");

            // ГАРАНТИЯ: если роутер не вызвал res.end(), делаем это здесь
            if (!res.is_completed()) {
              res.end();
            }
          });
}

error WebServer::Start() {
  if (isRunning_) {
    return errors::New("Web server is already running");
  }

  setupRoutes();

  app_->port(port_).multithreaded();
  isRunning_ = true;

  serverThread_ = std::thread([this]() {
    try {
      app_->run();
    } catch (...) {
      isRunning_ = false;
    }
  });

  auto logger = kvalog::CreateLogger("web", "WebServer");
  logger.Info("Web server started on port " + std::to_string(port_));
  return nullptr;
}

error WebServer::Stop() {
  if (!isRunning_) return nullptr;

  isRunning_ = false;
  app_->stop();

  if (serverThread_.joinable()) {
    serverThread_.join();
  }

  auto logger = kvalog::CreateLogger("web", "WebServer");
  logger.Info("Web server stopped");
  return nullptr;
}

}  // namespace webCore
