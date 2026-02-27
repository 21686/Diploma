#include "server_manager.hpp"

#include <chrono>
#include <csignal>
#include <print>
#include <thread>

namespace server {

namespace {

// Обработчик POSIX-сигналов — устанавливает shutdownFlag из signal handler
void signalHandler(int signal) {
  std::println("\n[INFO] Signal {} received, initiating shutdown...", signal);
  server::RequestShutdown();
}

}  // namespace

error Run() {
  // Регистрируем обработчики завершения
  std::signal(SIGINT, signalHandler);
  std::signal(SIGTERM, signalHandler);

  std::println("[INFO] Server is running. Press Ctrl+C to stop.");

  // Ждём сигнала завершения
  while (!server::IsShutdownRequested()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }

  std::println("[INFO] Shutdown initiated.");
  return nullptr;
}

}  // namespace server