#include "web_server.hpp"

#include "kvalog/kvalog.hpp"
#include "request_router.hpp"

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
  auto& cors = app_->get_middleware<crow::CORSHandler>();
  cors.global()
      .origin("*")
      .methods("GET"_method, "POST"_method, "OPTIONS"_method)
      .headers("Content-Type", "Accept", "Authorization");

  // Эндпоинт 1: Авторизация
  CROW_ROUTE((*app_), "/api/v1/auth/login")
      .methods("POST"_method)(
          [this](const crow::request& req, crow::response& res) {
            this->router_->HandleAuthRequest(req, res);
          });

  // Эндпоинт 2: Профиль (GET — идемпотентный, безопасный)
  CROW_ROUTE((*app_), "/api/v1/profile")
      .methods("GET"_method)(
          [this](const crow::request& req, crow::response& res) {
            this->router_->HandleProfileRequest(req, res);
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