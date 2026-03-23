#!/bin/bash
# Pulse Server — start script (installed layout: /opt/pulse)
set -e

INSTALL_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# ── First-run: launch web setup wizard ────────────────────────────────────────
if [ ! -f "${INSTALL_DIR}/.setup_done" ]; then
    echo "[Pulse] Первый запуск — открытие мастера настройки..."
    if command -v python3 &>/dev/null; then
        python3 "${INSTALL_DIR}/setup.py" &
        sleep 1
        if [ -n "$DISPLAY" ] || [ -n "$WAYLAND_DISPLAY" ]; then
            xdg-open "http://localhost:50500" 2>/dev/null || true
        fi
        echo "[Pulse] Мастер настройки запущен: http://localhost:50500"
        echo "[Pulse] Завершите настройку в браузере, затем запустите start.sh снова."
    else
        echo "[Pulse] Ошибка: python3 не найден. Установите: sudo apt install python3"
        exit 1
    fi
    exit 0
fi

# ── Normal start ──────────────────────────────────────────────────────────────
echo "[Pulse] Запуск PostgreSQL..."
if [ -f "${INSTALL_DIR}/docker-compose.yml" ]; then
    docker compose -f "${INSTALL_DIR}/docker-compose.yml" up -d postgres \
        || docker-compose -f "${INSTALL_DIR}/docker-compose.yml" up -d postgres
    sleep 3
else
    echo "[Pulse] docker-compose.yml не найден. Запустите PostgreSQL вручную."
fi

# ── Control panel (keeps running in background) ───────────────────────────────
if command -v python3 &>/dev/null; then
    if ! pgrep -f "python3.*setup.py" &>/dev/null; then
        python3 "${INSTALL_DIR}/setup.py" &
    fi
fi

echo "[Pulse] Запуск сервера..."
printf '2\n' | "${INSTALL_DIR}/bin/server"
