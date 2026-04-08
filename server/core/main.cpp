#include <curl/curl.h>

#include <print>
#include <string>
#include <thread>

#include "board_service.hpp"
#include "calendar_service.hpp"
#include "config_loader.hpp"
#include "errors/errors.hpp"
#include "file_manager_service.hpp"
#include "installation/sql_generator.hpp"
#include "mail_service.hpp"
#include "messenger_service.hpp"
#include "server_manager/server_manager.hpp"
#include "telemost_service.hpp"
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
inline constexpr auto fileManagerGrpcAddress = "0.0.0.0:50504";
inline constexpr auto boardGrpcAddress = "0.0.0.0:50505";
inline constexpr auto calendarGrpcAddress = "0.0.0.0:50506";
inline constexpr auto teleMostGrpcAddress = "0.0.0.0:50507";

}  // namespace policy

// ── Helpers
// ─────────────────────────────────────────────────────────────────

namespace helpers {

/// @brief Reads database connection string from config
std::tuple<std::string, error> ReadDbConnectionString(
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

/// @brief Reads storage root from config
std::tuple<std::string, error> ReadStorageRoot(const std::string& configDir) {
  auto [loader, loadErr] =
      config::ConfigLoader::Load(std::string(configDir) + "/web_config.json");
  if (loadErr) {
    return {"storage", errors::Wrap(loadErr, "Failed to load web_config.json")};
  }

  auto [root, rootErr] = loader.GetString("storage_root");
  if (rootErr) {
    return {"storage", errors::Wrap(rootErr, "Failed to read storage_root")};
  }

  return {root, nullptr};
}

}  // namespace helpers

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

// ── Чтение корня хранилища из web_config.json
// ────────────────────────────────────────────

std::string readStorageRoot(const std::string& configDir) {
  auto [loader, loadErr] =
      config::ConfigLoader::Load(std::string(configDir) + "/web_config.json");
  if (loadErr) {
    return "storage";
  }
  auto [root, rootErr] = loader.GetString("storage_root");
  if (rootErr) {
    return "storage";
  }
  return root;
}

// ── StartServers
// ─────────────────────────────────────────────────────────────────

///
/// @brief
/// Запускает рабочие потоки:
///   Рабочий 1 → webCore::WebServer              (HTTP  :50501)
///   Рабочий 2 → messenger::AsyncMessengerServer  (gRPC  :50502, async CQ)
///   Рабочий 3 → mailSvc::RunMailServer           (gRPC  :50503, sync)
///   Рабочий 4 → fileMgr::RunFileManagerServer    (gRPC  :50504, sync)
///   Рабочий 5 → boardSvc::RunBoardServer         (gRPC  :50505, sync)
///   Рабочий 6 → calendarSvc::RunCalendarServer   (gRPC  :50506, sync)
///   Рабочий 7 → teleMostSvc::RunTeleMostServer   (gRPC  :50507, sync,
///   in-memory)
///
error StartServers() {
  // Initialize libcurl
  curl_global_init(CURL_GLOBAL_ALL);

  // Read database connection string
  auto [dbConnectionString, dbErr] =
      helpers::ReadDbConnectionString(policy::configDir);
  if (dbErr) {
    std::println("[WARN] {}", dbErr->What());
    std::println("[WARN] gRPC servers will not have DB access.");
  }

  // Read storage root directory
  auto [storageRoot, storageErr] = helpers::ReadStorageRoot(policy::configDir);
  if (storageErr) {
    std::println("[WARN] {}", storageErr->What());
    std::println("[WARN] Using default storage directory.");
  }
  std::println("[INFO] File storage root: {}", storageRoot);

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

  // ── Рабочий 4: синхронный gRPC-сервер файлового менеджера ────────────

  auto fileManagerThread = std::thread([dbConnectionString, storageRoot]() {
    const auto err = fileMgr::RunFileManagerServer(
        policy::fileManagerGrpcAddress, dbConnectionString, storageRoot,
        server::shutdownFlag);

    if (err) {
      std::println("[ERROR] File manager gRPC server failed: {}", err->What());
      server::RequestShutdown();
    }
  });

  std::println("[INFO] File manager gRPC server starting on {}",
               policy::fileManagerGrpcAddress);

  // ── Рабочий 5: синхронный gRPC-сервер досок задач ────────────────────

  auto boardThread = std::thread([dbConnectionString]() {
    const auto err = boardSvc::RunBoardServer(
        policy::boardGrpcAddress, dbConnectionString, server::shutdownFlag);

    if (err) {
      std::println("[ERROR] Board gRPC server failed: {}", err->What());
      server::RequestShutdown();
    }
  });

  std::println("[INFO] Board gRPC server starting on {}",
               policy::boardGrpcAddress);

  // ── Рабочий 6: синхронный gRPC-сервер календаря ──────────────────────

  auto calendarThread = std::thread([dbConnectionString]() {
    const auto err = calendarSvc::RunCalendarServer(
        policy::calendarGrpcAddress, dbConnectionString, server::shutdownFlag);

    if (err) {
      std::println("[ERROR] Calendar gRPC server failed: {}", err->What());
      server::RequestShutdown();
    }
  });

  std::println("[INFO] Calendar gRPC server starting on {}",
               policy::calendarGrpcAddress);

  // ── Рабочий 7: синхронный gRPC-сервер телемоста (WebRTC signaling) ────────

  auto teleMostThread = std::thread([]() {
    const auto err = teleMostSvc::RunTeleMostServer(policy::teleMostGrpcAddress,
                                                    server::shutdownFlag);

    if (err) {
      std::println("[ERROR] TeleMost gRPC server failed: {}", err->What());
      server::RequestShutdown();
    }
  });

  std::println("[INFO] TeleMost gRPC server starting on {}",
               policy::teleMostGrpcAddress);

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
  if (fileManagerThread.joinable()) {
    fileManagerThread.join();
  }
  if (boardThread.joinable()) {
    boardThread.join();
  }
  if (calendarThread.joinable()) {
    calendarThread.join();
  }
  if (teleMostThread.joinable()) {
    teleMostThread.join();
  }

  return err;
}

// ── Menu
// ─────────────────────────────────────────────────────────────────────────

void Menu() {
  while (true) {
    std::println("\n=== Corporate Messenger — Control Panel ===");
    std::println("1. Install  (generate database schema)");
    std::println(
        "2. Start    (web :{} + messenger :50502 + mail :50503 + files :50504)",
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

int main(int argc, char* argv[]) {
  for (int i = 1; i < argc; ++i) {
    if (std::string(argv[i]) == "--start") {
      const auto err = StartServers();
      if (err) {
        std::println("[ERROR] Server error: {}", err->What());
        return 1;
      }
      return 0;
    }
  }
  Menu();
  return 0;
}
