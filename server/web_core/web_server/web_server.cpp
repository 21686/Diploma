#include "web_server.hpp"

#include "kvalog/kvalog.hpp"
#include "request_router.hpp"

namespace webCore {

void WebServer::addCorsHeaders(crow::response& res) {
  res.add_header("Access-Control-Allow-Origin", "*");
  res.add_header("Access-Control-Allow-Methods",
                 "GET, POST, PUT, DELETE, OPTIONS");
  res.add_header("Access-Control-Allow-Headers", "Content-Type, Authorization");
}

WebServer::WebServer(uint16_t port)
    : port_(port),
      app_(std::make_unique<crow::App<>>()),
      router_(RequestRouter::Create()) {}

WebServer::~WebServer() { Stop(); }

std::unique_ptr<WebServer> WebServer::Create(uint16_t port) {
  return std::unique_ptr<WebServer>(new WebServer(port));
}

void WebServer::setupRoutes() {
  // OPTIONS preflight handler for auth endpoint
  CROW_ROUTE((*app_), "/api/v1/auth/login")
      .methods("OPTIONS"_method)(
          [](const crow::request& req, crow::response& res) {
            addCorsHeaders(res);
            res.code = 204;  // No Content
            res.end();
          });

  // POST auth endpoint
  CROW_ROUTE((*app_), "/api/v1/auth/login")
      .methods("POST"_method)(
          [this](const crow::request& req, crow::response& res) {
            addCorsHeaders(res);
            this->router_->HandleAuthRequest(req, res);
          });

  // OPTIONS preflight handler for profile endpoint
  CROW_ROUTE((*app_), "/api/v1/profile")
      .methods("OPTIONS"_method)(
          [](const crow::request& req, crow::response& res) {
            addCorsHeaders(res);
            res.code = 204;  // No Content
            res.end();
          });

  // GET profile endpoint
  CROW_ROUTE((*app_), "/api/v1/profile")
      .methods("GET"_method)(
          [this](const crow::request& req, crow::response& res) {
            addCorsHeaders(res);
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
  if (!isRunning_) {
    return nullptr;
  }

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