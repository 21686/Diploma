#include "web_initialize.hpp"

#include <print>

#include "config_loader.hpp"

namespace webCore {

class WebInitializerImpl : public WebInitializer {
 public:
  explicit WebInitializerImpl(uint16_t port, const std::string& configDir)
      : port_(port), configDir_(configDir) {}

  error Start() override {
    if (this->isRunning_.load()) {
      return nullptr;
    }

    // Create and start the web server
    this->server_ = WebServer::Create(this->port_, this->configDir_);
    const auto err = this->server_->Start();
    if (err) {
      return err;
    }

    this->isRunning_.store(true);
    std::println("[INFO] Web server started on port {}", this->port_);
    return nullptr;
  }

  error Stop() override {
    if (!this->isRunning_.load()) {
      return nullptr;
    }

    if (this->server_) {
      this->server_->Stop();
    }

    this->isRunning_.store(false);
    std::println("[INFO] Web server on port {} stopped", this->port_);
    return nullptr;
  }

  bool IsRunning() const override { return this->isRunning_.load(); }

 private:
  uint16_t port_ = 0;
  std::string configDir_;
  std::unique_ptr<webCore::WebServer> server_;
  std::atomic<bool> isRunning_{false};
};

std::unique_ptr<WebInitializer> WebInitializer::Create(
    const std::string& configDir) {
  static auto logger = kvalog::CreateLogger("web", "WebInitializer");

  // Read port from web_config.json
  auto [loader, loadErr] =
      config::ConfigLoader::Load(configDir + "/web_config.json");
  if (loadErr) {
    logger.Error("Failed to load web config: " + loadErr->What() +
                 ". Using default port 8080.");
    return std::make_unique<WebInitializerImpl>(uint16_t{8080}, configDir);
  }

  auto [port, portErr] = loader.GetInt("port");
  if (portErr) {
    logger.Error("web_config.json missing 'port': " + portErr->What() +
                 ". Using default port 8080.");
    return std::make_unique<WebInitializerImpl>(uint16_t{8080}, configDir);
  }

  return std::make_unique<WebInitializerImpl>(static_cast<uint16_t>(port),
                                              configDir);
}

}  // namespace webCore