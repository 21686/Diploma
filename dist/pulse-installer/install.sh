#!/usr/bin/env bash
# Pulse Corporate System — Linux Installer
# Usage: sudo bash install.sh
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DATA_DIR="$SCRIPT_DIR/pulse"
INSTALL_DIR="/opt/pulse"
SETUP_PORT=50500
SETUP_URL="http://localhost:$SETUP_PORT"

if [ "$EUID" -ne 0 ]; then
    echo ""
    echo "Требуются права администратора. Перезапустите командой:"
    echo "  sudo bash $0"
    echo ""
    exit 1
fi

REAL_USER="${SUDO_USER:-$USER}"
[ "$REAL_USER" = "root" ] && REAL_USER="${LOGNAME:-root}"

echo ""
echo "╔══════════════════════════════════════════════════════════╗"
echo "║         Pulse Corporate System — Установщик              ║"
echo "╚══════════════════════════════════════════════════════════╝"
echo ""
echo "Пользователь: $REAL_USER"
echo "Директория установки: $INSTALL_DIR"
echo ""

# Определяем DISPLAY и DBUS из окружения реального пользователя
_detect_display() {
    local user="$1"
    local pid
    pid=$(pgrep -u "$user" -x gnome-shell 2>/dev/null | head -1 \
        || pgrep -u "$user" -x plasmashell 2>/dev/null | head -1 \
        || pgrep -u "$user" Xorg 2>/dev/null | head -1 \
        || pgrep -u "$user" 2>/dev/null | head -1 || true)
    if [ -n "$pid" ] && [ -r "/proc/$pid/environ" ]; then
        USER_DISPLAY=$(cat /proc/$pid/environ | tr '\0' '\n' | grep '^DISPLAY=' | head -1 | cut -d= -f2 || true)
        USER_WAYLAND=$(cat /proc/$pid/environ | tr '\0' '\n' | grep '^WAYLAND_DISPLAY=' | head -1 | cut -d= -f2 || true)
        USER_DBUS=$(cat /proc/$pid/environ | tr '\0' '\n' | grep '^DBUS_SESSION_BUS_ADDRESS=' | head -1 | cut -d= -f2- || true)
    fi
    USER_DISPLAY="${USER_DISPLAY:-${DISPLAY:-:1}}"
    USER_WAYLAND="${USER_WAYLAND:-wayland-0}"
}

_open_browser() {
    local url="$1"
    local user="$2"
    _detect_display "$user"
    if [ "$user" != "root" ]; then
        sudo -u "$user" \
            env DISPLAY="$USER_DISPLAY" \
                WAYLAND_DISPLAY="$USER_WAYLAND" \
                DBUS_SESSION_BUS_ADDRESS="${USER_DBUS:-}" \
            xdg-open "$url" 2>/dev/null && return 0 || true
        # Fallback: пробуем браузеры напрямую
        for br in firefox google-chrome chromium-browser chromium xdg-open; do
            if command -v "$br" &>/dev/null; then
                sudo -u "$user" \
                    env DISPLAY="$USER_DISPLAY" \
                        WAYLAND_DISPLAY="$USER_WAYLAND" \
                    "$br" "$url" &>/dev/null & return 0
            fi
        done
    else
        DISPLAY="${DISPLAY:-:1}" xdg-open "$url" 2>/dev/null || true
    fi
    echo ""
    echo "  Браузер не открылся автоматически."
    echo "  Откройте вручную: $url"
}

# [1/5] Python 3
echo "[1/5] Проверка Python 3..."
if ! command -v python3 &>/dev/null; then
    echo "  Установка Python 3..."
    apt-get update -qq && apt-get install -y -qq python3
fi
echo "  $(python3 --version)"

# [2/5] Docker
echo "[2/5] Проверка Docker..."
if ! command -v docker &>/dev/null; then
    echo "  Установка Docker CE..."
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
[ -n "$REAL_USER" ] && [ "$REAL_USER" != "root" ] && usermod -aG docker "$REAL_USER" 2>/dev/null || true

# [3/5] Копирование файлов
echo "[3/5] Копирование файлов в $INSTALL_DIR..."
mkdir -p "$INSTALL_DIR"
cp -r "$DATA_DIR/." "$INSTALL_DIR/"
mkdir -p "$INSTALL_DIR/storage/Общее" "$INSTALL_DIR/storage/Вложения" \
         "$INSTALL_DIR/backups" "$INSTALL_DIR/pgdata"
chown -R "$REAL_USER":"$REAL_USER" "$INSTALL_DIR" 2>/dev/null || true
chmod -R 775 "$INSTALL_DIR"
echo "  Готово."

# [4/5] Мастер настройки
echo "[4/5] Запуск мастера настройки..."

# Если setup.py уже запущен — не запускаем второй экземпляр
WIZARD_PID=""
if python3 -c \
    "import urllib.request; urllib.request.urlopen('http://localhost:$SETUP_PORT/api/status', timeout=1)" \
    2>/dev/null; then
    echo "  Мастер настройки уже запущен."
else
    # Убиваем зависший старый экземпляр если есть
    pkill -f "python3.*$INSTALL_DIR/setup.py" 2>/dev/null || true
    # Принудительно освобождаем порт если процесс ещё держит его
    fuser -k "${SETUP_PORT}/tcp" 2>/dev/null || true
    sleep 1
    export SUDO_USER="$REAL_USER"
    if [ "$REAL_USER" != "root" ]; then
        sudo -u "$REAL_USER" env SUDO_USER="$REAL_USER" python3 "$INSTALL_DIR/setup.py" &
    else
        python3 "$INSTALL_DIR/setup.py" &
    fi
    WIZARD_PID=$!
    echo "  Ожидание готовности мастера настройки..."
    for i in $(seq 1 20); do
        sleep 1
        python3 -c \
            "import urllib.request; urllib.request.urlopen('http://localhost:$SETUP_PORT/api/status', timeout=1)" \
            2>/dev/null && break
    done
fi

# [5/5] Браузер
echo "[5/5] Открытие браузера..."
_open_browser "$SETUP_URL" "$REAL_USER"

echo ""
echo "╔══════════════════════════════════════════════════════════╗"
echo "║  Мастер настройки запущен: $SETUP_URL          ║"
echo "╚══════════════════════════════════════════════════════════╝"
echo ""
echo "Заполните форму в браузере и нажмите «Установить»."
echo "После установки на рабочем столе появится ярлык «Pulse — Администратор»."
echo ""

[ -n "$WIZARD_PID" ] && wait $WIZARD_PID 2>/dev/null || true
