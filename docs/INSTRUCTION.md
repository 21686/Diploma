# Инструкция по развёртыванию Pulse

## Содержание

0. [Обновление сервера (пересборка и перезапуск контейнера)](#0-обновление-сервера)
1. [Требования](#1-требования)
2. [Структура системы](#2-структура-системы)
3. [Запуск через установщик (рекомендуется)](#3-запуск-через-установщик)
4. [Подготовка базы данных](#4-подготовка-базы-данных)
5. [Сборка C++ сервера](#5-сборка-c-сервера)
6. [Первоначальная установка (генерация схемы БД)](#6-первоначальная-установка)
7. [Настройка клиента для удалённого доступа](#7-настройка-клиента)
8. [Запуск для локальной разработки](#8-локальный-запуск)
9. [Запуск с публичным IP (демонстрация)](#9-запуск-с-публичным-ip)
10. [Открытие портов на сервере](#10-открытие-портов)
11. [Запуск в фоне (screen / tmux)](#11-запуск-в-фоне)
12. [Быстрая шпаргалка](#12-быстрая-шпаргалка)
13. [Подключение через AmneziaWG (SSH-туннель)](#13-подключение-через-amneziawg-ssh-туннель)
14. [Настройка HTTPS через Nginx](#14-настройка-https-через-nginx)
15. [Настройка TURN-сервера (coturn) для Телемоста](#15-настройка-turn-сервера-coturn)
16. [Частые проблемы](#16-частые-проблемы)

---

## 0. Обновление сервера

Используется когда изменился C++ код, фронтенд или `admin/index.html` и нужно задеплоить на удалённый сервер.

### Шаг 1 — собрать дистрибутив локально

```bash
# Сборка C++ бинарника
mkdir -p build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
cd ..

# Сборка Vue фронтенда
cd client && npm run build && cd ..

# Упаковка в архив (копирует бинарник + публику + admin/index.html)
bash build_installer.sh
```

### Шаг 2 — загрузить архив на сервер

```bash
scp dist/pulse-installer.tar.gz root@<IP>:~/
```

### Шаг 3 — на сервере: распаковать и скопировать файлы

```bash
cd ~
tar xzf pulse-installer.tar.gz

# Копируем только бинарник, статику и admin — конфиги НЕ трогаем
sudo cp pulse-installer/pulse/bin/server      /opt/pulse/bin/server
sudo cp -r pulse-installer/pulse/bin/public/  /opt/pulse/bin/public/
sudo cp -r pulse-installer/pulse/admin/       /opt/pulse/admin/
```

### Шаг 4 — пересобрать Docker-образ

```bash
cd /opt/pulse
docker build -f Dockerfile.server -t pulse-server:latest .
```

### Шаг 5 — пересоздать контейнер с новым образом

> **Важно:** `docker restart` НЕ меняет образ — контейнер нужно удалить и создать заново.

```bash
# Остановить и удалить старый контейнер
docker stop pulse_server
docker rm pulse_server

# Если предыдущий запуск упал с ошибкой и оставил мёртвый контейнер:
# docker rm $(docker ps -aq --filter name=pulse_server)

# Запустить новый контейнер с новым образом
docker run -d \
  --name pulse_server \
  --network pulse-net \
  -p 50501-50506:50501-50506 \
  -v /opt/pulse/db_config.json:/opt/pulse/db_config.json:ro \
  -v /opt/pulse/grpc_config.json:/opt/pulse/grpc_config.json:ro \
  -v /opt/pulse/web_config.json:/opt/pulse/web_config.json:ro \
  -v /opt/pulse/client_config.json:/opt/pulse/client_config.json:ro \
  -v pulse_storage:/opt/pulse/storage \
  --restart unless-stopped \
  pulse-server:latest
```

### Проверка

```bash
# Убедиться что IMAGE — pulse-server:latest, а не старый hash
docker ps

# Посмотреть логи запуска
docker logs pulse_server --tail 30
```

---

## 1. Требования

### Сервер (C++ backend)

| Компонент      | Версия     | Установка (Ubuntu/Debian)                          |
|----------------|------------|----------------------------------------------------|
| GCC            | ≥ 14       | `sudo apt install gcc-14 g++-14`                   |
| CMake          | ≥ 3.21     | `sudo apt install cmake`                           |
| gRPC + Protobuf| ≥ 1.54     | через vcpkg (см. ниже)                             |
| libpqxx        | ≥ 7.x      | через vcpkg                                        |
| PostgreSQL     | ≥ 12       | `sudo apt install postgresql postgresql-contrib`   |
| nlohmann_json  | любая      | через vcpkg                                        |
| Crow HTTP      | включён    | в `extern/crow/` (заголовочная библиотека)         |

### Клиент (Vue 3)

| Компонент | Версия  | Установка                        |
|-----------|---------|----------------------------------|
| Node.js   | ≥ 18    | `sudo apt install nodejs npm`    |
| npm       | ≥ 9     | входит с Node.js                 |

---

## 2. Структура системы

```
Браузер пользователя
        │
        │  HTTP :8000  (Vite dev server — отдаёт HTML/JS/CSS)
        ▼
  [Сервер с публичным IP]
        │
        │  HTTP :50501  (Crow — REST API)
        ▼
  [C++ backend (Pulse)]
        │
        ├── gRPC :50502  MessengerService  (async)
        ├── gRPC :50503  MailService       (sync)
        ├── gRPC :50504  FileManagerService(sync)
        ├── gRPC :50505  BoardService      (sync)
        └── gRPC :50506  CalendarService  (sync)
                │
                ▼
        [PostgreSQL :5432]
```

**Важно:** gRPC-порты (50502–50506) нужны только внутри сервера — backend сам к себе обращается через localhost. Снаружи открывать их не нужно. Пользователям нужны только **:50501** (API), **:8000** (клиент) и **:3478** (TURN-сервер для Телемоста).

---

## 3. Запуск через установщик

Это самый простой способ развернуть Pulse. Установщик автоматически поднимает PostgreSQL и сервер в Docker-контейнерах, создаёт схему БД, начальных сотрудников и ярлык на рабочем столе.

### Требования

- **Docker** (Desktop или Engine) — должен быть запущен
- **Docker Compose** (входит в Docker Desktop)
- Свободный порт **50501**

### Быстрый запуск (без сборки)

```bash
cd /home/kirill/Desktop/Diploma/packaging
python3 setup.py
# → открыть в браузере: http://localhost:50500
```

Установщик откроется в браузере. Следовать шагам мастера:

1. **Добро пожаловать** — проверка Docker, Compose и порта 50501
2. **База данных** — логин, пароль и название БД
3. **Структура организации** — сотрудники, отделы, чаты
4. **Параметры сервера** — HTTP-порт, домен, хранилище, учётные данные администратора
5. **Установка** — запуск контейнеров, инициализация БД (прогресс в реальном времени)
6. **Готово** — автоматический переход в панель администратора

### Сборка дистрибутива

```bash
cd /home/kirill/Desktop/Diploma
bash build_installer.sh
# → dist/pulse-installer.tar.gz  (Linux)
# → dist/pulse-installer.zip     (Windows)
```

Распакованный дистрибутив запускается точно так же — `python3 setup.py` (Linux) или `setup.exe` (Windows).

---

## 4. Подготовка базы данных

```bash
# Установить PostgreSQL
sudo apt update
sudo apt install postgresql postgresql-contrib

# Запустить сервис
sudo systemctl start postgresql
sudo systemctl enable postgresql

# Создать базу данных и пользователя
sudo -u postgres psql <<EOF
CREATE USER admin WITH PASSWORD 'admin';
CREATE DATABASE corporate_system ENCODING 'UTF8' TEMPLATE template0;
GRANT ALL PRIVILEGES ON DATABASE corporate_system TO admin;
EOF
```

Убедиться что PostgreSQL принимает подключения с localhost. Файл `pg_hba.conf`:

```bash
sudo nano /etc/postgresql/*/main/pg_hba.conf
```

Строка должна быть такой:
```
host    all             all             127.0.0.1/32            md5
```

После изменения:
```bash
sudo systemctl restart postgresql
```

Проверить подключение:
```bash
psql -h localhost -U admin -d corporate_system
# вводим пароль: admin
```

---

## 5. Сборка C++ сервера

### 4.1 Установка зависимостей через vcpkg

```bash
# Установить vcpkg (если не установлен)
git clone https://github.com/microsoft/vcpkg.git ~/vcpkg
cd ~/vcpkg && ./bootstrap-vcpkg.sh

# Установить зависимости проекта
./vcpkg install grpc protobuf nlohmann-json jsoncpp libpqxx yaml-cpp gtest clipp errors kvalog
```

### 4.2 Сборка проекта

```bash
cd /home/kirill/Desktop/Diploma

# Конфигурация (Release для продакшена, Debug для разработки)
cmake -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=~/vcpkg/scripts/buildsystems/vcpkg.cmake

# Сборка — 1 параллельный процесс (меньше RAM, дольше по времени).
# На машинах с ≥ 8 ГБ можно поставить -j2, с ≥ 16 ГБ — -j4.
cmake --build build -j1

# Бинарник окажется здесь:
ls build/bin/server
```

### 4.3 Настройка конфигов

После сборки рядом с бинарником появятся `db_config.json`, `grpc_config.json`, `web_config.json`.

Отредактировать `build/bin/db_config.json` под реальную БД:

```json
{
    "host": "localhost",
    "port": 5432,
    "dbname": "corporate_system",
    "user": "admin",
    "password": "admin"
}
```

`build/bin/grpc_config.json` — менять не нужно (адреса уже настроены на localhost):

```json
{
    "messenger_grpc_address": "localhost:50502",
    "mail_grpc_address": "localhost:50503",
    "file_manager_grpc_address": "localhost:50504",
    "board_grpc_address": "localhost:50505",
    "calendar_grpc_address": "localhost:50506"
}
```

---

## 6. Первоначальная установка

Перед первым запуском нужно создать схему БД и начальные данные.

```bash
cd build/bin
./server
```

Появится меню:
```
=== Corporate Messenger — Control Panel ===
1. Install  (generate database schema)
2. Start    (web + grpc services)
3. Shutdown
4. Exit
```

**Выбрать 1 (Install):**

```
Enter path to config.json: /home/kirill/Desktop/Diploma/server/core/configs/install_config.json
Enter output SQL path: /tmp/schema.sql
```

Это создаст SQL-файл. Затем применить его к БД:

```bash
psql -h localhost -U admin -d corporate_system -f /tmp/schema.sql
```

После этого можно запускать сервер (пункт 2).

---

## 7. Настройка клиента

### 6.1 Принцип работы

Vue-приложение работает **в браузере пользователя**. Все `fetch()` запросы идут с машины пользователя. Поэтому адрес API должен быть публичным — `localhost` работает только на той же машине.

### 6.2 Настройка через .env файл

В проекте API URL задаётся через переменную окружения Vite `VITE_API_BASE`. Нужно создать файл `client/.env.local`:

```bash
cd /home/kirill/Desktop/Diploma/client

# Для локальной разработки (оба сервиса на одной машине)
echo 'VITE_API_BASE=http://localhost:50501/api/v1' > .env.local

# Для удалённого сервера — заменить IP на реальный
echo 'VITE_API_BASE=http://1.2.3.4:50501/api/v1' > .env.local
```

**.env.local** добавлен в `.gitignore` Vite по умолчанию — он не попадёт в git. Это правильно, т.к. IP у всех разный.

### 6.3 Установка зависимостей

```bash
cd /home/kirill/Desktop/Diploma/client
npm install
```

---

## 8. Локальный запуск

Всё на одной машине, доступно только локально.

**Терминал 1 — backend:**
```bash
cd /home/kirill/Desktop/Diploma/build/bin
./server
# → выбрать 2 (Start)
```

**Терминал 2 — frontend:**
```bash
cd /home/kirill/Desktop/Diploma/client

# .env.local с localhost (создать если нет)
echo 'VITE_API_BASE=http://localhost:50501/api/v1' > .env.local

npm run dev
# → открыть http://localhost:8000
```

---

## 9. Запуск с публичным IP

### 8.1 Узнать публичный IP сервера

```bash
# Способ 1
curl ifconfig.me

# Способ 2
ip addr show | grep 'inet ' | grep -v '127.0.0.1'

# Для облачного VPS (AWS, DigitalOcean, Hetzner и т.д.)
# публичный IP смотреть в панели управления хостинга
```

Допустим IP = `1.2.3.4`

### 8.2 Настроить клиент на публичный IP

```bash
cd /home/kirill/Desktop/Diploma/client
echo 'VITE_API_BASE=http://1.2.3.4:50501/api/v1' > .env.local
```

### 8.3 Запустить backend

```bash
cd /home/kirill/Desktop/Diploma/build/bin
./server
# → 2 (Start)
```

Crow слушает на `0.0.0.0:50501` — то есть на всех сетевых интерфейсах. Снаружи он доступен по публичному IP.

### 8.4 Запустить Vite с доступом снаружи

```bash
cd /home/kirill/Desktop/Diploma/client

# --host  → слушать на 0.0.0.0 (все интерфейсы)
# --port  → явно задаём порт 8000
npm run dev -- --host --port 8000
```

Vite выведет:
```
  VITE v5.x.x  ready in 300 ms

  ➜  Local:   http://localhost:8000/
  ➜  Network: http://1.2.3.4:8000/
```

**Пользователи открывают:** `http://1.2.3.4:8000`

---

## 10. Открытие портов

### Ubuntu / Debian — через ufw

```bash
# Проверить статус
sudo ufw status

# Разрешить нужные порты
sudo ufw allow 8000/tcp    # Vite dev server (клиент)
sudo ufw allow 50501/tcp   # Crow HTTP API

# Применить и проверить
sudo ufw enable
sudo ufw status numbered
```

### Если ufw не установлен — через iptables

```bash
sudo iptables -A INPUT -p tcp --dport 8000  -j ACCEPT
sudo iptables -A INPUT -p tcp --dport 50501 -j ACCEPT

# Сохранить правила (чтобы не сбросились после перезагрузки)
sudo apt install iptables-persistent
sudo netfilter-persistent save
```

### Облачные провайдеры (VPS)

Помимо системного firewall, в панели управления хостинга нужно добавить **Inbound rules**:

| Провайдер     | Где настраивать                                             |
|---------------|-------------------------------------------------------------|
| DigitalOcean  | Droplet → Networking → Firewalls → Inbound Rules           |
| Hetzner       | Server → Firewalls → Add Rule                              |
| AWS EC2       | EC2 → Security Groups → Inbound Rules → Add Rule           |
| Yandex Cloud  | Compute Cloud → Группы безопасности → Правила для входящих |

Добавить правила:
- Protocol: TCP, Port: `8000`, Source: `0.0.0.0/0`
- Protocol: TCP, Port: `50501`, Source: `0.0.0.0/0`
- Protocol: TCP+UDP, Port: `3478`, Source: `0.0.0.0/0` *(TURN для Телемоста)*
- Protocol: UDP, Port: `49152–65535`, Source: `0.0.0.0/0` *(медиапоток TURN)*

### Проверить что порт доступен снаружи

```bash
# С другой машины / через онлайн-сервис
curl http://1.2.3.4:50501/api/v1/auth/login -X POST \
  -H 'Content-Type: application/json' -d '{}'

# Должен вернуть JSON (пусть даже с ошибкой) — не "connection refused"
```

---

## 11. Запуск в фоне

Чтобы сессии не умерли при закрытии SSH-терминала.

### Вариант A — screen (обычно предустановлен)

```bash
# Установить если нет
sudo apt install screen

# Запустить backend в фоне
screen -S backend
cd /home/kirill/Desktop/Diploma/build/bin && ./server
# → выбрать 2
# Ctrl+A, затем D  — выйти из сессии (процесс продолжает работать)

# Запустить frontend в фоне
screen -S frontend
cd /home/kirill/Desktop/Diploma/client && npm run dev -- --host --port 8000
# Ctrl+A, затем D

# Посмотреть активные сессии
screen -ls

# Вернуться к сессии
screen -r backend
screen -r frontend

# Остановить сессию (изнутри)
exit
```

### Вариант B — tmux

```bash
# Установить если нет
sudo apt install tmux

# Запустить backend
tmux new-session -d -s backend -x 220 -y 50
tmux send-keys -t backend 'cd /home/kirill/Desktop/Diploma/build/bin && ./server' Enter
# Подключиться и выбрать 2 вручную:
tmux attach -t backend
# Ctrl+B, затем D — выйти

# Запустить frontend
tmux new-session -d -s frontend -x 220 -y 50
tmux send-keys -t frontend 'cd /home/kirill/Desktop/Diploma/client && npm run dev -- --host --port 8000' Enter

# Список сессий
tmux ls

# Подключиться
tmux attach -t frontend
```

---

## 12. Быстрая шпаргалка

### Первый запуск на новом сервере

```bash
# 1. Клонировать репозиторий
git clone <repo-url> ~/Diploma
cd ~/Diploma

# 2. Установить зависимости системы
sudo apt update && sudo apt install -y \
  postgresql postgresql-contrib \
  nodejs npm \
  screen \
  cmake gcc-14 g++-14

# 3. Настроить PostgreSQL
sudo -u postgres psql -c "CREATE USER admin WITH PASSWORD 'admin';"
sudo -u postgres psql -c "CREATE DATABASE corporate_system ENCODING 'UTF8' TEMPLATE template0;"
sudo -u postgres psql -c "GRANT ALL PRIVILEGES ON DATABASE corporate_system TO admin;"

# 4. Собрать сервер
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=~/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build -j1   # -j1 чтобы не исчерпать RAM; с ≥ 8 ГБ можно -j2

# 5. Настроить db_config.json (если параметры отличаются от дефолтных)
nano build/bin/db_config.json

# 6. Создать схему БД
cd build/bin && ./server
# → 1 (Install), указать пути к конфигу и SQL
# → 4 (Exit)
psql -h localhost -U admin -d corporate_system -f /tmp/schema.sql

# 7. Узнать публичный IP
curl ifconfig.me   # например: 1.2.3.4

# 8. Открыть порты
sudo ufw allow 8000/tcp && sudo ufw allow 50501/tcp

# 9. Настроить клиент
cd ~/Diploma/client
echo 'VITE_API_BASE=http://1.2.3.4:50501/api/v1' > .env.local
npm install

# 10. Запустить всё в фоне
screen -S backend -dm bash -c 'cd ~/Diploma/build/bin && ./server'
# Вручную зайти и выбрать 2:
screen -r backend
# → 2, затем Ctrl+A D

screen -S frontend -dm bash -c 'cd ~/Diploma/client && npm run dev -- --host --port 8000'
```

**Готово. Пользователи заходят на `http://1.2.3.4:8000`**

---

### При смене IP

```bash
# Только один файл
echo 'VITE_API_BASE=http://НОВЫЙ_IP:50501/api/v1' > client/.env.local

# Перезапустить Vite
screen -r frontend
# Ctrl+C, затем снова:
npm run dev -- --host --port 8000
```

---

## 13. Запуск с HTTPS через VPS (текущая схема)

**Схема:**
```
Телефон / браузер
        │  HTTPS :443
        ▼
  [VPS 144.31.98.176]
  Nginx — статика из /var/www/pulse
         └── /api/*  → туннель → localhost:50501 (ноутбук)
        │  SSH reverse tunnel
        ▼
  [Ноутбук — C++ сервер :50501]
        ▼
  [PostgreSQL :5432]
```

---

### Разовая настройка (уже сделано, повторять не нужно)

На VPS установлен nginx с self-signed сертификатом. Конфиг: `/etc/nginx/conf.d/pulse.conf`.
Сертификат: `/etc/nginx/certs/server.crt` и `server.key`.

Проверить что nginx запущен:
```bash
ssh root@144.31.98.176 "systemctl status nginx --no-pager"
```

Если nginx упал — поднять:
```bash
ssh root@144.31.98.176 "systemctl start nginx"
```

---

### Обновить конфиг nginx на VPS (один раз после изменений)

```bash
ssh root@144.31.98.176 "cat > /etc/nginx/conf.d/pulse.conf << 'EOF'
server {
    listen 443 ssl;
    server_name _;

    ssl_certificate     /etc/nginx/certs/server.crt;
    ssl_certificate_key /etc/nginx/certs/server.key;
    ssl_protocols       TLSv1.2 TLSv1.3;
    ssl_ciphers         HIGH:!aNULL:!MD5;
    client_max_body_size 100M;

    root  /var/www/pulse;
    index index.html;

    location / {
        try_files \$uri \$uri/ /index.html;
    }

    location /api/ {
        proxy_pass         http://127.0.0.1:50501;
        proxy_set_header   Host \$host;
        proxy_set_header   X-Forwarded-Proto \$scheme;
        proxy_http_version 1.1;
        proxy_set_header   Upgrade \$http_upgrade;
        proxy_set_header   Connection \"upgrade\";
        proxy_read_timeout 86400;
    }

    location /admin {
        proxy_pass http://127.0.0.1:50501;
    }
}
EOF
nginx -t && systemctl reload nginx"
```

---

### Каждый раз при запуске

**Шаг 1. Собрать фронтенд и залить на VPS** (только если менялся код клиента):

```bash
cd /home/kirill/Desktop/Diploma/client
echo 'VITE_API_BASE=https://144.31.98.176/api/v1' > .env.local
npm run build
ssh root@144.31.98.176 "mkdir -p /var/www/pulse"
scp -r dist/. root@144.31.98.176:/var/www/pulse/
```

**Шаг 2. Запустить PostgreSQL** (если не запущен):

```bash
sudo systemctl start postgresql
```

**Шаг 3. Запустить C++ сервер (Терминал 1):**

```bash
cd /home/kirill/Desktop/Diploma/build/bin
./server
# → выбрать 2 (Start)
```

**Шаг 4. Открыть SSH-туннель (Терминал 2):**

```bash
ssh -N -R 50501:localhost:50501 root@144.31.98.176
```

Оставить терминал открытым — туннель работает пока сессия жива.

**Готово. Открыть:** `https://144.31.98.176`

> При первом открытии браузер покажет предупреждение о self-signed сертификате.
> Нажать «Дополнительно» → «Перейти на сайт» (или «Accept Risk»).

---

### Быстрый перезапуск (туннель упал / сервер упал)

```bash
# Перезапустить сервер
cd /home/kirill/Desktop/Diploma/build/bin && ./server   # → 2

# Пересоздать туннель
ssh -N -R 50501:localhost:50501 root@144.31.98.176
```

---

### Туннель в фоне (screen)

```bash
screen -S tunnel
ssh -N -R 50501:localhost:50501 root@144.31.98.176
# Ctrl+A, D — отсоединиться, туннель работает

# Вернуться к туннелю
screen -r tunnel
```

---

## 14. Настройка HTTPS через Nginx

HTTPS реализуется через **Nginx как reverse proxy** с SSL-терминацией. Crow продолжает работать на `localhost:50501` по HTTP — снаружи не виден. Nginx принимает HTTPS на порту 443 и перенаправляет запросы внутрь.

```
Браузер
  │  HTTPS :443
  ▼
[Nginx] ── /api/* ──► Crow HTTP :50501
  └──── /*  ──────► /var/www/pulse/ (Vite build)
```

> **Важно:** nginx запускается от пользователя `www-data` и не имеет доступа
> к `/home/kirill/...`. Поэтому статику копируем в `/var/www/pulse/`.

---

### 13.1 Установка Nginx

```bash
sudo apt update && sudo apt install -y nginx
sudo systemctl enable nginx
sudo systemctl start nginx
```

---

### 13.2 Сборка клиента

```bash
cd /home/kirill/Desktop/Diploma/client

# Указать HTTPS-адрес API (заменить IP на свой)
echo 'VITE_API_BASE=https://144.31.98.176/api/v1' > .env.local

npm run build
# Результат: client/dist/
```

---

### 13.3 Вариант А — Self-signed сертификат (без домена, только IP)

Для демонстрации/диплома без домена. Браузер покажет предупреждение — принять исключение.

```bash
# Создать директорию и сертификат
sudo mkdir -p /etc/nginx/ssl

sudo openssl req -x509 -nodes -days 365 -newkey rsa:2048 \
  -keyout /etc/nginx/ssl/pulse.key \
  -out    /etc/nginx/ssl/pulse.crt \
  -subj   "/C=RU/ST=Moscow/L=Moscow/O=Pulse/CN=144.31.98.176"
```

---

### 13.4 Вариант Б — Let's Encrypt (с доменом)

```bash
sudo apt install -y certbot python3-certbot-nginx
sudo certbot --nginx -d ВАШ_ДОМЕН
# Certbot сам пропишет SSL и настроит автопродление
```

---

### 13.5 Конфиг Nginx

```bash
# Скопировать статику туда, где nginx имеет доступ
sudo mkdir -p /var/www/pulse
sudo cp -r /home/kirill/Desktop/Diploma/client/dist/. /var/www/pulse/
sudo chown -R www-data:www-data /var/www/pulse

# Отключить дефолтный конфиг
sudo rm -f /etc/nginx/sites-enabled/default

# Создать конфиг Pulse
sudo tee /etc/nginx/sites-available/pulse << 'EOF'
server {
    listen 80 default_server;
    listen [::]:80 default_server;
    return 301 https://$host$request_uri;
}

server {
    listen 443 ssl default_server;
    listen [::]:443 ssl default_server;
    server_name _;

    ssl_certificate     /etc/nginx/ssl/pulse.crt;
    ssl_certificate_key /etc/nginx/ssl/pulse.key;
    ssl_protocols       TLSv1.2 TLSv1.3;
    ssl_ciphers         HIGH:!aNULL:!MD5;

    root  /var/www/pulse;
    index index.html;

    # SPA — все пути отдаём index.html
    location / {
        try_files $uri $uri/ /index.html;
    }

    # API — проксируем к Crow
    location /api/ {
        proxy_pass         http://127.0.0.1:50501;
        proxy_http_version 1.1;
        proxy_set_header   Host              $host;
        proxy_set_header   X-Real-IP         $remote_addr;
        proxy_set_header   X-Forwarded-For   $proxy_add_x_forwarded_for;
        proxy_set_header   X-Forwarded-Proto $scheme;
        proxy_read_timeout 60s;
    }
}
EOF

# Активировать и применить
sudo ln -sf /etc/nginx/sites-available/pulse /etc/nginx/sites-enabled/pulse
sudo nginx -t                  # → должно быть: test is successful
sudo systemctl restart nginx
```

---

### 13.6 Открытие портов

```bash
sudo ufw allow 80/tcp
sudo ufw allow 443/tcp
# Порт 8000 больше не нужен снаружи — трафик идёт через 443
```

---

### 13.7 Запуск

```bash
# Только backend — Nginx раздаёт статику сам, Vite НЕ нужен
cd /home/kirill/Desktop/Diploma/build/bin
./server
# → выбрать 2 (Start)
```

Пользователи открывают: `https://144.31.98.176`
При self-signed сертификате нажать «Дополнительно» → «Перейти на сайт».

---

### 13.8 Обновление клиента после пересборки

```bash
cd /home/kirill/Desktop/Diploma/client
npm run build
sudo cp -r dist/. /var/www/pulse/
sudo chown -R www-data:www-data /var/www/pulse
```

---

### 13.9 Проверка

```bash
# Редирект HTTP → HTTPS
curl -I http://localhost
# Ожидается: 301 Moved Permanently

# API через HTTPS
curl -sk https://localhost/api/v1/auth/login \
  -X POST -H 'Content-Type: application/json' -d '{}'
# Ожидается: JSON ({"error":"..."} или подобное)

# Логи если что-то не так
sudo journalctl -u nginx -n 30 --no-pager
sudo tail -20 /var/log/nginx/error.log
```

---

### 13.10 HTTPS + SSH-туннель (AmneziaWG)

Nginx и статика поднимаются **на удалённом сервере**. Backend работает локально, туннели прокидывают трафик.

```bash
# SSH-туннель с локальной машины (API на порту 8080 сервера)
ssh -N \
  -R 0.0.0.0:8080:localhost:50501 \
  root@<IP_сервера>
```

Конфиг Nginx на удалённом сервере (`/etc/nginx/sites-available/pulse`):

```nginx
server {
    listen 80 default_server;
    return 301 https://$host$request_uri;
}

server {
    listen 443 ssl default_server;
    server_name _;

    ssl_certificate     /etc/nginx/ssl/pulse.crt;
    ssl_certificate_key /etc/nginx/ssl/pulse.key;
    ssl_protocols       TLSv1.2 TLSv1.3;
    ssl_ciphers         HIGH:!aNULL:!MD5;

    root  /var/www/pulse;
    index index.html;

    location / {
        try_files $uri $uri/ /index.html;
    }

    location /api/ {
        proxy_pass         http://127.0.0.1:8080;
        proxy_http_version 1.1;
        proxy_set_header   Host $host;
        proxy_read_timeout 60s;
    }
}
```

Статику (`dist/`) копировать на удалённый сервер через `scp`:

```bash
scp -r /home/kirill/Desktop/Diploma/client/dist/. root@<IP_сервера>:/var/www/pulse/
```

`.env.local` на локальной машине:

```bash
echo 'VITE_API_BASE=https://<IP_сервера>/api/v1' > client/.env.local
npm run build
scp -r client/dist/. root@<IP_сервера>:/var/www/pulse/
```

---

## 15. Настройка TURN-сервера (coturn)

Телемост использует WebRTC для видеозвонков. При работе через интернет (не в одной локальной сети) браузерам необходим **TURN-сервер** — он ретранслирует медиапоток, когда прямое peer-to-peer соединение невозможно из-за NAT или firewall.

Без TURN-сервера звонок зависнет на статусе «Соединение...» или подключится без видео и звука собеседника.

> **Автоустановка:** если вы разворачиваете Pulse через установщик (`sudo python3 setup.py`), coturn устанавливается и настраивается автоматически на шаге «Установить зависимости». Ручная установка ниже нужна только при проблемах или повторной настройке.

### 15.1 Установка coturn

```bash
sudo apt update
sudo apt install -y coturn
```

### 15.2 Настройка

Открыть файл конфигурации:

```bash
sudo nano /etc/turnserver.conf
```

Полностью заменить содержимое на:

```ini
# Порт для TURN/STUN (стандартный)
listening-port=3478

# Внешний публичный IP-адрес сервера (обязательно!)
external-ip=ВАШ_ПУБЛИЧНЫЙ_IP

# Диапазон медиапортов для relay-трафика
min-port=49152
max-port=65535

# Идентификатор realm (произвольное имя)
realm=pulse
server-name=pulse

# Механизм аутентификации с логином и паролем
lt-cred-mech

# Учётные данные (логин:пароль)
# Должны совпадать с теми, что прописаны в TelemostView.vue
user=pulse:pulse2024

# Логирование
log-file=/var/log/turnserver.log
no-stdout-log

# Отключить устаревшие протоколы
no-tlsv1
no-tlsv1_1
```

Подставить публичный IP автоматически:

```bash
PUBLIC_IP=$(curl -s ifconfig.me)
sudo sed -i "s/ВАШ_ПУБЛИЧНЫЙ_IP/$PUBLIC_IP/" /etc/turnserver.conf

# Проверить что IP подставился верно
grep external-ip /etc/turnserver.conf
```

### 15.3 Включить автозапуск и запустить

```bash
# Разрешить coturn запускаться как сервис
echo 'TURNSERVER_ENABLED=1' | sudo tee /etc/default/coturn

# Включить и запустить
sudo systemctl enable coturn
sudo systemctl start coturn

# Проверить статус
sudo systemctl status coturn
```

Ожидаемый вывод — `Active: active (running)`.

### 15.4 Открыть порты в firewall

```bash
sudo ufw allow 3478/tcp
sudo ufw allow 3478/udp
sudo ufw allow 49152:65535/udp
sudo ufw reload

# Убедиться что правила применились
sudo ufw status | grep 3478
```

На облачных VPS также добавить inbound-правила в панели провайдера (см. раздел [10](#10-открытие-портов)):

| Протокол | Порт              | Назначение                          |
|----------|-------------------|-------------------------------------|
| TCP+UDP  | 3478              | TURN/STUN сигнализация              |
| UDP      | 49152–65535       | Медиапоток (relay-трафик)           |

### 15.5 Проверить работу TURN

Проверить, что coturn принимает соединения:

```bash
# С самого сервера
nc -zv localhost 3478

# Снаружи — с другой машины (заменить IP)
nc -zv ВАШ_IP 3478
```

Проверить через браузер — открыть `about:webrtc` (Firefox) или `chrome://webrtc-internals` (Chrome) и убедиться что ICE-кандидаты типа `relay` присутствуют при звонке.

### 15.6 Как это работает в приложении

Фронтенд автоматически определяет сервер TURN по `window.location.hostname`:

```js
// TelemostView.vue — функция buildIceConfig()
// На localhost — только STUN (нет смысла в TURN при локальной разработке)
// На любом другом хосте — добавляется TURN на том же сервере, порт 3478
```

Если логин/пароль TURN были изменены в `turnserver.conf`, обновить их в [client/src/views/TelemostView.vue](client/src/views/TelemostView.vue) в функции `buildIceConfig()`:

```js
username:   'pulse',      // ← совпадает с user= в turnserver.conf
credential: 'pulse2024',  // ←
```

После изменения — пересобрать и загрузить фронтенд:

```bash
cd client
npm run build
scp -r dist/. root@<IP_сервера>:/var/www/pulse/
```

### 15.7 Обновление после перезагрузки сервера

coturn настроен как systemd-сервис и запустится автоматически. Проверить:

```bash
sudo systemctl is-enabled coturn   # должно быть: enabled
sudo systemctl status coturn
```

---

## 16. Частые проблемы

### "Connection refused" при открытии сайта

```bash
# Проверить что Vite запущен и слушает
ss -tlnp | grep 8000

# Проверить что порт открыт в firewall
sudo ufw status | grep 8000
```

### Браузер открывает сайт, но API не отвечает (ошибки в консоли)

```bash
# Проверить что backend запущен
ss -tlnp | grep 50501

# Проверить доступность API
curl http://localhost:50501/api/v1/auth/login -X POST -H 'Content-Type: application/json' -d '{}'

# Проверить VITE_API_BASE в .env.local
cat client/.env.local
```

### "CORS error" в браузере

Backend уже настроен с `origin("*")`. Если всё равно возникает:
- Убедиться что в `.env.local` нет лишнего слэша в конце URL
- Убедиться что запросы идут на правильный IP/порт

### Vite не видит переменную VITE_API_BASE

```bash
# Убедиться что файл называется именно .env.local (не .env или env.local)
ls -la client/.env*

# Перезапустить Vite после изменения .env файла (он не hot-reload конфиги)
```

### PostgreSQL не принимает подключения

```bash
# Проверить статус
sudo systemctl status postgresql

# Проверить pg_hba.conf
sudo grep -n "host" /etc/postgresql/*/main/pg_hba.conf

# Перезапустить после изменений
sudo systemctl restart postgresql
```

### Порт уже занят

```bash
# Найти процесс на порту
sudo ss -tlnp | grep 50501
# или
sudo lsof -i :50501

# Завершить процесс
kill -9 <PID>
```
