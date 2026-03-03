#include <print>
#include <string>
#include <thread>

#include "config_loader.hpp"
#include "errors/errors.hpp"
#include "installation/sql_generator.hpp"
#include "mail_service.hpp"
#include "messenger_service.hpp"
#include "server_manager/server_manager.hpp"
#include "web_server.hpp"

// ── Константы
// ─────────────────────────────────────────────────────────────────

namespace policy {

// Директория с конфигами (db_config.json, web_config.json, grpc_config.json).
// CMakeLists POST_BUILD копирует их рядом с исполняемым файлом.
inline constexpr auto configDir = ".";
inline constexpr auto webServerPort = uint16_t{50501};
inline constexpr auto messengerGrpcAddress = "0.0.0.0:50502";
inline constexpr auto messengerWorkerThreads = 2;
inline constexpr auto mailGrpcAddress = "0.0.0.0:50503";

}  // namespace policy

// ── Чтение строки подключения к БД из конфига
// ─────────────────────────────────────────────

std::tuple<std::string, error> readDbConnectionString(
    const std::string& configDir) {
  auto [loader, loadErr] =
      config::ConfigLoader::Load(std::string(configDir) + "/db_config.json");
  if (loadErr) {
    return {"", errors::Wrap(loadErr, "Failed to load db_config.json")};
  }

  auto [host, hostErr] = loader.GetString("host");
  auto [dbname, dbErr] = loader.GetString("dbname");
  auto [user, userErr] = loader.GetString("user");
  auto [password, passErr] = loader.GetString("password");
  auto [port, portErr] = loader.GetInt("port");

  const auto fieldErr = errors::Join(hostErr, dbErr, userErr, passErr, portErr);
  if (fieldErr) {
    return {"", errors::Wrap(fieldErr, "DB config missing required fields")};
  }

  const auto connectionString =
      "host=" + host + " port=" + std::to_string(port) + " dbname=" + dbname +
      " user=" + user + " password=" + password;

  return {connectionString, nullptr};
}

// ── StartServers
// ─────────────────────────────────────────────────────────────────

///
/// @brief
/// Запускает два рабочих потока и управляющий поток.
///
///   Основной поток  → server::Run()                     (ожидает
///   SIGINT/SIGTERM) Рабочий 1       → webCore::WebServer                (HTTP
///   :50501) Рабочий 2       → messenger::AsyncMessengerServer   (gRPC  :50502,
///   async CQ)
///
error StartServers() {
  // Читаем строку подключения к БД один раз
  auto [dbConnectionString, dbErr] = readDbConnectionString(policy::configDir);
  if (dbErr) {
    std::println("[WARN] {}", dbErr->What());
    std::println("[WARN] Messenger gRPC server will not have DB access.");
    // Не прерываем запуск — веб-сервер может работать без gRPC
  }

  // ── Рабочий 1: HTTP веб-сервер ─────────────────────────────────────────

  auto webThread = std::thread([]() {
    const auto webServer =
        webCore::WebServer::Create(policy::webServerPort, policy::configDir);

    const auto err = webServer->Start();
    if (err) {
      std::println("[ERROR] Web server failed to start: {}", err->What());
      server::RequestShutdown();
      return;
    }

    // Ждём сигнала завершения
    while (!server::IsShutdownRequested()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }

    webServer->Stop();
    std::println("[INFO] Web server stopped.");
  });

  // ── Рабочий 2: async gRPC-сервер мессенджера ──────────────────────────

  auto messengerThread = std::thread([dbConnectionString]() {
    const auto err = messenger::RunAsyncMessengerServer(
        policy::messengerGrpcAddress, policy::messengerWorkerThreads,
        dbConnectionString, server::shutdownFlag);

    if (err) {
      std::println("[ERROR] Messenger gRPC server failed: {}", err->What());
      server::RequestShutdown();
    }
  });

  std::println("[INFO] Messenger gRPC server starting on {}",
               policy::messengerGrpcAddress);
  // ── Рабочий 3: синхронный gRPC-сервер почты ──────────────────────────

  auto mailThread = std::thread([dbConnectionString]() {
    const auto err = mailSvc::RunMailServer(
        policy::mailGrpcAddress, dbConnectionString, server::shutdownFlag);

    if (err) {
      std::println("[ERROR] Mail gRPC server failed: {}", err->What());
      server::RequestShutdown();
    }
  });

  std::println("[INFO] Mail gRPC server starting on {}",
               policy::mailGrpcAddress);

  // ── Управляющий поток — ждёт SIGINT/SIGTERM ────────────────────────────

  const auto err = server::Run();

  if (webThread.joinable()) {
    webThread.join();
  }
  if (messengerThread.joinable()) {
    messengerThread.join();
  }
  if (mailThread.joinable()) {
    mailThread.join();
  }

  return err;
}

// ── Menu
// ─────────────────────────────────────────────────────────────────────────

void Menu() {
  while (true) {
    std::println("\n=== Corporate Messenger — Control Panel ===");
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
// ──────────────────────────────────────────────────────────────────

int main() {
  Menu();
  return 0;
}