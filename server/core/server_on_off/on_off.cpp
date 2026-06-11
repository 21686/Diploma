#include "on_off.hpp"

#include <chrono>
#include <print>
#include <thread>

namespace server {

// Shared shutdown flag — все потоки читают его через IsShutdownRequested()
std::atomic<bool> shutdownFlag{false};

}  // namespace server

namespace {

namespace policy {
inline constexpr auto SpinInterval = std::chrono::milliseconds(200);
inline constexpr auto WorkerDrainGrace = std::chrono::milliseconds(500);
}  // namespace policy

void SignalHandler(int /*signum*/) {
  std::println("\n[INFO] Shutdown signal received. Stopping all services...");
  server::shutdownFlag.store(true, std::memory_order_relaxed);
}

}  // namespace

error server::InitializeSignalHandlers() {
  struct sigaction sa{};
  sa.sa_handler = SignalHandler;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_RESTART;

  if (sigaction(SIGINT, &sa, nullptr) != 0) {
    return errors::New("Failed to set SIGINT handler");
  }

  if (sigaction(SIGTERM, &sa, nullptr) != 0) {
    return errors::New("Failed to set SIGTERM handler");
  }

  return nullptr;
}

/// @brief Управляющий поток: владеет shutdown-флагом, ждёт сигнала,
///        затем даёт рабочим потокам время на корректное завершение
error server::Run() {
  // Setup signal handlers
  const auto err = server::InitializeSignalHandlers();
  if (err) {
    return errors::Wrap(err, "Failed to initialize signal handlers");
  }

  static auto logger = kvalog::CreateLogger(
      kvalog::LogProfile::ColoredDefault,
      kvalog::Logger::Context{.appName = "Server",
                              .moduleName = "ControlThread"});
  logger->Info("Control thread started. Waiting for shutdown signal...");

  // Управляющий цикл — минимальный spin, не тратит CPU
  while (!server::shutdownFlag.load(std::memory_order_relaxed)) {
    std::this_thread::sleep_for(policy::SpinInterval);
  }

  logger->Info("Shutdown requested. Waiting for worker threads to finish...");

  // Даём рабочим потокам время завершить текущие запросы
  std::this_thread::sleep_for(policy::WorkerDrainGrace);

  logger->Info("All services stopped gracefully.");
  return nullptr;
}

void server::RequestShutdown() {
  server::shutdownFlag.store(true, std::memory_order_relaxed);
}

bool server::IsShutdownRequested() {
  return server::shutdownFlag.load(std::memory_order_relaxed);
}