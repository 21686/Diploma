#pragma once

#include <atomic>
#include <errors/errors.hpp>
#include <memory>
#include <print>
#include <string>
#include <thread>

#include "web_server.hpp"

namespace webCore {

class WebInitializer {
 public:
  /**
   * @brief Creates a new WebInitializer instance.
   * @param port Port number to listen on
   * @return std::unique_ptr<WebInitializer>
   */
  static std::unique_ptr<WebInitializer> Create(uint16_t port = 50501);

  /**
   * @brief Starts the web server.
   * @return error
   */
  virtual error Start() = 0;

  /**
   * @brief Stops the web server gracefully.
   * @return error
   */
  virtual error Stop() = 0;

  /**
   * @brief Checks if the server is currently running.
   * @return bool
   */
  virtual bool IsRunning() const = 0;

  virtual ~WebInitializer() = default;
};

}  // namespace webCore