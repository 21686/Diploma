# Pulse — Сборка и развёртывание

---

## Архитектура

```
VPS / сервер
├── pulse_postgres   (Docker контейнер — PostgreSQL 15)
├── pulse_server     (Docker контейнер — C++ бэкенд + статика Vue)
└── pulse_nginx      (Docker контейнер — опционально, только для HTTPS)

Клиент — браузер или PWA на телефоне (никаких дополнительных серверов)
```

---

## Часть 1. Сборка дистрибутива (на машине разработчика)

### Требования к машине разработчика

| Инструмент | Версия | Назначение |
|-----------|--------|------------|
| GCC | 14+ | Компиляция C++ сервера |
| CMake | 3.21+ | Система сборки |
| Ninja | любая | Backend для CMake |
| vcpkg | любая | Менеджер C++ зависимостей |
| Node.js | 18+ | Сборка Vue фронтенда |
| Python | 3.9+ | Запуск скрипта сборки дистрибутива |
| Docker | 20.10+ | (опционально) тест сборки образа |

### Шаг 1. Клонируй репозиторий

```bash
git clone <url-репозитория> Diploma
cd Diploma
```

### Шаг 2. Установи vcpkg (если ещё нет)

```bash
git clone https://github.com/microsoft/vcpkg.git ~/vcpkg
~/vcpkg/bootstrap-vcpkg.sh
export VCPKG_ROOT=~/vcpkg          # добавь в ~/.bashrc для постоянства
```

### Шаг 3. Собери C++ сервер

```bash
# Установить системные зависимости (Ubuntu/Debian)
sudo apt-get update
sudo apt-get install -y \
    gcc-14 g++-14 cmake ninja-build \
    pkg-config libssl-dev libpq-dev \
    autoconf automake libtool curl zip unzip tar

# Настроить CMake (vcpkg скачает и соберёт все C++ библиотеки — занимает 10–40 минут)
cmake --preset amd64-linux-release

# Собрать
cmake --build build --config Release

# Результат: build/bin/server
ls -lh build/bin/server
```

### Шаг 4. Собери Vue фронтенд

```bash
cd client
npm install
npm run build
# Результат: client/dist/  (HTML/JS/CSS)
cd ..
```

> **Важно:** собранный фронтенд (`client/dist/`) должен быть встроен в образ сервера.
> Проверь `Dockerfile.server` — он копирует `admin/` и `bin/server`.
> Если Vue-статика раздаётся через C++ сервер, убедись что `Dockerfile.server`
> также копирует `client/dist/` в нужную директорию внутри образа.

### Шаг 5. Собери дистрибутив

```bash
bash build_installer.sh
```

Скрипт создаст два архива:

```
dist/
├── pulse-installer.tar.gz   ← для Linux
└── pulse-installer.zip      ← для Windows (и универсальный)
```

Содержимое архива:

```
pulse-installer/
├── install.sh          ← установщик Linux (bash)
├── install.cmd         ← установщик Windows (двойной клик)
├── install.ps1         ← установщик Windows (PowerShell)
└── pulse/
    ├── setup.py        ← браузерный мастер настройки (HTTP :50500)
    ├── setup.html      ← UI мастера настройки
    ├── Dockerfile.server
    ├── docker-compose.yml
    ├── bin/
    │   └── server      ← собранный C++ бинарник
    ├── admin/          ← панель администратора
    ├── sql/            ← SQL схемы (mail, calendar, files)
    └── *.json          ← шаблоны конфигов
```

---

## Часть 2. Развёртывание на новой системе

### Linux

#### Требования

- Ubuntu 20.04 / 22.04 / 24.04 (или совместимый Debian/RHEL)
- Права `sudo`
- Интернет (для установки Docker, если нет)
- Открытый порт `50501` (или `80/443` если HTTPS)

#### Установка

**1. Скопируй архив на сервер:**

```bash
scp pulse-installer.tar.gz user@your-server:~
ssh user@your-server
```

**2. Распакуй:**

```bash
tar xzf pulse-installer.tar.gz
cd pulse-installer
```

**3. Запусти установщик:**

```bash
sudo bash install.sh
```

Установщик автоматически:
- Проверит и установит Python 3 (если нет)
- Проверит и установит Docker CE + Docker Compose (если нет)
- Скопирует файлы в `/opt/pulse/`
- Запустит браузерный мастер настройки на `http://localhost:50500`
- Откроет браузер автоматически

**4. Заполни форму в браузере:**

- Настройки базы данных (пользователь, пароль, имя БД)
- Порт сервера (по умолчанию `50501`)
- Данные администратора (имя, email, пароль)
- Сотрудники и отделы (можно добавить позже через панель `/admin`)
- (Опционально) HTTPS: домен + самоподписанный сертификат

**5. Нажми «Установить»** — мастер:
- Запустит PostgreSQL в Docker
- Применит SQL схемы (создаст все таблицы)
- Соберёт Docker образ сервера
- Запустит сервер в Docker
- Создаст ярлык «Pulse — Администратор» на рабочем столе
- Настроит автозапуск через `systemd`

**6. Проверь:**

```bash
docker ps
# Должно быть:
# pulse_postgres   — Up (healthy)
# pulse_server     — Up
```

Приложение доступно по адресу: `http://YOUR_IP:50501`
Панель администратора: `http://YOUR_IP:50501/admin`

#### Управление сервером после установки

```bash
cd /opt/pulse

# Остановить
docker compose down

# Запустить
docker compose up -d

# Перезапустить только сервер
docker compose restart server

# Логи сервера
docker logs pulse_server -f

# Логи БД
docker logs pulse_postgres -f
```

#### Если нужен HTTPS (опционально)

В мастере настройки включи HTTPS и укажи домен. Установщик:
- Сгенерирует самоподписанный SSL сертификат (`certs/server.crt`)
- Запустит Nginx контейнер как reverse proxy на портах 80/443

Для получения настоящего сертификата (Let's Encrypt):

```bash
apt install certbot
certbot certonly --standalone -d your-domain.com
cp /etc/letsencrypt/live/your-domain.com/fullchain.pem /opt/pulse/certs/server.crt
cp /etc/letsencrypt/live/your-domain.com/privkey.pem   /opt/pulse/certs/server.key
docker compose restart nginx
```

#### Брандмауэр (UFW)

```bash
sudo ufw allow 50501/tcp   # HTTP (без Nginx)
# или
sudo ufw allow 80/tcp      # HTTP → HTTPS редирект
sudo ufw allow 443/tcp     # HTTPS
sudo ufw allow 3478/tcp    # TURN сервер (WebRTC, если нужен)
sudo ufw allow 3478/udp
sudo ufw allow 49152:65535/udp  # TURN relay
```

---

### Windows

#### Требования

- Windows 10 (1903+) или Windows 11
- [Docker Desktop](https://www.docker.com/products/docker-desktop) — должен быть запущен (иконка в трее)
- [Python 3.9+](https://www.python.org/downloads/) — с галочкой «Add Python to PATH»
- PowerShell 5.1+ (встроен в Windows)

#### Установка

**1. Распакуй архив:**

Щёлкни правой кнопкой по `pulse-installer.zip` → «Извлечь всё»

**2. Запусти установщик:**

Два варианта:
- Двойной клик на `install.cmd`
- ПКМ на `install.ps1` → «Запустить с помощью PowerShell»

> Если PowerShell выдаёт ошибку политик выполнения:
> ```powershell
> powershell -ExecutionPolicy Bypass -File install.ps1
> ```

Установщик проверит Docker и Python, скопирует файлы в `%LOCALAPPDATA%\Pulse\` и откроет браузер с мастером настройки.

**3. Убедись, что Docker Desktop запущен** (иконка кита в системном трее).

**4. Заполни форму в браузере** (аналогично Linux, см. выше).

**5. После установки** ярлык «Pulse — Администратор» появится на рабочем столе и в меню Пуск.

#### Автозапуск на Windows

Docker Desktop автоматически запускает контейнеры при старте системы (настройка `restart: unless-stopped` в docker-compose.yml).

---

## Часть 3. Обновление сервера

### Обновить только сервер (пересобрать образ)

```bash
# На машине разработчика: пересобрать и переупаковать
bash build_installer.sh

# На сервере: скопировать новый бинарник и пересобрать образ
scp dist/pulse-installer.tar.gz user@server:~
ssh user@server

tar xzf pulse-installer.tar.gz
sudo cp pulse-installer/pulse/bin/server /opt/pulse/bin/server

cd /opt/pulse
docker build -f Dockerfile.server -t pulse-server:latest .
docker compose up -d --no-deps server
```

### Обновить фронтенд (Vue)

```bash
# На машине разработчика
cd client
npm run build
# Скопировать client/dist/ → в образ (согласно Dockerfile.server)
bash build_installer.sh
# Далее — пересборка образа как выше
```

---

## Часть 4. Резервное копирование

Резервные копии БД настраиваются в мастере настройки (раздел «Резервные копии»).

Ручное создание резервной копии:

```bash
docker exec pulse_postgres \
    pg_dump -U pulse -d corporate_system --clean \
    > backup_$(date +%Y%m%d).sql
```

Восстановление:

```bash
cat backup_20240101.sql | docker exec -i pulse_postgres \
    psql -U pulse -d corporate_system
```

---

## Быстрая шпаргалка

| Действие | Команда |
|---------|---------|
| Собрать C++ сервер | `cmake --preset amd64-linux-release && cmake --build build` |
| Собрать Vue | `cd client && npm run build` |
| Собрать дистрибутив | `bash build_installer.sh` |
| Установить (Linux) | `sudo bash install.sh` |
| Установить (Windows) | Двойной клик `install.cmd` |
| Статус контейнеров | `docker ps` |
| Логи сервера | `docker logs pulse_server -f` |
| Перезапуск | `cd /opt/pulse && docker compose restart` |
| Остановить всё | `cd /opt/pulse && docker compose down` |
| Запустить всё | `cd /opt/pulse && docker compose up -d` |
