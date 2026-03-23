#!/bin/bash
# Pulse Server — stop script (installed layout: /opt/pulse)

INSTALL_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

pkill -f "${INSTALL_DIR}/bin/server" 2>/dev/null || true

if [ -f "${INSTALL_DIR}/docker-compose.yml" ]; then
    docker compose -f "${INSTALL_DIR}/docker-compose.yml" down \
        || docker-compose -f "${INSTALL_DIR}/docker-compose.yml" down
fi

echo "[Pulse] Остановлен."
