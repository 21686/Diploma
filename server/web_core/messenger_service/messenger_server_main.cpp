#include <atomic>
#include <csignal>
#include <iostream>
#include <print>

#include "errors/errors.hpp"
#include "kvalog/kvalog.hpp"
#include "messenger_service.hpp"

// ─────────────────────────────────────────────────────────────────────────────
// Global shutdown flag
// ─────────────────────────────────────────────────────────────────────────────

namespace {

std::atomic<bool> g_shutdownFlag{false};

void signal_handler(int /*signum*/) {
  std::println(
      "\n[INFO] Shutdown signal received. Stopping messenger server...");
  g_shutdownFlag.store(true, std::memory_order_relaxed);
}

}  // namespace

// ─────────────────────────────────────────────────────────────────────────────
// Main
// ─────────────────────────────────────────────────────────────────────────────

int main() {
  static auto logger =
      kvalog::CreateLogger(kvalog::LogProfile::ColoredDefault,
                           kvalog::Logger::Context{.appName = "MessengerServer",
                                                   .moduleName = "Main"});

  logger->Info("Starting standalone messenger gRPC server...");

  // Setup signal handlers for graceful shutdown
  struct sigaction sa{};
  sa.sa_handler = signal_handler;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_RESTART;

  if (sigaction(SIGINT, &sa, nullptr) != 0) {
    std::cerr << "[ERROR] Failed to set SIGINT handler\n";
    return 1;
  }

  if (sigaction(SIGTERM, &sa, nullptr) != 0) {
    std::cerr << "[ERROR] Failed to set SIGTERM handler\n";
    return 1;
  }

  // Start the async messenger server
  constexpr auto address = "0.0.0.0:50502";
  constexpr auto workerThreadCount = 2;

  const auto err = messenger::RunAsyncMessengerServer(
      address, workerThreadCount, g_shutdownFlag);

  if (err) {
    logger->Error("Messenger server failed: {}", err->What());
    std::cerr << "[ERROR] " << err->What() << "\n";
    return 1;
  }

  logger->Info("Messenger server stopped successfully.");
  return 0;
}
