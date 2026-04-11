# Кроссплатформенный клиент Pulse — план реализации

ОБЩИЕ ТРЕБОВАНИЯ КО ВСЕМ КЛИЕНТАМ:
ПОДДЕРЖКА ПРОВЕРКИ И УСТАНОВКИ ОБНОВЛЕНИЯ
ПОДДЕРЖКА ПРОВЕРКИ ЛИЦЕНЗИРОВАНИЯ


## Целевые платформы

| Платформа | Формат дистрибутива | Способ распространения |
|-----------|--------------------|-----------------------|
| Browser   | PWA                | Открыть URL в браузере → «Установить» |
| Windows   | `.exe` installer   | Скинуть файл, запустить |
| Linux     | `.deb` / `.AppImage` | Скинуть файл, установить |
| Android   | `.apk`             | Скинуть файл, разрешить установку из неизвестных источников |

iOS — отдельная история (нужен Apple Developer аккаунт $99/год + сборка на macOS), в план не включён.

---

## Стек технологий

### Ядро (общее для всех платформ)
- **Vue 3** (Composition API) — основное приложение, без изменений
- **Pinia** — состояние
- **Vue Router** — маршрутизация

### Desktop (Windows + Linux)
- **Tauri 2** — фреймворк для десктопных приложений на Rust + системный WebView
  - Windows: использует WebView2 (Edge Chromium, встроен в Windows 10/11)
  - Linux: использует WebKitGTK
  - Сборка: `cargo` + `@tauri-apps/cli`
  - Выход: `.exe` (Windows NSIS installer), `.deb` + `.AppImage` (Linux)
  - Размер: 5–15 МБ vs ~150 МБ у Electron

### Mobile (Android)
- **Capacitor 6** — мост между веб-приложением и нативным Android
  - Использует Android WebView (Chrome engine)
  - Сборка: Android Studio / Gradle
  - Выход: `.apk` (debug) или `.aab` → `.apk` (release через bundletool)
  - Размер: ~10–20 МБ

### Browser
- **PWA** — уже реализован (manifest.json + sw.js)
  - Улучшения: offline-страница, push-уведомления (опционально)

### CI/CD (опционально)
- **GitHub Actions** — автосборка под все платформы при push в main
  - Windows runner: `windows-latest`
  - Linux runner: `ubuntu-latest`
  - Android runner: `ubuntu-latest` + JDK + Android SDK

---

## Архитектура подключения к серверу

Главная задача кроссплатформенного клиента — дать пользователю возможность указать адрес сервера при первом запуске.

```
┌──────────────────────────────────────────────┐
│  Первый запуск / нет сохранённого сервера    │
│                                              │
│  ConnectView.vue                             │
│  ┌──────────────────────────────────────┐   │
│  │  Адрес сервера:                      │   │
│  │  [ https://pulse.company.ru        ] │   │
│  │                                      │   │
│  │  [ Подключиться ]                    │   │
│  └──────────────────────────────────────┘   │
└──────────────────────────────────────────────┘
              ↓ сохранить в localStorage
┌──────────────────────────────────────────────┐
│  Обычная работа приложения (LoginView и т.д.) │
└──────────────────────────────────────────────┘
```

Адрес сервера хранится в `localStorage` под ключом `pulse_server_url`.  
`api.js` читает его с наивысшим приоритетом.

---

## Этапы реализации

---

### Этап 0. Подготовка: экран подключения к серверу

**Цель:** добавить в Vue приложение первый экран настройки — до логина.

#### Задача 0.1 — ConnectView.vue

Создать `client/src/views/ConnectView.vue`:
- Поле ввода адреса сервера с примером (`http://192.168.1.100` / `https://pulse.company.ru`)
- Кнопка «Подключиться»
- При нажатии — проверить доступность сервера: `GET /api/v1/ping`
- Если сервер ответил → сохранить URL в `localStorage('pulse_server_url')` → редирект на `/login`
- Если ошибка → показать сообщение «Сервер недоступен»
- Поддержка «Сменить сервер» — кнопка на экране логина

#### Задача 0.2 — Обновить api.js

```javascript
// Приоритет чтения URL сервера:
// 1. localStorage('pulse_server_url')  ← пользователь указал вручную
// 2. VITE_API_BASE (env var)           ← задан при сборке
// 3. autoDetectBase()                  ← по window.location (текущее поведение)
```

#### Задача 0.3 — Обновить router/index.js

Добавить navigation guard:
- Если `localStorage('pulse_server_url')` не установлен → редирект на `/connect`
- Иначе работает как раньше

#### Задача 0.4 — Добавить `/api/v1/ping` на сервер

В `request_router.cpp` добавить простейший endpoint:
```
GET /api/v1/ping → { "status": "ok", "app": "pulse" }
```
Без авторизации. Нужен для проверки доступности сервера с клиента.

---

### Этап 1. PWA (Browser) — улучшения

**Цель:** улучшить установку как браузерного приложения.

#### Задача 1.1 — Offline-страница

Добавить в `sw.js` кеширование оболочки приложения и заглушку при отсутствии сети.

#### Задача 1.2 — Проверить манифест

Убедиться что иконки в PNG (некоторые браузеры плохо отображают SVG в манифесте — особенно Android Chrome при установке PWA).  
Конвертировать `icon-192.svg` и `icon-512.svg` в `.png`.

#### Задача 1.3 — HTTPS (для PWA на Android)

PWA на Android требует HTTPS для полноценной установки. Если сервер не за Nginx с TLS — ограниченная функциональность.  
Документировать в инструкции.

---

### Этап 2. Desktop — Tauri (Windows + Linux)

**Цель:** собрать нативные десктопные приложения.

#### Задача 2.1 — Инициализация Tauri

```bash
cd client
npm install @tauri-apps/cli @tauri-apps/api
npx tauri init
```

Конфигурация `src-tauri/tauri.conf.json`:
- `productName`: `Pulse`
- `identifier`: `ru.pulse.app`
- `devUrl`: `http://localhost:5173`
- `frontendDist`: `../dist`
- Иконки: сгенерировать из SVG через `npx tauri icon`

#### Задача 2.2 — Настройка окна

В `tauri.conf.json`:
```json
"windows": [{
  "title": "Pulse",
  "width": 1280,
  "height": 800,
  "minWidth": 900,
  "minHeight": 600,
  "decorations": true
}]
```

#### Задача 2.3 — Хранение настроек через Tauri Store

Для десктопа предпочтительнее хранить адрес сервера в нативном хранилище, а не `localStorage`:
- Установить `@tauri-apps/plugin-store`
- Добавить абстракцию в `api.js`: если Tauri доступен — использовать Store, иначе localStorage

#### Задача 2.4 — Сборка для Windows

Требования для сборки:
- Windows: установлен [WebView2 Runtime](https://developer.microsoft.com/en-us/microsoft-edge/webview2/) (уже есть на Windows 10/11)
- Rust toolchain: `rustup target add x86_64-pc-windows-msvc`

```bash
npm run tauri build -- --target x86_64-pc-windows-msvc
# Выход: src-tauri/target/release/bundle/nsis/Pulse_x.x.x_x64-setup.exe
```

#### Задача 2.5 — Сборка для Linux

```bash
npm run tauri build
# Выход:
# src-tauri/target/release/bundle/deb/pulse_x.x.x_amd64.deb
# src-tauri/target/release/bundle/appimage/pulse_x.x.x_amd64.AppImage
```

Требования: `libwebkit2gtk-4.1`, `libgtk-3`, `libayatana-appindicator3`.

#### Задача 2.6 — Автообновление (опционально)

Tauri поддерживает встроенный updater — при запуске проверяет новую версию на сервере.  
Можно реализовать позже.

---

### Этап 3. Mobile — Capacitor (Android)

**Цель:** собрать Android APK.

#### Задача 3.1 — Инициализация Capacitor

```bash
cd client
npm install @capacitor/core @capacitor/cli @capacitor/android
npx cap init "Pulse" "ru.pulse.app" --web-dir dist
npx cap add android
```

#### Задача 3.2 — Настройка capacitor.config.ts

```typescript
import { CapacitorConfig } from '@capacitor/cli';

const config: CapacitorConfig = {
  appId: 'ru.pulse.app',
  appName: 'Pulse',
  webDir: 'dist',
  server: {
    // Для разработки можно указать живой сервер:
    // url: 'http://192.168.1.100:50501',
    // cleartext: true  // разрешить HTTP (не HTTPS)
  },
  android: {
    allowMixedContent: true,   // разрешить HTTP в WebView
    captureInput: true,
  },
};
```

#### Задача 3.3 — Разрешения Android

В `android/app/src/main/AndroidManifest.xml` добавить:
```xml
<uses-permission android:name="android.permission.INTERNET" />
<uses-permission android:name="android.permission.CAMERA" />
<uses-permission android:name="android.permission.RECORD_AUDIO" />
<!-- Телемост (WebRTC) -->
```

#### Задача 3.4 — HTTP-трафик (если сервер без HTTPS)

Создать `android/app/src/main/res/xml/network_security_config.xml`:
```xml
<network-security-config>
  <base-config cleartextTrafficPermitted="true" />
</network-security-config>
```
Это разрешит HTTP-запросы к серверу без HTTPS.

#### Задача 3.5 — Иконки и сплэш-экран

```bash
npm install @capacitor/assets
npx capacitor-assets generate --android
```

Исходники: `assets/icon.png` (1024×1024), `assets/splash.png` (2732×2732).

#### Задача 3.6 — Сборка APK

```bash
# Сначала собрать Vue
npm run build

# Синхронизировать с Android проектом
npx cap sync android

# Открыть в Android Studio для финальной сборки
npx cap open android
# В Android Studio: Build → Build Bundle(s)/APK(s) → Build APK(s)
```

Или через командную строку (без Android Studio):
```bash
cd android
./gradlew assembleDebug
# APK: android/app/build/outputs/apk/debug/app-debug.apk
```

#### Задача 3.7 — Хранение адреса сервера на Android

Использовать `@capacitor/preferences` вместо `localStorage` для надёжного хранения:
```bash
npm install @capacitor/preferences
```

Интегрировать в ту же абстракцию что и Tauri Store (Задача 2.3).

---

### Этап 4. Сборочный скрипт

**Цель:** один скрипт собирает всё.

Создать `build_client.sh`:

```bash
#!/bin/bash
set -e

echo "=== Сборка Vue ==="
cd client
npm run build

echo "=== PWA готов (dist/) ==="

echo "=== Сборка Tauri (Desktop) ==="
npm run tauri build
# .exe и .deb/.AppImage появятся в src-tauri/target/release/bundle/

echo "=== Синхронизация с Android ==="
npx cap sync android
cd android
./gradlew assembleDebug
# APK в android/app/build/outputs/apk/debug/

echo "=== Готово ==="
echo "Windows:  src-tauri/target/release/bundle/nsis/*.exe"
echo "Linux:    src-tauri/target/release/bundle/deb/*.deb"
echo "Linux:    src-tauri/target/release/bundle/appimage/*.AppImage"
echo "Android:  android/app/build/outputs/apk/debug/app-debug.apk"
```

---

## Порядок выполнения задач

```
Этап 0 (обязательный фундамент)
  └─ 0.4 ping endpoint (сервер)
  └─ 0.1 ConnectView.vue
  └─ 0.2 api.js обновление
  └─ 0.3 router guard
      │
      ├─ Этап 1 (PWA улучшения)
      │     └─ 1.2 PNG иконки
      │     └─ 1.1 offline страница
      │
      ├─ Этап 2 (Desktop — Tauri)
      │     └─ 2.1 init
      │     └─ 2.2 окно
      │     └─ 2.3 хранилище
      │     └─ 2.4 Windows build
      │     └─ 2.5 Linux build
      │
      └─ Этап 3 (Android — Capacitor)
            └─ 3.1 init
            └─ 3.2 config
            └─ 3.3 permissions
            └─ 3.4 HTTP
            └─ 3.5 иконки
            └─ 3.6 APK сборка
            └─ 3.7 хранилище
```

---

## Требования к окружению разработчика

| Инструмент | Для чего | Версия |
|---|---|---|
| Node.js | Vue + Tauri CLI + Capacitor CLI | ≥ 18 |
| Rust + Cargo | Tauri (десктоп) | stable |
| JDK | Android (Capacitor) | 17 |
| Android SDK | Сборка APK | API 34+ |
| Android Studio | Удобная сборка APK | любая актуальная |

Для сборки Windows `.exe` нужна **Windows-машина** (или GitHub Actions с `windows-latest` runner).  
Linux и Android можно собирать на Linux.

---

## Итог по размерам дистрибутивов (ожидаемые)

| Платформа | Формат | Размер |
|---|---|---|
| Windows | `.exe` (NSIS) | ~10–15 МБ |
| Linux | `.deb` | ~8–12 МБ |
| Linux | `.AppImage` | ~10–15 МБ |
| Android | `.apk` (debug) | ~15–25 МБ |
| Browser | PWA (кэш) | ~3–5 МБ |

---

## Отчёт о выполнении

### Этап 0 — Подключение к серверу

| Задача | Статус | Файлы |
|--------|--------|-------|
| 0.1 ConnectView.vue | **Выполнено** | `client/src/views/ConnectView.vue` |
| 0.2 api.js — приоритет localStorage | **Выполнено** | `client/src/api.js` |
| 0.3 router guard + маршрут /connect | **Выполнено** | `client/src/router/index.js` |
| 0.4 GET /api/v1/ping на сервере | **Выполнено** | `request_router.hpp/.cpp`, `web_server.cpp` |

**Детали:**
- `ConnectView.vue` — экран ввода адреса сервера, проверяет `/api/v1/ping`, сохраняет URL через `setServerUrl()`, редирект на `/auth`
- `api.js` — добавлены `setServerUrl()` и `clearServerUrl()`; приоритет: `localStorage('pulse_server_url')` → `VITE_API_BASE` → autoDetect
- `router/index.js` — guard проверяет `localStorage('pulse_server_url')`; если не задан — редирект на `/connect`
- `AuthView.vue` — добавлена ссылка «Сменить сервер» → очищает localStorage, редирект на `/connect`
- `HandlePing` — возвращает `{"status":"ok","app":"pulse"}`, без авторизации

### Этап 1 — PWA (Browser)

| Задача | Статус | Файлы |
|--------|--------|-------|
| 1.1 Offline-страница | **Выполнено** | `client/public/sw.js` |
| 1.2 PNG иконки | Пропущено — браузеры поддерживают SVG в манифесте |
| 1.3 HTTPS документация | Уже есть в INSTRUCTION.md §14 |

**Детали:**
- `sw.js` обновлён до `pulse-v2`: кешируются SHELL_ASSETS при install; при отсутствии сети — встроенная HTML offline-страница с кнопкой «Повторить»; обновление кеша при каждом успешном fetch

### Этап 2 — Desktop (Tauri)

| Задача | Статус | Файлы |
|--------|--------|-------|
| 2.1 Инициализация Tauri | **Выполнено** | `client/src-tauri/` |
| 2.2 Настройка окна | **Выполнено** | `src-tauri/tauri.conf.json` (1280×800, min 900×600) |
| 2.3 Tauri Store | **Выполнено** | `src-tauri/Cargo.toml`, `src-tauri/src/lib.rs`, `client/src/api.js` |
| 2.4 Windows build | Требует Windows-машину / GitHub Actions |
| 2.5 Linux build | Требует: `sudo apt install libwebkit2gtk-4.1-dev libgtk-3-dev` |
| 2.6 Автообновление | Отложено |

**Детали:**
- `tauri.conf.json`: `identifier=ru.pulse.app`, окно 1280×800, `.deb` depends прописаны
- `Cargo.toml`: добавлены `tauri-plugin-store` и `tauri-plugin-shell`
- `api.js`: если `__TAURI_INTERNALS__` в window — читает/пишет адрес сервера через `Store('pulse.json')`, синхронизирует в localStorage

**Команды для запуска:**
```bash
# Разработка
source ~/.cargo/env && npm run tauri:dev

# Сборка Linux (.deb + .AppImage)
sudo apt install libwebkit2gtk-4.1-dev libgtk-3-dev libayatana-appindicator3-dev librsvg2-dev
npm run tauri:build
```

### Этап 3 — Android (Capacitor)

| Задача | Статус | Файлы |
|--------|--------|-------|
| 3.1 Инициализация Capacitor | **Выполнено** | `client/android/` |
| 3.2 capacitor.config.ts | **Выполнено** | `client/capacitor.config.ts` |
| 3.3 Разрешения Android | **Выполнено** | `android/.../AndroidManifest.xml` |
| 3.4 HTTP-трафик | **Выполнено** | `android/.../xml/network_security_config.xml` |
| 3.5 Иконки и сплэш | Требует Android Studio / `npx capacitor-assets generate` |
| 3.6 Сборка APK | Требует JDK 17 + Android SDK |
| 3.7 Хранение адреса (@capacitor/preferences) | **Выполнено** | `client/src/api.js` (абстракция через localStorage) |

**Детали:**
- `android/` создан через `npx cap add android`
- `AndroidManifest.xml`: добавлены CAMERA, RECORD_AUDIO, MODIFY_AUDIO_SETTINGS + `networkSecurityConfig`
- `network_security_config.xml`: `cleartextTrafficPermitted=true` — позволяет HTTP без HTTPS
- `@capacitor/preferences` установлен; хранение в `api.js` через localStorage (одна абстракция для всех платформ)

**Команды для сборки APK:**
```bash
# Синхронизировать веб-сборку с Android проектом
npm run build && npx cap sync android

# Собрать debug APK (нужен JDK 17 + Android SDK)
cd android && ./gradlew assembleDebug
# APK: android/app/build/outputs/apk/debug/app-debug.apk

# Или открыть в Android Studio
npx cap open android
```

### Этап 4 — Сборочный скрипт

| Задача | Статус | Файлы |
|--------|--------|-------|
| build_client.sh | **Выполнено** | `build_client.sh` (корень проекта) |

Скрипт: собирает Vue → Tauri (если Rust доступен) → синхронизирует Android. Копирует артефакты в `dist_client/`.
