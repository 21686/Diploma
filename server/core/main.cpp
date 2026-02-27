#include <print>
#include <string>
#include <thread>

#include "errors/errors.hpp"
#include "installation/sql_generator.hpp"
#include "messenger_service.hpp"
#include "server_on_off/on_off.hpp"
#include "web_initialize.hpp"
#include "web_server.hpp"

// ── Constants
// ─────────────────────────────────────────────────────────────────

namespace policy {

inline constexpr auto webServerPort = 50501;
inline constexpr auto messengerGrpcAddress = "0.0.0.0:50502";
inline constexpr auto messengerWorkerThreads = 2;

}  // namespace policy

// ── StartServers
// ──────────────────────────────────────────────────────────────

///
/// @brief
/// Запускает два рабочих потока и управляющий поток.
///
/// Схема:
///   main thread → управляющий поток (server::Run) — владеет shutdown-флагом,
///                                                    ловит SIGINT/SIGTERM
///   worker thread 1 → webCore::WebServer              (HTTP  :50501)
///   worker thread 2 → messenger::AsyncMessengerServer  (gRPC :50502, async CQ)
///
error StartServers() {
  // ── Worker thread 1: HTTP web server ──────────────────────────────────────

  auto webThread = std::thread([]() {
    const auto webServer = webCore::WebServer::Create(policy::webServerPort);

    const auto err = webServer->Start();
    if (err) {
      std::println("[ERROR] Web server failed: {}", err->What());
      server::RequestShutdown();
      return;
    }

    std::println("[INFO] Web server started on port {}", policy::webServerPort);

    // Ждём сигнала завершения от управляющего потока
    while (!server::IsShutdownRequested()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }

    webServer->Stop();
    std::println("[INFO] Web server stopped.");
  });

  // ── Worker thread 2: async gRPC messenger server ──────────────────────────

  auto messengerThread = std::thread([]() {
    const auto err = messenger::RunAsyncMessengerServer(
        policy::messengerGrpcAddress, policy::messengerWorkerThreads,
        server::shutdownFlag);

    if (err) {
      std::println("[ERROR] Messenger gRPC server failed: {}", err->What());
      server::RequestShutdown();
    }
  });

  std::println("[INFO] Messenger gRPC server starting on {}",
               policy::messengerGrpcAddress);

  // ── Control thread (this thread): owns shutdown flag ─────────────────────

  // server::Run() blocks until SIGINT/SIGTERM or RequestShutdown()
  const auto err = server::Run();

  // Shutdown flag is now set — wait for worker threads to finish
  if (webThread.joinable()) {
    webThread.join();
  }

  if (messengerThread.joinable()) {
    messengerThread.join();
  }

  return err;
}

// ── Menu
// ──────────────────────────────────────────────────────────────────────

void Menu() {
  while (true) {
    std::println("\n=== Corporate Messenger - Control Panel ===");
    std::println("1. Install  (generate database schema)");
    std::println("2. Start    (web :50501 + messenger gRPC :50502)");
    std::println("3. Shutdown (stop all services)");
    std::println("4. Exit");
    std::println("=============================================");
    std::print("Choose an option (1-4): ");

    int choice = 0;
    if (!(std::cin >> choice)) {
      std::cin.clear();
      std::cin.ignore(10000, '\n');
      std::println("[WARN] Invalid input. Please enter a number.");
      continue;
    }

    switch (choice) {
      case 1: {
        std::print("Enter path to config.json: ");
        std::string configPath;
        std::getline(std::cin >> std::ws, configPath);

        std::print("Enter output SQL path: ");
        std::string outputPath;
        std::getline(std::cin >> std::ws, outputPath);

        sqlgen::SqlGenerator generator(configPath, outputPath);
        const auto err = generator.Generate();
        if (err) {
          std::println("[ERROR] {}", err->What());
        } else {
          std::println("[DONE] SQL schema generated successfully.");
        }
        break;
      }

      case 2: {
        const auto err = StartServers();
        if (err) {
          std::println("[ERROR] Server error: {}", err->What());
        }
        break;
      }

      case 3: {
        server::RequestShutdown();
        std::println("[INFO] Shutdown requested.");
        break;
      }

      case 4: {
        std::println("[INFO] Exiting.");
        return;
      }

      default:
        std::println("[WARN] Please select 1, 2, 3, or 4.");
        break;
    }
  }
}

// ── Entry point
// ───────────────────────────────────────────────────────────────

int main() {
  Menu();
  return 0;
}