#include <print>
#include <string>
#include <thread>

#include "errors/errors.hpp"
#include "installation/sql_generator.hpp"
#include "messenger_service.hpp"
#include "server_on_off/on_off.hpp"
#include "web_server.hpp"

// ── Constants
// ─────────────────────────────────────────────────────────────────
//
// Runtime values (ports, addresses) are intentionally kept here so they are
// visible in one place, but all persistence config (DB credentials, gRPC
// addresses) is read from the ./configs/ directory at startup.

namespace policy {

// Directory where db_config.json / web_config.json / grpc_config.json live.
// The CMakeLists POST_BUILD step copies them next to the executable, so "."
// (current working directory) resolves correctly when the binary is run from
// the build/bin/ directory.
inline constexpr auto configDir = ".";

inline constexpr auto webServerPort = uint16_t{50501};
inline constexpr auto messengerGrpcAddress = "0.0.0.0:50502";
inline constexpr auto messengerWorkerThreads = 2;

}  // namespace policy

// ── StartServers
// ──────────────────────────────────────────────────────────────

///
/// @brief
/// Launches two worker threads and a control thread.
///
/// Thread layout:
///   main thread  → server::Run()                (control: owns shutdown flag,
///                                                          catches
///                                                          SIGINT/SIGTERM)
///   worker 1     → webCore::WebServer            (HTTP  :50501)
///   worker 2     → messenger::AsyncMessengerServer (gRPC :50502, async CQ)
///
/// messenger_server_main.cpp is NOT involved — the gRPC server logic is part
/// of messenger_service.cpp and is started inline here.
///
error StartServers() {
  // ── Worker 1: HTTP web server ──────────────────────────────────────────

  auto webThread = std::thread([]() {
    // Config files are read from policy::configDir at construction time.
    const auto webServer =
        webCore::WebServer::Create(policy::webServerPort, policy::configDir);

    const auto err = webServer->Start();
    if (err) {
      std::println("[ERROR] Web server failed to start: {}", err->What());
      server::RequestShutdown();
      return;
    }

    // Spin until the control thread requests shutdown
    while (!server::IsShutdownRequested()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }

    webServer->Stop();
    std::println("[INFO] Web server stopped.");
  });

  // ── Worker 2: async gRPC messenger server ─────────────────────────────
  //
  // RunAsyncMessengerServer is defined in messenger_service.cpp.
  // messenger_server_main.cpp is a standalone entrypoint that is NOT compiled
  // into this binary — see CMakeLists.txt (messenger_server target is
  // commented out).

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

  // ── Control thread ────────────────────────────────────────────────────
  // Blocks until SIGINT / SIGTERM / RequestShutdown()
  const auto err = server::Run();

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
    std::println("2. Start    (web :{} + messenger gRPC :50502)",
                 policy::webServerPort);
    std::println("3. Shutdown (stop all services)");
    std::println("4. Exit");
    std::println("===========================================");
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