#!/usr/bin/env bash
# Pulse Corporate System — Linux Installer
# Usage: sudo bash install_linux.sh
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
INSTALL_DIR="/opt/pulse"
SETUP_PORT=50500
SETUP_URL="http://localhost:$SETUP_PORT"

# ── Root check ─────────────────────────────────────────────────────────────────
if [ "$EUID" -ne 0 ]; then
    echo ""
    echo "Требуются права администратора. Перезапустите командой:"
    echo "  sudo bash $0"
    echo ""
    exit 1
fi

REAL_USER="${SUDO_USER:-$USER}"
if [ "$REAL_USER" = "root" ]; then
    REAL_USER="${LOGNAME:-root}"
fi

echo ""
echo "╔══════════════════════════════════════════════════════════╗"
echo "║         Pulse Corporate System — Установщик              ║"
echo "╚══════════════════════════════════════════════════════════╝"
echo ""
echo "Пользователь: $REAL_USER"
echo "Директория установки: $INSTALL_DIR"
echo ""

# ── Step 1: Python 3 ───────────────────────────────────────────────────────────
echo "[1/5] Проверка Python 3..."
if ! command -v python3 &>/dev/null; then
    echo "  Установка Python 3..."
    apt-get update -qq
    apt-get install -y -qq python3
fi
echo "  $(python3 --version)"

# ── Step 2: Docker ─────────────────────────────────────────────────────────────
echo "[2/5] Проверка Docker..."
if ! command -v docker &>/dev/null; then
    echo "  Docker не найден. Установка Docker CE..."
    apt-get update -qq
    apt-get install -y -qq ca-certificates curl
    install -m 0755 -d /etc/apt/keyrings
    curl -fsSL https://download.docker.com/linux/ubuntu/gpg \
        -o /etc/apt/keyrings/docker.asc 2>/dev/null
    chmod a+r /etc/apt/keyrings/docker.asc
    CODENAME="$(. /etc/os-release && echo "${VERSION_CODENAME:-$(lsb_release -cs 2>/dev/null || echo noble)}")"
    echo \
        "deb [arch=$(dpkg --print-architecture) signed-by=/etc/apt/keyrings/docker.asc] \
https://download.docker.com/linux/ubuntu ${CODENAME} stable" \
        > /etc/apt/sources.list.d/docker.list
    apt-get update -qq
    apt-get install -y -qq docker-ce docker-ce-cli containerd.io docker-compose-plugin
    echo "  Docker установлен."
else
    echo "  $(docker --version)"
fi

systemctl enable --now docker 2>/dev/null || true

# Добавляем пользователя в группу docker
if [ -n "$REAL_USER" ] && [ "$REAL_USER" != "root" ]; then
    usermod -aG docker "$REAL_USER" 2>/dev/null || true
fi

# ── Step 3: Copy files to /opt/pulse ──────────────────────────────────────────
echo "[3/5] Копирование файлов в $INSTALL_DIR..."
mkdir -p "$INSTALL_DIR"

# Copy packaging directory (setup wizard + configs)
cp -r "$PROJECT_DIR/packaging/." "$INSTALL_DIR/"

# Copy installer binary to packaging/bin/
mkdir -p "$INSTALL_DIR/bin"
if [ -f "$PROJECT_DIR/installer/server" ]; then
    cp "$PROJECT_DIR/installer/server" "$INSTALL_DIR/bin/server"
    chmod 755 "$INSTALL_DIR/bin/server"
fi

# Copy admin panel, sql schemas, Dockerfile.server
cp -r "$PROJECT_DIR/server/admin/" "$INSTALL_DIR/admin/"
cp -r "$PROJECT_DIR/sql/"          "$INSTALL_DIR/sql/"
if [ -f "$PROJECT_DIR/Dockerfile.server" ]; then
    cp "$PROJECT_DIR/Dockerfile.server" "$INSTALL_DIR/Dockerfile.server"
fi

# Storage directories
mkdir -p "$INSTALL_DIR/storage/Общее"
mkdir -p "$INSTALL_DIR/storage/Вложения"
mkdir -p "$INSTALL_DIR/backups"
mkdir -p "$INSTALL_DIR/pgdata"

# Permissions: install dir writable by real user (setup.py runs as user)
chown -R "$REAL_USER":"$REAL_USER" "$INSTALL_DIR" 2>/dev/null || true
chmod -R 775 "$INSTALL_DIR"
echo "  Файлы скопированы."

# ── Step 4: Setup wizard ───────────────────────────────────────────────────────
echo "[4/5] Запуск мастера настройки..."
SETUP_PY="$INSTALL_DIR/setup.py"

if [ ! -f "$SETUP_PY" ]; then
    echo "  ОШИБКА: $SETUP_PY не найден."
    exit 1
fi

# Export SUDO_USER so setup.py knows the real user for shortcuts
export SUDO_USER="$REAL_USER"

if [ "$REAL_USER" != "root" ]; then
    sudo -u "$REAL_USER" env SUDO_USER="$REAL_USER" python3 "$SETUP_PY" &
else
    python3 "$SETUP_PY" &
fi
WIZARD_PID=$!

# Wait for wizard to accept connections
echo "  Ожидание готовности мастера настройки..."
for i in $(seq 1 20); do
    sleep 1
    if python3 -c \
        "import urllib.request; urllib.request.urlopen('$SETUP_URL/api/status', timeout=1)" \
        2>/dev/null; then
        break
    fi
done

# ── Step 5: Open browser ───────────────────────────────────────────────────────
echo "[5/5] Открытие браузера..."
if [ "$REAL_USER" != "root" ]; then
    sudo -u "$REAL_USER" \
        env DISPLAY="${DISPLAY:-:0}" WAYLAND_DISPLAY="${WAYLAND_DISPLAY:-}" \
        xdg-open "$SETUP_URL" 2>/dev/null || true
else
    DISPLAY="${DISPLAY:-:0}" xdg-open "$SETUP_URL" 2>/dev/null || true
fi

echo ""
echo "╔══════════════════════════════════════════════════════════╗"
echo "║  Мастер настройки запущен: $SETUP_URL          ║"
echo "╚══════════════════════════════════════════════════════════╝"
echo ""
echo "Заполните форму в браузере и нажмите «Установить»."
echo "После установки на рабочем столе появится ярлык"
echo "«Pulse — Администратор» для доступа к панели управления."
echo ""
echo "Для запуска вручную (если нужно):"
echo "  cd $INSTALL_DIR && docker compose up -d"
echo ""

wait $WIZARD_PID 2>/dev/null || true
