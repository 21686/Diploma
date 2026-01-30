#include "web_initialize.hpp"

namespace webCore {

class WebInitializerImpl : public WebInitializer {
 private:
  uint16_t port_;
  std::unique_ptr<webCore::WebServer> server_;
  std::atomic<bool> isRunning_{false};
  std::thread serverThread_;

 public:
  explicit WebInitializerImpl(uint16_t port) : port_(port) {}

  static std::unique_ptr<WebInitializer> Create(uint16_t port = 50501) {
    return std::make_unique<WebInitializerImpl>(port);
  }

  error Start() override {
    if (isRunning_.load()) {
      return nullptr;
    }

    server_ = WebServer::Create(port_);
    auto err = server_->Start();
    if (err) {
      return err;
    }

    isRunning_.store(true);
    std::println("[INFO] Web server started on port {}", port_);

    return nullptr;
  }

  error Stop() override {
    if (!isRunning_.load()) {
      return nullptr;
    }

    if (server_) {
      server_->Stop();
    }

    isRunning_.store(false);

    if (serverThread_.joinable()) {
      serverThread_.join();
    }

    std::println("[INFO] Web server on port {} stopped", port_);
    return nullptr;
  }

  bool IsRunning() const override { return isRunning_.load(); }
};

std::unique_ptr<WebInitializer> WebInitializer::Create(uint16_t port) {
  return WebInitializerImpl::Create(port);
}

}  // namespace webCore