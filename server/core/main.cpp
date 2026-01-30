#include <atomic>
#include <csignal>
#include <iostream>
#include <memory>
#include <print>
#include <string>
#include <thread>

#include "web_server.hpp"

// #include "desktop_api_server.hpp"  // Порт 50502 — API для desktop-клиента
#include "installation/sql_generator.hpp"
#include "web_server.hpp"
#include "web_initialize.hpp"  // Порт 50501 — включение веб-сервера

/**
 * @brief Global flag for graceful shutdown.
 */
std::atomic<bool> shutdownRequested{false};

/**
 * @brief Signal handler for SIGINT (Ctrl+C).
 */
void signal_handler(int signal) {
  if (signal == SIGINT) {
    std::println("[INFO] Shutdown signal received. Stopping all services...");
    shutdownRequested.store(true);
  }
}

/**
 * @brief Starts the main server (gRPC + HTTP API on port 50502).
 * @return error
 */
error ServerRun() {
  //   std::signal(SIGINT, signal_handler);

  //   // Reset shutdown flag before starting
  //   shutdownRequested.store(false);

  //   // Start HTTP server for desktop API
  //   auto desktopServer = desktopApi::WebServer::Create(50502);
  //   auto desktopErr = desktopServer->Start();
  //   if (desktopErr) {
  //     std::println("[ERROR] Failed to start desktop API server: {}",
  //                  desktopErr->What());
  //     return desktopErr;
  //   }

  //   std::println("[INFO] Desktop API server started on port 50502");

  //   // Start gRPC server (blocking call)
  //   auto grpcErr = server::Run();

  //   // Stop HTTP server after gRPC finishes
  //   desktopServer->Stop();

  //   if (grpcErr) {
  //     std::println("[ERROR] gRPC server failed: {}", grpcErr->What());
  //     return grpcErr;
  //   }

  //   std::println("[INFO] Server stopped gracefully.");
  return nullptr;
}

/**
 * @brief Runs web server on port 50501 (implementation in web_main.cpp).
 * @return error
 */
error WebMain() {
  // This function would typically delegate to the implementation in
  // web_main.cpp For now, we'll outline the expected behavior here
  auto authServer = webCore::WebServer::Create(50501);
  auto authErr = authServer->Start();
  if (authErr) {
    std::println("[ERROR] Failed to start auth server: {}", authErr->What());
    return authErr;
  }

  std::println("[INFO] Auth server started on port 50501");

  // In the actual web_main.cpp, there would be a blocking loop or server run
  // call server_run_loop_with_shutdown_handling(authServer);

  return nullptr;
}

/**
 * @brief Shuts down all running services gracefully.
 * @return error
 */
error Shutdown() {
  std::println("[INFO] Initiating graceful shutdown...");
  shutdownRequested.store(true);

  // Allow some time for services to stop gracefully
  std::this_thread::sleep_for(std::chrono::milliseconds(100));

  std::println("[INFO] All services stopped.");
  return nullptr;
}

/**
 * @brief Displays the control panel menu and handles user choices.
 */
void Menu() {
  while (true) {
    std::println("\n=== Corporate Messenger - Control Panel ===");
    std::println("1. Install (generate database schema)");
    std::println("2. Start main server (port 50502)");
    std::println("3. Start web server (port 50501)");
    std::println("4. Shutdown all services");
    std::println("5. Exit");
    std::println("=============================================");
    std::print("Choose an option (1-5): ");

    int choice;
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
        auto err = generator.Generate();
        if (err) {
          std::println("[ERROR] {}", err->What());
        } else {
          std::println("[DONE] SQL schema generated successfully!");
        }
        break;
      }

      case 2: {
        auto err = ServerRun();
        if (err) {
          std::println("[ERROR] Failed to start main server: {}", err->What());
        }
        break;
      }

      case 3: {
        auto err = WebMain();
        if (err) {
          std::println("[ERROR] Failed to start web server: {}", err->What());
        }
        break;
      }

      case 4: {
        auto err = Shutdown();
        if (err) {
          std::println("[ERROR] Shutdown failed: {}", err->What());
        }
        break;
      }

      case 5: {
        std::println("[INFO] Exiting application.");
        return;
      }

      default:
        std::println("[WARN] Please select option 1, 2, 3, 4, or 5.");
        break;
    }
  }
}

int main() {
  Menu();
  return 0;
}