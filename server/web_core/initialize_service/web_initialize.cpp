#include "web_initialize.hpp"

#include <print>

#include "config_loader.hpp"

namespace webCore {

class WebInitializerImpl : public WebInitializer {
 public:
  explicit WebInitializerImpl(uint16_t port, const std::string& configDir)
      : port(port), configDir(configDir), server(nullptr), isRunning(false) {}

  error Start() override {
    if (this->isRunning.load()) {
      return nullptr;
    }

    // Create and start the web server
    this->server = WebServer::Create(this->port, this->configDir);
    const auto err = this->server->Start();
    if (err) {
      return err;
    }

    this->isRunning.store(true);
    std::println("[INFO] Web server started on port {}", this->port);
    return nullptr;
  }

  error Stop() override {
    if (!this->isRunning.load()) {
      return nullptr;
    }

    if (this->server) {
      this->server->Stop();
    }

    this->isRunning.store(false);
    std::println("[INFO] Web server on port {} stopped", this->port);
    return nullptr;
  }

  bool IsRunning() const override { return this->isRunning.load(); }

 private:
  uint16_t port = 0;
  std::string configDir;
  std::unique_ptr<webCore::WebServer> server = nullptr;
  std::atomic<bool> isRunning{false};
};

std::unique_ptr<WebInitializer> WebInitializer::Create(
    const std::string& configDir) {
  kvalog::Logger::Context context;
  context.appName = "web";
  context.moduleName = "WebInitializer";
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault, context);

  // Read port from web_config.json
  auto [loader, loadErr] =
      config::ConfigLoader::Load(configDir + "/web_config.json");
  if (loadErr) {
    logger->Error("Failed to load web config: " + loadErr->What() +
                  ". Using default port 8080.");
    return std::make_unique<WebInitializerImpl>(uint16_t{8080}, configDir);
  }

  auto [port, portErr] = loader.GetInt("port");
  if (portErr) {
    logger->Error("web_config.json missing 'port': " + portErr->What() +
                  ". Using default port 8080.");
    return std::make_unique<WebInitializerImpl>(uint16_t{8080}, configDir);
  }

  return std::make_unique<WebInitializerImpl>(static_cast<uint16_t>(port),
                                              configDir);
}

}  // namespace webCore