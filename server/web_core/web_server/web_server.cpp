#include "web_server.hpp"

#include "kvalog/kvalog.hpp"

namespace webCore {

WebServer::WebServer(uint16_t port)
    : port_(port),
      app_(std::make_unique<crow::App<>>()),
      router_(RequestRouter::Create()) {}

WebServer::~WebServer() {
  if (isRunning_) {
    Stop();
  }
}

std::unique_ptr<WebServer> WebServer::Create(uint16_t port) {
  return std::unique_ptr<WebServer>(new WebServer(port));
}

void WebServer::setupRoutes() {
  app_->route<crow::black_magic::get_parameter_tag("/api/v1/<path>")>(
          "/api/v1/<path>")
      .methods("POST"_method)([this](const crow::request& req,
                                     crow::response& res,
                                     const std::string& path) {
        this->router_->HandleRequest(req, res, path);
      });
}

error WebServer::Start() {
  if (isRunning_) {
    return errors::New("Web server is already running");
  }

  setupRoutes();

  // Настраиваем порт и многопоточность перед запуском
  app_->port(port_);
  app_->multithreaded();

  isRunning_ = true;

  serverThread_ = std::thread([this]() {
    try {
      app_->run();
    } catch (...) {
      isRunning_ = false;
      throw;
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