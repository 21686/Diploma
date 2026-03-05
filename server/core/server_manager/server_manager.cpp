#include "server_manager.hpp"

// server::Run(), server::RequestShutdown(), server::IsShutdownRequested()
// и server::shutdownFlag определены в on_off.cpp.
//
// Этот файл намеренно пуст — server_manager.hpp предоставляет только
// объявления, чтобы main.cpp мог использовать единственный заголовок
// для управления жизненным циклом сервера.