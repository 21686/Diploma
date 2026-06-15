#!/usr/bin/env bash
# Собирает пакет обновления dist/pulse-update-<версия>.tar.gz
#
# Пакет применяется на сервере через update.sh и НЕ пересоздаёт БД:
# обновляются только бинарник сервера, фронтенд, админ-панель и
# применяются идемпотентные миграции из sql/migrations/.
#
# Запуск (на машине сборки, после cmake build и npm run build):
#   bash build_update.sh [версия]
# Версия по умолчанию берётся из файла VERSION в корне репозитория,
# иначе — из текущей даты (YYYY.MM.DD-HHMM).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DIST="$ROOT/dist"

VERSION="${1:-}"
if [ -z "$VERSION" ]; then
    if [ -f "$ROOT/VERSION" ]; then
        VERSION="$(tr -d '[:space:]' < "$ROOT/VERSION")"
    else
        VERSION="$(date +%Y.%m.%d-%H%M)"
    fi
fi

PKG="$DIST/pulse-update-$VERSION"
echo "╔══════════════════════════════════════════════════════════╗"
echo "║   Pulse — сборка пакета обновления (без сброса БД)        ║"
echo "╚══════════════════════════════════════════════════════════╝"
echo "  Версия: $VERSION"
echo ""

rm -rf "$PKG"
mkdir -p "$PKG/bin/public" "$PKG/admin" "$PKG/sql/migrations"

# ── Бинарник сервера ────────────────────────────────────────────────────────────
[ -f "$ROOT/build/bin/server" ] || { echo "ОШИБКА: build/bin/server не найден. Соберите: cmake --build build"; exit 1; }
cp "$ROOT/build/bin/server" "$PKG/bin/server"
chmod 755 "$PKG/bin/server"
strip "$PKG/bin/server" 2>/dev/null || true

# ── Фронтенд (Vue) ──────────────────────────────────────────────────────────────
if [ -d "$ROOT/build/bin/public" ]; then
    cp -r "$ROOT/build/bin/public/." "$PKG/bin/public/"
elif [ -d "$ROOT/client/dist" ]; then
    cp -r "$ROOT/client/dist/." "$PKG/bin/public/"
else
    echo "ОШИБКА: фронтенд не найден. Соберите: cd client && npm run build"; exit 1
fi

# ── Админ-панель ────────────────────────────────────────────────────────────────
cp -r "$ROOT/server/admin/." "$PKG/admin/"

# ── SQL: схемы + миграции ───────────────────────────────────────────────────────
for f in "$ROOT"/sql/*.sql; do
    [ -e "$f" ] && cp "$f" "$PKG/sql/"
done
if [ -d "$ROOT/sql/migrations" ]; then
    # только .sql, README и прочее не тащим
    shopt -s nullglob
    for m in "$ROOT"/sql/migrations/*.sql; do cp "$m" "$PKG/sql/migrations/"; done
    shopt -u nullglob
fi

# ── CRM-коннектор (read-only) ───────────────────────────────────────────────────
cp "$ROOT/packaging/crm_connector.py" "$PKG/crm_connector.py"

# ── update.sh (для самообновления применятеля) ──────────────────────────────────
cp "$ROOT/packaging/update.sh" "$PKG/update.sh"
chmod 755 "$PKG/update.sh"

# ── VERSION ─────────────────────────────────────────────────────────────────────
echo "$VERSION" > "$PKG/VERSION"

# ── Архив ───────────────────────────────────────────────────────────────────────
cd "$DIST"
TAR="pulse-update-$VERSION.tar.gz"
tar -czf "$TAR" "pulse-update-$VERSION/"
rm -rf "$PKG"

echo ""
echo "  Готово: $DIST/$TAR ($(du -h "$DIST/$TAR" | cut -f1))"
echo ""
echo "  Применение на сервере:"
echo "    scp $DIST/$TAR root@<SERVER_IP>:/opt/pulse/updates/"
echo "    ssh root@<SERVER_IP> 'sudo bash /opt/pulse/update.sh'"
echo "  либо кнопкой «Применить обновление» в панели администратора."
echo ""
