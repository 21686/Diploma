#!/usr/bin/env bash
# Собирает дистрибутив pulse-installer.tar.gz (Linux) и pulse-installer.zip (Windows/universal)
# Запуск: bash build_installer.sh
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DIST="$ROOT/dist"
PKG="$DIST/pulse-installer"

echo ""
echo "╔══════════════════════════════════════════════════════════╗"
echo "║         Pulse Corporate System — Сборка дистрибутива     ║"
echo "╚══════════════════════════════════════════════════════════╝"
echo ""

# ── Очистка ────────────────────────────────────────────────────────────────────
rm -rf "$PKG"
mkdir -p "$PKG/pulse/bin" "$PKG/pulse/bin/public" "$PKG/pulse/admin" "$PKG/pulse/sql"

# ── Копирование файлов приложения ──────────────────────────────────────────────
echo "Копирование файлов..."

# setup wizard
cp "$ROOT/packaging/setup.py"          "$PKG/pulse/"
cp "$ROOT/packaging/setup.html"        "$PKG/pulse/"

# CRM-коннектор (read-only прокси к внешней CRM) + шаблон конфига
cp "$ROOT/packaging/crm_connector.py"  "$PKG/pulse/"
cp "$ROOT/packaging/crm_config.json"   "$PKG/pulse/"

# docker compose template (overwritten at install time by setup.py /api/save-config)
cp "$ROOT/packaging/docker-compose.yml" "$PKG/pulse/"

# runtime Dockerfile
cp "$ROOT/Dockerfile.server"           "$PKG/pulse/"

# конфиги (шаблоны — будут перезаписаны мастером настройки)
cp "$ROOT/packaging/db_config.json"    "$PKG/pulse/"
cp "$ROOT/packaging/web_config.json"   "$PKG/pulse/"
cp "$ROOT/packaging/grpc_config.json"  "$PKG/pulse/"
cp "$ROOT/packaging/install_config.json" "$PKG/pulse/"

# сервер (динамически слинкованный, работает в ubuntu:25.10 контейнере)
cp "$ROOT/build/bin/server"            "$PKG/pulse/bin/server"
chmod 755                              "$PKG/pulse/bin/server"
strip                                  "$PKG/pulse/bin/server"

# Генерируем schema.sql на машине сборки (бинарник здесь работает нативно)
echo "Генерация schema.sql..."
SCHEMA_OUT="$PKG/pulse/schema.sql"
TEMP_CFG="$(mktemp /tmp/pulse_build_cfg.XXXXXX.json)"
cat > "$TEMP_CFG" << 'EOF'
{"admin":{"name":"","email":"","password":""},"employees":[],"departments":[],"chats":[]}
EOF
# Запускаем бинарник в режиме генерации схемы (меню: 1 = generate, 4 = exit)
printf "1\n%s\n%s\n4\n" "$TEMP_CFG" "$SCHEMA_OUT" \
    | "$ROOT/build/bin/server" > /dev/null 2>&1 || true
rm -f "$TEMP_CFG"
if [ -f "$SCHEMA_OUT" ] && [ -s "$SCHEMA_OUT" ]; then
    echo "  schema.sql готов ($(wc -c < "$SCHEMA_OUT") байт)"
else
    echo "  ПРЕДУПРЕЖДЕНИЕ: schema.sql не сгенерирован автоматически."
    echo "  Убедитесь что build/bin/server поддерживает режим генерации схемы."
fi

# Vue фронтенд (статика, раздаётся сервером из ./bin/public/)
if [ -d "$ROOT/build/bin/public" ]; then
    cp -r "$ROOT/build/bin/public/."   "$PKG/pulse/bin/public/"
elif [ -d "$ROOT/client/dist" ]; then
    cp -r "$ROOT/client/dist/."        "$PKG/pulse/bin/public/"
else
    echo "ПРЕДУПРЕЖДЕНИЕ: client/dist не найден. Запустите: cd client && npm run build"
fi

# панель администратора
cp -r "$ROOT/server/admin/."           "$PKG/pulse/admin/"

# SQL схемы
cp "$ROOT/sql/mail_schema.sql"             "$PKG/pulse/sql/"
cp "$ROOT/sql/calendar_schema.sql"         "$PKG/pulse/sql/"
cp "$ROOT/sql/file_server_schema.sql"      "$PKG/pulse/sql/"
cp "$ROOT/sql/file_server_test_data.sql"   "$PKG/pulse/sql/"

# ── Генерация install.sh (Linux) ───────────────────────────────────────────────
echo "Генерация install.sh..."
cat > "$PKG/install.sh" << 'INSTALL_SH'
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

# Проверить / установить docker compose (plugin v2 или standalone v1)
_install_compose() {
    # 1. Попробовать через apt (работает на Ubuntu 22.04+ с Docker CE)
    apt-get install -y -qq docker-compose-plugin 2>/dev/null && \
        docker compose version >/dev/null 2>&1 && return 0

    # 2. Скачать standalone binary с GitHub (работает на любой Ubuntu/Debian)
    echo "  Скачиваем docker-compose standalone binary..."
    ARCH="$(uname -m)"
    # GitHub иногда недоступен — пробуем несколько зеркал
    COMPOSE_VER="v2.27.1"
    COMPOSE_URL="https://github.com/docker/compose/releases/download/${COMPOSE_VER}/docker-compose-linux-${ARCH}"
    COMPOSE_DST="/usr/local/bin/docker-compose"
    if curl -fsSL --connect-timeout 30 "$COMPOSE_URL" -o "$COMPOSE_DST" 2>/dev/null; then
        chmod +x "$COMPOSE_DST"
        docker-compose --version >/dev/null 2>&1 && return 0
    fi

    # 3. Добавить официальный репозиторий Docker и поставить плагин
    echo "  Добавляем репозиторий Docker CE..."
    curl -fsSL https://download.docker.com/linux/ubuntu/gpg \
        | gpg --dearmor -o /etc/apt/keyrings/docker.gpg 2>/dev/null || \
      curl -fsSL https://download.docker.com/linux/ubuntu/gpg \
        | apt-key add - 2>/dev/null || true
    CODENAME="$(. /etc/os-release && echo "${VERSION_CODENAME:-focal}")"
    echo "deb [arch=$(dpkg --print-architecture) signed-by=/etc/apt/keyrings/docker.gpg] \
https://download.docker.com/linux/ubuntu ${CODENAME} stable" \
        > /etc/apt/sources.list.d/docker-ce.list 2>/dev/null || \
    echo "deb [arch=$(dpkg --print-architecture)] \
https://download.docker.com/linux/ubuntu ${CODENAME} stable" \
        > /etc/apt/sources.list.d/docker-ce.list
    apt-get update -qq 2>/dev/null
    apt-get install -y -qq docker-compose-plugin 2>/dev/null && \
        docker compose version >/dev/null 2>&1 && return 0

    return 1
}

COMPOSE_OK=0
docker compose version >/dev/null 2>&1    && COMPOSE_OK=1
docker-compose --version >/dev/null 2>&1  && COMPOSE_OK=1
if [ "$COMPOSE_OK" -eq 0 ]; then
    echo "  Docker Compose не найден, устанавливаем..."
    if _install_compose; then
        COMPOSE_OK=1
    fi
fi
if [ "$COMPOSE_OK" -eq 1 ]; then
    echo "  $(docker compose version 2>/dev/null || docker-compose --version)"
else
    echo "  ОШИБКА: docker compose установить не удалось."
    echo "  Установите вручную и повторите:"
    echo "    curl -SL https://github.com/docker/compose/releases/download/v2.27.1/docker-compose-linux-x86_64 \\"
    echo "         -o /usr/local/bin/docker-compose && chmod +x /usr/local/bin/docker-compose"
    exit 1
fi

# [3/5] Копирование файлов
echo "[3/5] Копирование файлов в $INSTALL_DIR..."
mkdir -p "$INSTALL_DIR"
cp -r "$DATA_DIR/." "$INSTALL_DIR/"
mkdir -p "$INSTALL_DIR/storage/Общее" "$INSTALL_DIR/storage/Вложения" \
         "$INSTALL_DIR/backups" "$INSTALL_DIR/pgdata"
chown -R "$REAL_USER":"$REAL_USER" "$INSTALL_DIR" 2>/dev/null || true
chmod -R 775 "$INSTALL_DIR"
echo "  Готово."

# [4/5] Выбор режима установки
echo ""
echo "[4/5] Выбор режима установки..."
echo ""

# Определяем наличие дисплея
HAS_DISPLAY=0
[ -n "${DISPLAY:-}" ] || [ -n "${WAYLAND_DISPLAY:-}" ] && HAS_DISPLAY=1

SETUP_MODE=""
if [ "${1:-}" = "--terminal" ] || [ "${1:-}" = "-t" ]; then
    SETUP_MODE="terminal"
elif [ "${1:-}" = "--browser" ] || [ "${1:-}" = "-b" ]; then
    SETUP_MODE="browser"
else
    echo "  Как вы хотите продолжить установку?"
    echo ""
    echo "  [1] Браузер  — откроет мастер настройки на http://ЭТОТ_СЕРВЕР:$SETUP_PORT"
    echo "                 Удобно если есть доступ к браузеру (локально или по SSH-туннелю)"
    echo "  [2] Терминал — интерактивная установка прямо в этом окне"
    echo "                 Подходит для серверов без GUI и удалённых установок"
    echo ""
    read -r -p "  Ваш выбор [1/2, по умолчанию 2]: " MODE_CHOICE
    case "${MODE_CHOICE:-2}" in
        1) SETUP_MODE="browser" ;;
        *) SETUP_MODE="terminal" ;;
    esac
fi

if [ "$SETUP_MODE" = "terminal" ]; then
    # [4/5] Терминальная установка
    echo "  Режим: терминал"
    echo ""
    export SUDO_USER="$REAL_USER"
    python3 "$INSTALL_DIR/setup.py" --terminal

    # [5/5] готово
    echo "[5/5] Установка завершена."
else
    # [4/5] Запуск HTTP-мастера
    echo "  Режим: браузер"
    echo ""

    # Убиваем зависший старый экземпляр если есть
    pkill -f "python3.*$INSTALL_DIR/setup.py" 2>/dev/null || true
    fuser -k "${SETUP_PORT}/tcp" 2>/dev/null || true
    sleep 1

    WIZARD_PID=""
    export SUDO_USER="$REAL_USER"
    if [ "$REAL_USER" != "root" ]; then
        sudo -u "$REAL_USER" env SUDO_USER="$REAL_USER" python3 "$INSTALL_DIR/setup.py" --browser &
    else
        python3 "$INSTALL_DIR/setup.py" --browser &
    fi
    WIZARD_PID=$!

    echo "  Ожидание готовности мастера настройки..."
    for i in $(seq 1 20); do
        sleep 1
        python3 -c \
            "import urllib.request; urllib.request.urlopen('http://localhost:$SETUP_PORT/api/status', timeout=1)" \
            2>/dev/null && break
    done

    # [5/5] Браузер
    echo "[5/5] Попытка открыть браузер..."
    _open_browser "$SETUP_URL" "$REAL_USER"

    # Получить внешний IP для подсказки
    EXT_IP=$(curl -s --connect-timeout 3 ifconfig.me 2>/dev/null || hostname -I 2>/dev/null | awk '{print $1}' || echo "YOUR_SERVER_IP")

    echo ""
    echo "╔══════════════════════════════════════════════════════════╗"
    echo "║         Мастер настройки запущен                         ║"
    echo "╚══════════════════════════════════════════════════════════╝"
    echo ""
    echo "  Локально:       $SETUP_URL"
    echo "  Удалённо:       http://$EXT_IP:$SETUP_PORT"
    echo ""
    echo "  Если подключаетесь по SSH, можно пробросить порт:"
    echo "    ssh -L $SETUP_PORT:localhost:$SETUP_PORT user@$EXT_IP"
    echo "  Затем открыть в браузере: $SETUP_URL"
    echo ""
    echo "  Нажмите Ctrl+C для остановки мастера настройки."
    echo ""

    [ -n "$WIZARD_PID" ] && wait $WIZARD_PID 2>/dev/null || true
fi
INSTALL_SH

chmod +x "$PKG/install.sh"

# ── Генерация install.cmd (Windows launcher) ──────────────────────────────────
echo "Генерация install.cmd..."
cat > "$PKG/install.cmd" << 'INSTALL_CMD'
@echo off
chcp 65001 >nul 2>&1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1"
if %ERRORLEVEL% neq 0 pause
INSTALL_CMD

# ── Генерация install.ps1 (Windows) ───────────────────────────────────────────
echo "Генерация install.ps1..."
# Prepend UTF-8 BOM so PowerShell 5.x reads Cyrillic correctly
printf '\xEF\xBB\xBF' > "$PKG/install.ps1"
cat >> "$PKG/install.ps1" << 'INSTALL_PS1'
# Pulse Corporate System — Windows Installer
# Usage: double-click install.cmd  OR
#        powershell -ExecutionPolicy Bypass -File install.ps1
param()
$ErrorActionPreference = "Stop"
try {
$ScriptDir  = Split-Path -Parent $MyInvocation.MyCommand.Path
$DataDir    = Join-Path $ScriptDir "pulse"
$InstallDir = Join-Path $env:LOCALAPPDATA "Pulse"
$SetupPort  = 50500
$SetupUrl   = "http://localhost:$SetupPort"
$AdminUrl   = "http://localhost:50501/admin"

Write-Host ""
Write-Host "╔══════════════════════════════════════════════════════════╗"
Write-Host "║         Pulse Corporate System — Установщик              ║"
Write-Host "╚══════════════════════════════════════════════════════════╝"
Write-Host ""

# [1/4] Python 3
Write-Host "[1/4] Проверка Python 3..."
$python = $null
foreach ($cmd in @("python","python3","py")) {
    try { $v = & $cmd --version 2>&1; if ("$v" -match "Python 3") { $python=$cmd; Write-Host "  $v"; break } } catch {}
}
if (-not $python) {
    Write-Host "  Python 3 не найден." -ForegroundColor Yellow
    Start-Process "https://www.python.org/downloads/"
    Write-Host "  Установите Python 3.9+ с опцией 'Add Python to PATH' и нажмите Enter."
    Read-Host "  [Enter]"
    foreach ($cmd in @("python","python3","py")) {
        try { $v = & $cmd --version 2>&1; if ("$v" -match "Python 3") { $python=$cmd; break } } catch {}
    }
    if (-not $python) { Write-Host "  ОШИБКА: Python не найден." -ForegroundColor Red; Read-Host; exit 1 }
}

# [2/4] Docker Desktop
Write-Host "[2/4] Проверка Docker..."
function Test-Docker { try { & docker version 2>&1|Out-Null; return ($LASTEXITCODE -eq 0) } catch { return $false } }
if (-not (Test-Docker)) {
    Write-Host "  Docker Desktop не найден или не запущен." -ForegroundColor Yellow
    Start-Process "https://www.docker.com/products/docker-desktop"
    Write-Host "  Установите Docker Desktop, запустите его (ждите иконку в трее) и нажмите Enter."
    Read-Host "  [Enter]"
    if (-not (Test-Docker)) { Write-Host "  ОШИБКА: Docker недоступен." -ForegroundColor Red; Read-Host; exit 1 }
}
Write-Host "  Docker: $(& docker version --format '{{.Server.Version}}' 2>&1)"

# [3/4] Копирование файлов
Write-Host "[3/4] Копирование файлов в $InstallDir..."
New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
Copy-Item -Path "$DataDir\*" -Destination $InstallDir -Recurse -Force
foreach ($sub in @("storage\Общее","storage\Вложения","backups","pgdata")) {
    New-Item -ItemType Directory -Force -Path (Join-Path $InstallDir $sub) | Out-Null
}
Write-Host "  Готово."

# [4/4] Мастер настройки
Write-Host "[4/4] Запуск мастера настройки..."
$SetupPy = Join-Path $InstallDir "setup.py"
if (-not (Test-Path $SetupPy)) { Write-Host "  ОШИБКА: setup.py не найден." -ForegroundColor Red; Read-Host; exit 1 }

$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName=$python; $psi.Arguments="`"$SetupPy`""
$psi.WorkingDirectory=$InstallDir
$psi.WindowStyle=[System.Diagnostics.ProcessWindowStyle]::Minimized
$psi.UseShellExecute=$true
[System.Diagnostics.Process]::Start($psi) | Out-Null

Write-Host "  Ожидание готовности мастера настройки..."
for ($i=0; $i -lt 20; $i++) {
    Start-Sleep -Seconds 1
    try { $r=Invoke-WebRequest -Uri "$SetupUrl/api/status" -UseBasicParsing -TimeoutSec 2 -EA SilentlyContinue; if($r.StatusCode -eq 200){break} } catch {}
}
Start-Process $SetupUrl

Write-Host ""
Write-Host "╔══════════════════════════════════════════════════════════╗"
Write-Host "║  Мастер настройки: $SetupUrl              ║"
Write-Host "╚══════════════════════════════════════════════════════════╝"
Write-Host ""
Write-Host "Заполните форму в браузере и нажмите «Установить»." -ForegroundColor Cyan
Write-Host "После завершения установки ярлык автоматически появится на рабочем столе." -ForegroundColor Cyan
Write-Host ""
Write-Host "Это окно можно закрыть." -ForegroundColor Gray
Read-Host "`nНажмите Enter для выхода"
} catch {
    Write-Host ""
    Write-Host "ОШИБКА: $_" -ForegroundColor Red
    Read-Host "Нажмите Enter для выхода"
    exit 1
}
INSTALL_PS1

# ── Архивирование ──────────────────────────────────────────────────────────────
echo "Создание архивов..."
cd "$DIST"

TAR_FILE="pulse-installer.tar.gz"
ZIP_FILE="pulse-installer.zip"

# tar.gz (Linux/macOS)
tar -czf "$TAR_FILE" "pulse-installer/"
echo "  Создан: $DIST/$TAR_FILE"

# zip (Windows/universal)
if command -v zip &>/dev/null; then
    zip -r -q "$ZIP_FILE" "pulse-installer/"
    echo "  Создан: $DIST/$ZIP_FILE"
else
    python3 -c "
import zipfile, os, sys
pkg = sys.argv[1]
out = sys.argv[2]
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for root, dirs, files in os.walk(pkg):
        for f in files:
            fp = os.path.join(root, f)
            z.write(fp, os.path.relpath(fp, os.path.dirname(pkg)))
print(f'  Создан: {out}')
" "pulse-installer" "$ZIP_FILE"
fi

# ── Итог ───────────────────────────────────────────────────────────────────────
echo ""
echo "╔══════════════════════════════════════════════════════════╗"
echo "║               Дистрибутив готов                          ║"
echo "╚══════════════════════════════════════════════════════════╝"
echo ""
echo "  Linux:   $DIST/$TAR_FILE"
echo "  Windows: $DIST/$ZIP_FILE"
echo ""
echo "  Для пользователей Linux:"
echo "    tar xzf pulse-installer.tar.gz"
echo "    sudo bash pulse-installer/install.sh"
echo ""
echo "  Для пользователей Windows:"
echo "    Распаковать pulse-installer.zip"
echo "    ПКМ на install.ps1 → «Запустить с помощью PowerShell»"
echo ""
SIZES=$(du -sh "$DIST/$TAR_FILE" "$DIST/$ZIP_FILE" 2>/dev/null | awk '{print $1" "$2}' || true)
echo "  Размеры архивов:"
du -sh "$DIST/$TAR_FILE" "$DIST/$ZIP_FILE" 2>/dev/null | while read size file; do
    echo "    $size  $(basename $file)"
done
echo ""
