#!/bin/bash
# Pulse client build script
# Builds all platform distributions: PWA, Desktop (Tauri), Android (Capacitor)
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CLIENT_DIR="$SCRIPT_DIR/client"
DIST_OUT="$SCRIPT_DIR/dist_client"

mkdir -p "$DIST_OUT"

# Load Rust environment if available
if [ -f "$HOME/.cargo/env" ]; then
    source "$HOME/.cargo/env"
fi

cd "$CLIENT_DIR"

echo ""
echo "=== [1/4] Сборка Vue (PWA) ==="
npm run build
echo "PWA готов: client/dist/"

echo ""
echo "=== [2/4] Сборка Desktop (Tauri) ==="
if command -v cargo &>/dev/null; then
    npm run tauri:build
    echo "Desktop артефакты:"
    find src-tauri/target/release/bundle -name "*.exe" -o -name "*.deb" -o -name "*.AppImage" 2>/dev/null | while read f; do
        cp "$f" "$DIST_OUT/"
        echo "  → $f"
    done
else
    echo "  [пропущено] Rust/Cargo не установлен. Установите: https://rustup.rs"
fi

echo ""
echo "=== [3/4] Синхронизация Android (Capacitor) ==="
if command -v npx &>/dev/null; then
    npx cap sync android
    echo "Android проект синхронизирован."
    echo ""
    echo "  Для сборки APK выполните одно из:"
    echo "  a) cd client/android && ./gradlew assembleDebug"
    echo "     APK: android/app/build/outputs/apk/debug/app-debug.apk"
    echo "  b) npx cap open android  (откроет Android Studio)"
else
    echo "  [пропущено] npx не найден"
fi

echo ""
echo "=== [4/4] Результаты ==="
echo "  PWA:     client/dist/            (разместить на сервере или установить из браузера)"
echo "  Windows: dist_client/*.exe        (NSIS installer)"
echo "  Linux:   dist_client/*.deb        (Debian package)"
echo "  Linux:   dist_client/*.AppImage   (portable)"
echo "  Android: client/android/app/build/outputs/apk/debug/app-debug.apk"
echo ""
echo "Сборка завершена."
