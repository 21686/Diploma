// server.hpp

#pragma once

#include <atomic>
#include <csignal>
#include <errors/errors.hpp>
#include <kvalog/kvalog.hpp>
namespace server {

/// @brief Инициализирует обработчики сигналов SIGINT и SIGTERM.
error InitializeSignalHandlers();

/// @brief Запускает основной цикл сервера.
/// @return Код завершения (0 при корректном завершении).
error Run();

/// @brief Возвращает true, если запрошено завершение работы.
/// @return Флаг завершения.
error shutdownRequested();

}  // namespace server