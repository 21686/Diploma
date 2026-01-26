#pragma once
#include <atomic>
#include "errors.hpp" // из вашего errors.txt

namespace server {

extern std::atomic<bool> g_shutdown_requested;

/**
 * @brief Runs the gRPC server in blocking mode.
 * @return error::ErrorPtr on failure, nullptr on graceful shutdown.
 */
error::ErrorPtr Run();

} // namespace server