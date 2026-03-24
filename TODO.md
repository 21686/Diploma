# TODO — Pulse Corporate System

## Docker-контейнеризация и кросс-платформенный установщик

- [ ] **DOCKER-01: Dockerfile.server** — создать лёгкий runtime-образ на базе ubuntu:25.10 с готовым бинарником (не пересборка из исходников). Файл: `Dockerfile.server`
- [ ] **DOCKER-02: docker-compose (сервер)** — добавить сервис `server` в генерируемый `docker-compose.yml` (рядом с postgres), с маппингом портов 50501–50506 и монтированием конфигов и хранилища
- [ ] **SETUP-01: setup.py — запуск сервера в Docker** — заменить прямой запуск бинарника на `docker compose up -d server`; сборку образа запускать автоматически если его нет; `db_config.json` host = `pulse_postgres`
- [ ] **SETUP-02: setup.py — остановка и перезапуск через Docker** — `docker compose stop server` / `docker compose restart server` вместо SIGTERM по PID
- [ ] **INSTALL-01: Linux-установщик** — `installer/install_linux.sh`: проверяет/устанавливает Docker (apt), запускает setup.py, открывает браузер
- [ ] **INSTALL-02: Windows-установщик** — `installer/install_windows.ps1`: проверяет Docker Desktop, запускает setup.py, открывает браузер

## Критические баги (из предыдущих итераций)

- [ ] **Crash при перезапуске сервера** — `terminate called without an active exception` при shutdown gRPC threads через setup.py. В Docker этот сценарий обходится рестартом контейнера, но root cause не устранён
- [ ] **Ярлык на рабочем столе** — `gio set metadata::trusted` не работает на Ubuntu 22.04+. Найти альтернативный способ пометить `.desktop` как доверенный автоматически
- [ ] **Кнопка «Повторить» при ошибке Docker** — в `setup.html` есть кнопка retry, но повторный запуск снова падает на конфликте контейнера (конфликт имён)

## Функционал (неполная реализация)

- [ ] **Внешняя почта** — `external_mail_stub.cpp` только логирует намерение. Реализовать SMTP через libcurl или vmime
- [ ] **Telemost** — только UI-заглушка, нет WebRTC/video бэкенда и gRPC сервиса

## Документация

- [ ] **V1.0.md** — добавить сравнительную таблицу технологий (фронтенд, бэкенд, БД, транспорт)
- [ ] **INSTRUCTION.md** — добавить раздел про удалённый запуск через SSH-туннель с точными командами
- [ ] **README.md** — актуализировать описание проекта, требования, быстрый старт

---

## Завершённые задачи (контейнеризация)

- [x] **DOCKER-01** — `Dockerfile.server` создан
- [x] **DOCKER-02** — сервис `server` добавлен в compose
- [x] **SETUP-01** — setup.py запускает сервер через Docker
- [x] **SETUP-02** — stop/restart через Docker
- [x] **INSTALL-01** — `install_linux.sh` создан
- [x] **INSTALL-02** — `install_windows.ps1` создан
