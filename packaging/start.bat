@echo off
setlocal
set "INSTALL_DIR=%~dp0"

echo [Pulse] Starting PostgreSQL...
if exist "%INSTALL_DIR%docker-compose.yml" (
    docker compose -f "%INSTALL_DIR%docker-compose.yml" up -d postgres 2>nul
    if errorlevel 1 docker-compose -f "%INSTALL_DIR%docker-compose.yml" up -d postgres 2>nul
    timeout /t 5 /nobreak >nul
) else (
    echo [Pulse] docker-compose.yml not found. Start PostgreSQL manually.
)

echo [Pulse] Starting server...
echo 2 | "%INSTALL_DIR%bin\server.exe"
