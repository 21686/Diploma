#include "web_server.hpp"

#include "kvalog/kvalog.hpp"
#include "request_router.hpp"

namespace webCore {

// ── Constructor / Destructor
// ─────────────────────────────────────────────────────

WebServer::WebServer(uint16_t port, const std::string& configDir)
    : port_(port),
      configDir_(configDir),
      app_(std::make_unique<crow::App<crow::CORSHandler>>()),
      router_(RequestRouter::Create(configDir)) {}

WebServer::~WebServer() { this->Stop(); }

std::unique_ptr<WebServer> WebServer::Create(uint16_t port,
                                             const std::string& configDir) {
  return std::unique_ptr<WebServer>(new WebServer(port, configDir));
}

// ── Routes
// ───────────────────────────────────────────────────────────────────────

void WebServer::setupRoutes() {
  // Configure CORS middleware — must be done before routes are added
  auto& cors = this->app_->get_middleware<crow::CORSHandler>();
  cors.global()
      .origin("*")
      .methods("GET"_method, "POST"_method, "OPTIONS"_method)
      .headers("Content-Type", "Accept", "Authorization");

  // POST /api/v1/auth/login
  CROW_ROUTE((*this->app_), "/api/v1/auth/login")
      .methods("POST"_method)([this](const crow::request& req) {
        static auto logger = kvalog::CreateLogger("web", "AuthHandler");
        logger.Info("HandleAuthRequest invoked");
        crow::response res;
        this->router_->HandleAuthRequest(req, res);
        return res;
      });

  // GET /api/v1/profile
  CROW_ROUTE((*this->app_), "/api/v1/profile")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleProfileRequest(req, res);
        return res;
      });

  // POST /api/v1/messenger/send
  CROW_ROUTE((*this->app_), "/api/v1/messenger/send")
      .methods("POST"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMessengerSend(req, res);
        return res;
      });

  // GET /api/v1/messenger/history
  CROW_ROUTE((*this->app_), "/api/v1/messenger/history")
      .methods("GET"_method)([this](const crow::request& req) {
        crow::response res;
        this->router_->HandleMessengerHistory(req, res);
        return res;
      });
}

// ── Start / Stop
// ─────────────────────────────────────────────────────────────────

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