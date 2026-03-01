# Pulse — Vue 3 Client

Клиент корпоративного портала Pulse, переписанный на **Vue 3 + Vite + Pinia**.  
Работает полностью независимо от сервера и собирается отдельно.

---

## Стек технологий

| Инструмент     | Роль                                 |
|----------------|--------------------------------------|
| **Vue 3**      | UI-фреймворк (Composition API)       |
| **Vite 5**     | Сборщик и dev-сервер                 |
| **Vue Router 4** | Навигация между страницами         |
| **Pinia**      | Хранение состояния (заменяет session.js) |
| **Node.js ≥ 18** | Среда выполнения для Vite          |

---

## Структура проекта

```
pulse-vue/
├── index.html               # Точка входа Vite
├── vite.config.js           # Конфигурация Vite (порт 50502, автооткрытие браузера)
├── package.json
└── src/
    ├── main.js              # Инициализация Vue + Pinia + Router
    ├── App.vue              # Корневой компонент (глобальные CSS-переменные)
    ├── router/
    │   └── index.js         # Маршруты + guard авторизации
    ├── stores/
    │   └── session.js       # Pinia store (замена cache/session.js)
    ├── components/
    │   └── AppSidebar.vue   # Общая боковая панель (используется на всех страницах)
    └── views/
        ├── AuthView.vue     # /auth — страница авторизации
        ├── MainView.vue     # /main — главная (dashboard)
        ├── MessengerView.vue # /messenger — мессенджер
        └── ProfileView.vue  # /profile — профиль + настройки темы
```

---

## Быстрый старт

### 1. Установить Node.js

Скачайте и установите **Node.js 18 LTS** или новее с [nodejs.org](https://nodejs.org).

Проверьте установку:
```bash
node --version   # >= 18.0.0
npm --version    # >= 9.0.0
```

### 2. Установить зависимости

```bash
cd pulse-vue
npm install
```

Это установит:
- `vue` — фреймворк
- `pinia` — стор
- `vue-router` — маршрутизатор
- `vite` + `@vitejs/plugin-vue` — сборщик (devDependency)

### 3. Запустить в режиме разработки

```bash
npm run dev
```

- Откроет браузер на `http://localhost:50502`
- Hot Module Replacement — изменения в `.vue` файлах применяются без перезагрузки
- Сервер должен работать на `http://localhost:50501`

### 4. Сборка для продакшена

```bash
npm run build
```

Результат появится в папке `dist/`. Эту папку можно раздать любым статическим сервером.

### 5. Предпросмотр продакшен-сборки

```bash
npm run preview
```

---

## Настройка VS Code

### Расширения (обязательно установить)

Откройте VS Code, нажмите `Ctrl+Shift+X` (Extensions) и установите:

| Расширение | ID | Зачем |
|---|---|---|
| **Vue - Official** | `Vue.volar` | Подсветка, автодополнение, TypeScript для `.vue` |
| **ESLint** | `dbaeumer.vscode-eslint` | Статический анализ JS |
| **Prettier** | `esbenp.prettier-vscode` | Форматирование кода |

> ⚠️ Если установлен старый `Vetur` — отключите его, он несовместим с Vue 3 + Volar.

### Команды в терминале VS Code

Откройте терминал: `Ctrl+`` ` (backtick) или **Terminal → New Terminal**

```bash
# Запустить dev-сервер
npm run dev

# Собрать
npm run build
```

### Создать задачи VS Code (опционально)

Создайте файл `.vscode/tasks.json` в папке `pulse-vue`:

```json
{
  "version": "2.0.0",
  "tasks": [
    {
      "label": "Pulse: Dev Server",
      "type": "npm",
      "script": "dev",
      "problemMatcher": [],
      "group": {
        "kind": "build",
        "isDefault": true
      }
    },
    {
      "label": "Pulse: Build",
      "type": "npm",
      "script": "build",
      "problemMatcher": []
    }
  ]
}
```

После этого запускать dev-сервер можно через `Ctrl+Shift+B`.

---

## Маршруты приложения

| URL (hash-режим) | Страница | Доступ |
|---|---|---|
| `/#/auth` | Авторизация | Публичный |
| `/#/main` | Главная (dashboard) | Требует авторизации |
| `/#/messenger` | Мессенджер | Требует авторизации |
| `/#/profile` | Профиль + настройки | Требует авторизации |

Используется `createWebHashHistory` (hash-маршрутизация) — не требует настройки сервера для redirect.

---

## API

Клиент обращается к серверу на `http://localhost:50501`:

| Метод | Endpoint | Страница |
|---|---|---|
| `POST` | `/api/v1/auth/login` | AuthView |
| `GET` | `/api/v1/profile?user_id=N` | ProfileView |
| `POST` | `/api/v1/messenger/send` | MessengerView |
| `GET` | `/api/v1/messenger/history?chat_id=N&after_message_id=N&limit=50` | MessengerView |

---

## Хранение сессии

Данные пользователя хранятся в `localStorage` с префиксом `pulse_`:

| Ключ | Тип | Описание |
|---|---|---|
| `pulse_auth_token` | string | JWT токен |
| `pulse_user_id` | number | ID сотрудника |
| `pulse_user_name` | string | ФИО |
| `pulse_theme` | `'light'` / `'dark'` | Тема интерфейса |
| `pulse_minimal` | `'true'` / `'false'` | Минималистичный режим |

---

## Сборка и раздача как статика

После `npm run build` содержимое папки `dist/` — статический сайт.  
Можно раздавать любым способом:

```bash
# Python (быстро для теста)
python3 -m http.server 8080 --directory dist

# Node.js serve
npx serve dist
```

---

## Отличия от оригинала

- **Нет дублирования кода** — сайдбар и сессия теперь общие компоненты
- **Реактивная тема** — переключение темы работает мгновенно без перезагрузки страницы
- **Защищённые маршруты** — router guard автоматически перенаправляет на `/auth`
- **Single Page Application** — переходы между страницами мгновенные, без полной перезагрузки
- **Dev-сервер с HMR** — изменения в коде применяются без перезагрузки браузера