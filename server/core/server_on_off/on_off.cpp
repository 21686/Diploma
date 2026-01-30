// server.cpp

#include "on_off.hpp"

namespace {

std::atomic<bool> g_shutdownRequested{false};

auto SignalHandler(int /*signum*/) -> void {
  g_shutdownRequested.store(true, std::memory_order_relaxed);
}

}  // namespace

error server::InitializeSignalHandlers() {
  struct sigaction sa{};
  sa.sa_handler = SignalHandler;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_RESTART;

  kvalog::Logger::Config config;
  config.format = kvalog::OutputFormat::Terminal;
  config.logToConsole = true;

  kvalog::Logger::Context context;
  context.appName = "Server";
  context.moduleName = "Runner";

  kvalog::Logger logger(config, context);

  if (sigaction(SIGINT, &sa, nullptr) != 0) {
    // logger.Error("Failed to set SIGINT handler");
  }
  if (sigaction(SIGTERM, &sa, nullptr) != 0) {
    // logger.Error("Failed to set SIGTERM handler");
  }
  return nullptr;
}

error server::Run() {
  InitializeSignalHandlers();

  // kvalog::Logger logger(kvalog::MakeDefaultLoggerConfig(), {"Server",
  // "Runner"}); logger.Info("Server started");

  while (!g_shutdownRequested.load(std::memory_order_relaxed)) {
    // Основной цикл сервера.
    // Здесь может быть обработка gRPC-потоков, опрос FPGA, обновление состояния
    // и т.д.
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }

  // logger.Info("Shutdown requested. Server stopping...");
  return nullptr;
}

error server::shutdownRequested() {
  g_shutdownRequested.load(std::memory_order_relaxed);
  return nullptr;
}