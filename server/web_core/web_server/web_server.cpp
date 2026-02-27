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

WebServer::WebServer(uint16_t port, const std::string& configDir)
    : port_(port),
      configDir_(configDir),
      app_(std::make_unique<crow::App<>>()),
      router_(RequestRouter::Create(configDir)) {}

WebServer::~WebServer() { this->Stop(); }

std::unique_ptr<WebServer> WebServer::Create(uint16_t port,
                                             const std::string& configDir) {
  return std::unique_ptr<WebServer>(new WebServer(port, configDir));
}

void WebServer::setupRoutes() {
  // Combined handler for /api/v1/auth/login (OPTIONS preflight + POST).
  //
  // IMPORTANT: Do NOT split OPTIONS and POST into separate CROW_ROUTE calls
  // on the same path. Crow matches by path first — a separate OPTIONS route
  // would intercept every request to that path regardless of method, returning
  // 204 for POST requests and preventing auth logic from ever running.
  CROW_ROUTE((*this->app_), "/api/v1/auth/login")
      .methods("OPTIONS"_method, "POST"_method)(
          [this](const crow::request& req, crow::response& res) {
            this->addCorsHeaders(res);

            if (req.method == crow::HTTPMethod::Options) {
              res.code = 204;
              res.end();
              return;
            }

            static auto logger = kvalog::CreateLogger("web", "AuthHandler");
            logger.Info("HandleAuthRequest invoked");
            this->router_->HandleAuthRequest(req, res);
          });

  // Combined handler for /api/v1/profile (OPTIONS preflight + GET).
  // Same reasoning as above — one route per path.
  CROW_ROUTE((*this->app_), "/api/v1/profile")
      .methods("OPTIONS"_method, "GET"_method)(
          [this](const crow::request& req, crow::response& res) {
            this->addCorsHeaders(res);

            if (req.method == crow::HTTPMethod::Options) {
              res.code = 204;
              res.end();
              return;
            }

            this->router_->HandleProfileRequest(req, res);
          });

  // Combined handler for /api/v1/messenger/send (OPTIONS + POST)
  CROW_ROUTE((*this->app_), "/api/v1/messenger/send")
      .methods("OPTIONS"_method, "POST"_method)(
          [this](const crow::request& req, crow::response& res) {
            this->addCorsHeaders(res);

            if (req.method == crow::HTTPMethod::Options) {
              res.code = 204;
              res.end();
              return;
            }

            this->router_->HandleMessengerSend(req, res);
          });

  // Combined handler for /api/v1/messenger/history (OPTIONS + GET)
  CROW_ROUTE((*this->app_), "/api/v1/messenger/history")
      .methods("OPTIONS"_method, "GET"_method)(
          [this](const crow::request& req, crow::response& res) {
            this->addCorsHeaders(res);

            if (req.method == crow::HTTPMethod::Options) {
              res.code = 204;
              res.end();
              return;
            }

            this->router_->HandleMessengerHistory(req, res);
          });
}

error WebServer::Start() {
  if (this->isRunning_) {
    return errors::New("Web server is already running");
  }

  this->setupRoutes();
  this->app_->port(this->port_).multithreaded();
  this->isRunning_ = true;

  this->serverThread_ = std::thread([this]() {
    try {
      this->app_->run();
    } catch (...) {
      this->isRunning_ = false;
    }
  });

  static auto logger = kvalog::CreateLogger("web", "WebServer");
  logger.Info("Web server started on port " + std::to_string(this->port_));
  return nullptr;
}

error WebServer::Stop() {
  if (!this->isRunning_) {
    return nullptr;
  }

  this->isRunning_ = false;
  this->app_->stop();

  if (this->serverThread_.joinable()) {
    this->serverThread_.join();
  }

  static auto logger = kvalog::CreateLogger("web", "WebServer");
  logger.Info("Web server stopped");
  return nullptr;
}

}  // namespace webCore