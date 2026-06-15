#!/usr/bin/env bash
# Pulse Corporate System — обновление без пересоздания БД.
#
# Обновляет бинарник сервера, фронтенд, админ-панель и применяет идемпотентные
# SQL-миграции. Контейнер PostgreSQL и том pgdata НЕ пересоздаются — данные
# (сотрудники, сообщения, письма, чаты, файлы, задачи) сохраняются.
#
# Запуск (на сервере, root):
#   sudo bash /opt/pulse/update.sh [путь_к_пакету.tar.gz]
# Если путь не указан — берётся новейший /opt/pulse/updates/pulse-update-*.tar.gz
#
# Пакет (см. build_update.sh) содержит:
#   VERSION  bin/server  bin/public/  admin/  sql/(+migrations/)  [update.sh]
set -euo pipefail

INSTALL_DIR="${PULSE_INSTALL_DIR:-/opt/pulse}"
UPDATES_DIR="$INSTALL_DIR/updates"
WEBROOT="${PULSE_WEBROOT:-/var/www/pulse}"   # host-nginx статика (если используется)
COMPOSE_FILE="$INSTALL_DIR/docker-compose.yml"
POSTGRES_CONTAINER="pulse_postgres"
SERVER_CONTAINER="pulse_server"
HTTP_PORT="$(python3 -c "import json;print(json.load(open('$INSTALL_DIR/web_config.json')).get('port',50501))" 2>/dev/null || echo 50501)"

log() { echo "[update] $*"; }
die() { echo "[update][ОШИБКА] $*" >&2; exit 1; }

# ── 0. Предусловия ──────────────────────────────────────────────────────────────
[ "$(id -u)" -eq 0 ] || die "Требуются права root (sudo)."
command -v docker >/dev/null 2>&1 || die "docker не найден."

# Определяем команду docker compose (v2 plugin или v1 standalone)
if docker compose version >/dev/null 2>&1; then
    DC=(docker compose)
elif command -v docker-compose >/dev/null 2>&1; then
    DC=(docker-compose)
else
    die "docker compose не найден."
fi

# ── 1. Находим пакет обновления ─────────────────────────────────────────────────
PKG="${1:-}"
if [ -z "$PKG" ]; then
    PKG="$(ls -t "$UPDATES_DIR"/pulse-update-*.tar.gz 2>/dev/null | head -1 || true)"
fi
[ -n "$PKG" ] && [ -f "$PKG" ] || die "Пакет обновления не найден. Положите pulse-update-*.tar.gz в $UPDATES_DIR или укажите путь аргументом."
log "Пакет: $PKG"

# ── 2. Распаковка во временный каталог ──────────────────────────────────────────
STAGE="$(mktemp -d "$INSTALL_DIR/.update_stage.XXXXXX")"
cleanup() { rm -rf "$STAGE"; }
trap cleanup EXIT
log "Распаковка..."
tar -xzf "$PKG" -C "$STAGE"
# Пакет может быть с верхним каталогом pulse-update-<ver>/ — находим корень
SRC="$STAGE"
if [ ! -e "$STAGE/bin/server" ]; then
    inner="$(find "$STAGE" -maxdepth 2 -name server -path '*/bin/server' | head -1 || true)"
    [ -n "$inner" ] || die "В пакете не найден bin/server."
    SRC="$(dirname "$(dirname "$inner")")"
fi
NEW_VERSION="$(cat "$SRC/VERSION" 2>/dev/null | tr -d '[:space:]' || echo unknown)"
OLD_VERSION="$(cat "$INSTALL_DIR/VERSION" 2>/dev/null | tr -d '[:space:]' || echo unknown)"
log "Версия: $OLD_VERSION -> $NEW_VERSION"

# ── 3. Параметры БД ──────────────────────────────────────────────────────────────
DB_USER="$(python3 -c "import json;print(json.load(open('$INSTALL_DIR/db_config.json')).get('user','pulse'))" 2>/dev/null || echo pulse)"
DB_NAME="$(python3 -c "import json;print(json.load(open('$INSTALL_DIR/db_config.json')).get('dbname','corporate_system'))" 2>/dev/null || echo corporate_system)"

# ── 4. Страховочный бэкап БД ─────────────────────────────────────────────────────
if docker ps --format '{{.Names}}' | grep -qx "$POSTGRES_CONTAINER"; then
    mkdir -p "$INSTALL_DIR/backups"
    BK="$INSTALL_DIR/backups/pre_update_${OLD_VERSION}_$(date +%Y%m%d_%H%M%S).sql"
    log "Бэкап БД перед обновлением -> $BK"
    if docker exec "$POSTGRES_CONTAINER" pg_dump -U "$DB_USER" -d "$DB_NAME" --clean > "$BK" 2>/dev/null; then
        log "Бэкап создан ($(du -h "$BK" | cut -f1))."
    else
        log "ВНИМАНИЕ: бэкап не создан (продолжаем)."
        rm -f "$BK"
    fi
else
    log "ВНИМАНИЕ: контейнер $POSTGRES_CONTAINER не запущен — бэкап пропущен."
fi

# ── 5. Замена артефактов ─────────────────────────────────────────────────────────
log "Обновление файлов в $INSTALL_DIR..."
install -m 755 "$SRC/bin/server" "$INSTALL_DIR/bin/server"

if [ -d "$SRC/bin/public" ]; then
    rm -rf "$INSTALL_DIR/bin/public"
    mkdir -p "$INSTALL_DIR/bin/public"
    cp -r "$SRC/bin/public/." "$INSTALL_DIR/bin/public/"
fi
if [ -d "$SRC/admin" ]; then
    mkdir -p "$INSTALL_DIR/admin"
    cp -r "$SRC/admin/." "$INSTALL_DIR/admin/"
fi
if [ -d "$SRC/sql" ]; then
    mkdir -p "$INSTALL_DIR/sql"
    cp -r "$SRC/sql/." "$INSTALL_DIR/sql/"
fi
# CRM-коннектор: обновляем код, но НЕ трогаем crm_config.json (там провайдер/секреты)
if [ -f "$SRC/crm_connector.py" ]; then
    cp "$SRC/crm_connector.py" "$INSTALL_DIR/crm_connector.py"
    [ -f "$INSTALL_DIR/crm_config.json" ] || { [ -f "$SRC/crm_config.json" ] && cp "$SRC/crm_config.json" "$INSTALL_DIR/crm_config.json"; }
fi

# ── 6. Применение идемпотентных миграций ─────────────────────────────────────────
MIGR_DIR="$SRC/sql/migrations"
if [ -d "$MIGR_DIR" ] && compgen -G "$MIGR_DIR/*.sql" >/dev/null; then
    if docker ps --format '{{.Names}}' | grep -qx "$POSTGRES_CONTAINER"; then
        log "Применение миграций..."
        for m in $(ls -1 "$MIGR_DIR"/*.sql | sort); do
            log "  -> $(basename "$m")"
            docker exec -i "$POSTGRES_CONTAINER" \
                psql -U "$DB_USER" -d "$DB_NAME" -v ON_ERROR_STOP=1 -q < "$m" \
                || die "Миграция $(basename "$m") завершилась с ошибкой."
        done
        log "Миграции применены."
    else
        log "ВНИМАНИЕ: postgres не запущен — миграции пропущены."
    fi
else
    log "Миграции отсутствуют в пакете — пропуск."
fi

# ── 7. Пересборка образа и перезапуск ТОЛЬКО сервера ─────────────────────────────
log "Пересборка образа pulse-server..."
if [ -f "$COMPOSE_FILE" ]; then
    "${DC[@]}" -f "$COMPOSE_FILE" build server
    log "Перезапуск контейнера server (postgres не трогаем)..."
    "${DC[@]}" -f "$COMPOSE_FILE" up -d --no-deps server
else
    # запасной путь без compose
    docker build -t pulse-server:latest -f "$INSTALL_DIR/Dockerfile.server" "$INSTALL_DIR"
    docker stop "$SERVER_CONTAINER" 2>/dev/null || true
    docker rm "$SERVER_CONTAINER" 2>/dev/null || true
    die "docker-compose.yml не найден — образ пересобран, перезапустите сервер вручную."
fi

# ── 7b. Перезапуск хостовых сервисов (если установлены через systemd) ────────────
if command -v systemctl >/dev/null 2>&1; then
    for svc in pulse-crm pulse-manage; do
        if systemctl list-unit-files 2>/dev/null | grep -q "^${svc}.service"; then
            log "Перезапуск ${svc}..."
            systemctl restart "$svc" 2>/dev/null || true
        fi
    done
fi

# ── 8. Деплой фронтенда в host-nginx (если используется) ─────────────────────────
if [ -d "$WEBROOT" ] && [ -d "$SRC/bin/public" ]; then
    log "Обновление статики в $WEBROOT..."
    cp -r "$SRC/bin/public/." "$WEBROOT/"
    # Права: nginx (www-data) должен читать. Чинит и типовую проблему 0500/root.
    chown -R www-data:www-data "$WEBROOT" 2>/dev/null || true
    find "$WEBROOT" -type d -exec chmod 755 {} \;
    find "$WEBROOT" -type f -exec chmod 644 {} \;
    log "Статика обновлена, права выставлены."
fi

# ── 9. Фиксация версии ───────────────────────────────────────────────────────────
echo "$NEW_VERSION" > "$INSTALL_DIR/VERSION"

# ── 10. Health-check ─────────────────────────────────────────────────────────────
log "Проверка готовности сервера на порту $HTTP_PORT..."
OK=0
for i in $(seq 1 30); do
    if curl -fsS -o /dev/null "http://127.0.0.1:$HTTP_PORT/" 2>/dev/null; then OK=1; break; fi
    sleep 1
done
if [ "$OK" -eq 1 ]; then
    log "Сервер отвечает. Обновление до $NEW_VERSION завершено успешно."
else
    log "ВНИМАНИЕ: сервер не ответил за 30с. Проверьте: docker logs $SERVER_CONTAINER"
fi

# ── 11. Самообновление скрипта (последним действием — безопасно) ─────────────────
if [ -f "$SRC/update.sh" ]; then
    cp "$SRC/update.sh" "$INSTALL_DIR/update.sh" 2>/dev/null || true
fi
exit 0
