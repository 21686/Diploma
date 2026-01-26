#include <iostream>
#include <string>
#include <csignal>
#include <atomic>

#include "installation/sql_generator.hpp"
// Предполагается, что сервер объявлен где-то здесь:
#include "server_manager/server_manager.hpp"

/**
 * @brief Global flag for graceful shutdown.
 */
extern std::atomic<bool> g_shutdown_requested;

/**
 * @brief Signal handler for SIGINT (Ctrl+C).
 */
void signal_handler(int signal) {
    if (signal == SIGINT) {
        std::println("[INFO] Shutdown signal received. Stopping server...");
        g_shutdown_requested.store(true);
    }
}

/**
 * @brief Interactive console for diploma project.
 */
int main() {
    // Устанавливаем обработчик сигнала для graceful shutdown
    std::signal(SIGINT, signal_handler);

    while (true) {
        std::println("\n=== Corporate Messenger - Control Panel ===");
        std::println("1. Install (generate database schema)");
        std::println("2. Start server");
        std::println("3. Exit");
        std::println("=============================================");
        std::print("Choose an option (1-3): ");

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
                std::getline(std::cin >> std::ws, configPath); // ws убирает остатки \n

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
                std::println("[INFO] Starting gRPC server on port 50051...");
                std::println("[INFO] Press Ctrl+C to stop the server.");

                // Запуск сервера (блокирующий вызов)
                auto err = server::Run(); // Должен использовать g_shutdown_requested
                if (err) {
                    std::println("[ERROR] Server failed: {}", err->What());
                } else {
                    std::println("[INFO] Server stopped gracefully.");
                }
                // После остановки сервера возвращаемся в меню
                break;
            }

            case 3: {
                std::println("[INFO] Exiting application.");
                return 0;
            }

            default:
                std::println("[WARN] Please select option 1, 2, or 3.");
                break;
        }
    }

    return 0;
}