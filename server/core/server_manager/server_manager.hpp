#pragma once

#include <atomic>
#include <errors/errors.hpp>

namespace server {

/// @brief Глобальный флаг завершения — определён в on_off.cpp
extern std::atomic<bool> shutdownFlag;

/// @brief Запрашивает остановку всех серверов (thread-safe)
inline void RequestShutdown() { shutdownFlag.store(true); }

/// @brief Возвращает true, если был запрошен shutdown
inline bool IsShutdownRequested() { return shutdownFlag.load(); }

///
/// @brief
/// Блокирует вызывающий поток до получения SIGINT/SIGTERM или
/// до вызова RequestShutdown() из любого другого потока.
/// @return nullptr при штатном завершении, error при проблемах с сигналами
///
error Run();

}  // namespace server