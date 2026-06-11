# Pulse — Vue 3 Client

Клиент корпоративного портала Pulse на **Vue 3 + Vite + Pinia**.
Работает как Single Page Application, собирается независимо от сервера.

---

## Стек технологий

| Инструмент       | Роль                                            |
|------------------|-------------------------------------------------|
| **Vue 3**        | UI-фреймворк (Composition API)                  |
| **Vite 5**       | Сборщик и dev-сервер                            |
| **Vue Router 4** | Навигация между страницами (hash-режим)         |
| **Pinia**        | Хранение сессии пользователя                    |
| **Node.js ≥ 18** | Среда выполнения для Vite                       |

---

## Структура проекта

```
client/
├── index.html               # Точка входа Vite
├── vite.config.js           # Конфигурация Vite (порт 8000, alias @→src)
├── package.json
├── .env.local               # VITE_API_BASE (опционально)
└── src/
    ├── main.js              # Инициализация Vue + Pinia + Router
    ├── App.vue              # Корневой компонент (CSS-переменные темы)
    ├── api.js               # API_BASE с авто-определением URL сервера
    ├── router/
    │   └── index.js         # Маршруты + guard авторизации
    ├── stores/
    │   └── session.js       # Pinia store — сессия пользователя
    ├── components/
    │   └── AppSidebar.vue   # Боковая панель навигации (все авторизованные страницы)
    └── views/
        ├── AuthView.vue      # /auth — авторизация
        ├── MainView.vue      # /main — главная (dashboard)
        ├── MessengerView.vue # /messenger — корпоративный мессенджер
        ├── MailView.vue      # /mail — почтовый клиент
        ├── FileView.vue      # /files — файловый менеджер
        ├── BoardView.vue     # /boards — канбан-доски задач
        ├── CalendarView.vue  # /calendar — календарь событий
        ├── TelemostView.vue  # /telemost — видеозвонки (заглушка)
        └── ProfileView.vue   # /profile — профиль и настройки
```

---

## Быстрый старт

### 1. Установить Node.js

Скачайте и установите **Node.js 18 LTS** или новее с [nodejs.org](https://nodejs.org).

```bash
node --version   # >= 18.0.0
npm --version    # >= 9.0.0
```

### 2. Установить зависимости

```bash
cd client
npm install
```

### 3. Запустить в режиме разработки

```bash
npm run dev
```

- Откроет браузер на `http://localhost:8000`
- Hot Module Replacement — изменения в `.vue` применяются без перезагрузки
- Сервер должен работать на `http://localhost:50501`

### 4. Сборка для продакшена

```bash
npm run build
```

Результат — в папке `dist/`. Раздаётся любым статическим сервером.

### 5. Предпросмотр продакшен-сборки

```bash
npm run preview
```

---

## Маршруты приложения

| URL              | Компонент          | Авторизация | Назначение               |
|------------------|--------------------|-------------|--------------------------|
| `/`              | redirect           | —           | Редирект → `/auth`       |
| `/#/auth`        | AuthView.vue       | Публичный   | Вход в систему           |
| `/#/main`        | MainView.vue       | Требуется   | Главная / дашборд        |
| `/#/messenger`   | MessengerView.vue  | Требуется   | Корпоративный чат        |
| `/#/mail`        | MailView.vue       | Требуется   | Почтовый клиент          |
| `/#/files`       | FileView.vue       | Требуется   | Файловый менеджер        |
| `/#/boards`      | BoardView.vue      | Требуется   | Канбан-доски             |
| `/#/calendar`    | CalendarView.vue   | Требуется   | Календарь событий        |
| `/#/telemost`    | TelemostView.vue   | Требуется   | Видеозвонки              |
| `/#/profile`     | ProfileView.vue    | Требуется   | Профиль и настройки      |

Используется `createWebHashHistory` — не требует настройки сервера для redirect.

Router guard автоматически перенаправляет неавторизованных пользователей на `/auth`.

---

## API

Клиент обращается к серверу на `http://localhost:50501/api/v1`.
Базовый URL определяется автоматически через `src/api.js`:
1. `VITE_API_BASE` из `.env.local` (приоритет)
2. Auto-detect по `window.location` (для продакшена — эндпоинт `/client-config`)
3. Fallback: `http://localhost:50501/api/v1`

| Модуль     | Метод  | Endpoint                                              |
|------------|--------|-------------------------------------------------------|
| Auth       | POST   | `/auth/login`                                         |
| Profile    | GET    | `/profile?user_id=N`                                  |
| Messenger  | GET    | `/messenger/history?chat_id=N&after_message_id=N&limit=50` |
| Messenger  | POST   | `/messenger/send`                                     |
| Mail       | GET    | `/mail/folders`                                       |
| Mail       | GET    | `/mail/list?folder_id=N&user_id=N`                    |
| Mail       | POST   | `/mail/send`                                          |
| Mail       | POST   | `/mail/read`                                          |
| Mail       | DELETE | `/mail/delete`                                        |
| Files      | GET    | `/files/folders`                                      |
| Files      | GET    | `/files/contents?folder_id=N`                         |
| Files      | POST   | `/files/upload`                                       |
| Boards     | GET    | `/boards`                                             |
| Boards     | POST   | `/boards/create`                                      |
| Calendar   | GET    | `/calendar/events`                                    |
| Calendar   | POST   | `/calendar/events/create`                             |
| Calendar   | DELETE | `/calendar/events/delete`                             |
| Calendar   | GET    | `/calendar/upcoming`                                  |

---

## Хранение сессии

Данные пользователя хранятся в `localStorage` с префиксом `pulse_`:

| Ключ               | Тип                    | Описание              |
|--------------------|------------------------|-----------------------|
| `pulse_auth_token` | string                 | JWT токен             |
| `pulse_user_id`    | number                 | ID сотрудника         |
| `pulse_user_name`  | string                 | ФИО                   |
| `pulse_user_email` | string                 | Email                 |
| `pulse_theme`      | `'light'` / `'dark'`   | Тема интерфейса       |
| `pulse_minimal`    | `'true'` / `'false'`   | Минималистичный режим |

---

## Компоненты

### AppSidebar.vue

Общая боковая панель для всех авторизованных страниц:
- Навигация: Main, Mail, Messenger, Telemost, Files, Boards, Calendar
- Колокольчик уведомлений — показывает события на ближайшие 3 дня (опрос каждые ~3 с), красная точка при непрочитанных
- Кнопка профиля (внизу)
- Сворачивание / разворачивание на десктопе (состояние в localStorage)
- Мобильный режим: гамбургер-меню + поддержка свайпа
- Только SVG-иконки, без эмодзи

---

## Темизация

Темы задаются CSS-переменными в `App.vue`. Поддерживаются 3 режима:

| Режим              | Описание                                    |
|--------------------|---------------------------------------------|
| `light`            | Светлая тема, акцент `#0284c7`              |
| `dark`             | Тёмная тема, акцент `#38bdf8`               |
| `light` + minimal  | Без теней, меньший radius, без анимаций     |
| `dark` + minimal   | Тёмная минималистичная версия               |

Переключение темы — мгновенное (без перезагрузки страницы), через `session.setTheme()`.

---

## Настройка VS Code

### Расширения

| Расширение       | ID                        | Зачем                                            |
|------------------|---------------------------|--------------------------------------------------|
| **Vue - Official** | `Vue.volar`             | Подсветка, автодополнение для `.vue`             |
| **ESLint**       | `dbaeumer.vscode-eslint`  | Статический анализ JS                            |
| **Prettier**     | `esbenp.prettier-vscode`  | Форматирование кода                              |

> Если установлен `Vetur` — отключите его, он несовместим с Vue 3 + Volar.

### Задачи VS Code (`.vscode/tasks.json`)

```json
{
  "version": "2.0.0",
  "tasks": [
    {
      "label": "Pulse: Dev Server",
      "type": "npm",
      "script": "dev",
      "problemMatcher": [],
      "group": { "kind": "build", "isDefault": true }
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

## Сборка и раздача как статика

```bash
npm run build

# Python (быстро для теста)
python3 -m http.server 8080 --directory dist

# Node.js serve
npx serve dist
```

---

## Модули приложения

| Модуль          | Файл                  | Описание                                                         |
|-----------------|-----------------------|------------------------------------------------------------------|
| Авторизация     | `AuthView.vue`        | Вход по email + пароль, JWT токен                                |
| Дашборд         | `MainView.vue`        | Приветствие, быстрый доступ к 8 разделам                         |
| Мессенджер      | `MessengerView.vue`   | Групповые чаты с полингом, вложения, оптимистичный рендер        |
| Почта           | `MailView.vue`        | Папки, список писем, просмотр, написание, ответ, вложения        |
| Файлы           | `FileView.vue`        | Дерево папок, навигация, загрузка файлов (drag-and-drop)         |
| Доски           | `BoardView.vue`       | Канбан, drag-and-drop карточек, роли admin/member                |
| Календарь       | `CalendarView.vue`    | Месячная сетка, личные и отдел. события, дедлайны задач          |
| Видеозвонки     | `TelemostView.vue`    | UI заглушка (WebRTC не реализован)                               |
| Профиль         | `ProfileView.vue`     | Данные профиля, переключение темы, минимал. режим, выход         |
