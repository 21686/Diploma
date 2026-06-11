@echo off
setlocal
set "INSTALL_DIR=%~dp0"

taskkill /F /IM server.exe >nul 2>&1 || echo [Pulse] Server was not running.

if exist "%INSTALL_DIR%docker-compose.yml" (
    docker compose -f "%INSTALL_DIR%docker-compose.yml" down 2>nul
    if errorlevel 1 docker-compose -f "%INSTALL_DIR%docker-compose.yml" down 2>nul
)

echo [Pulse] Stopped.
