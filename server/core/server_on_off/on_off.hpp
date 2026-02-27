#pragma once

#include <atomic>
#include <csignal>
#include <errors/errors.hpp>
#include <kvalog/kvalog.hpp>

namespace server {

/// @brief Глобальный флаг завершения — читается всеми потоками
extern std::atomic<bool> shutdownFlag;

/// @brief Инициализирует обработчики сигналов SIGINT и SIGTERM
error InitializeSignalHandlers();

/// @brief Управляющий цикл: ждёт сигнала и завершает работу
/// @return nullptr при корректном завершении
error Run();

/// @brief Запрашивает завершение всех сервисов программно
void RequestShutdown();

/// @brief Возвращает true, если запрошено завершение
bool IsShutdownRequested();

}  // namespace server