# Инструкция по развёртыванию Pulse

## Содержание

1. [Требования](#1-требования)
2. [Структура системы](#2-структура-системы)
3. [Подготовка базы данных](#3-подготовка-базы-данных)
4. [Сборка C++ сервера](#4-сборка-c-сервера)
5. [Первоначальная установка (генерация схемы БД)](#5-первоначальная-установка)
6. [Настройка клиента для удалённого доступа](#6-настройка-клиента)
7. [Запуск для локальной разработки](#7-локальный-запуск)
8. [Запуск с публичным IP (демонстрация)](#8-запуск-с-публичным-ip)
9. [Открытие портов на сервере](#9-открытие-портов)
10. [Запуск в фоне (screen / tmux)](#10-запуск-в-фоне)
11. [Быстрая шпаргалка](#11-быстрая-шпаргалка)
12. [Подключение через AmneziaWG (SSH-туннель)](#12-подключение-через-amneziawg-ssh-туннель)
13. [Настройка HTTPS через Nginx](#13-настройка-https-через-nginx)
14. [Частые проблемы](#14-частые-проблемы)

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

**Важно:** gRPC-порты (50502–50506) нужны только внутри сервера — backend сам к себе обращается через localhost. Снаружи открывать их не нужно. Пользователям нужны только **:50501** (API) и **:8000** (клиент).

---

## 3. Подготовка базы данных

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

## 4. Сборка C++ сервера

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

## 5. Первоначальная установка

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

## 6. Настройка клиента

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

## 7. Локальный запуск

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

## 8. Запуск с публичным IP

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

## 9. Открытие портов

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

### Проверить что порт доступен снаружи

```bash
# С другой машины / через онлайн-сервис
curl http://1.2.3.4:50501/api/v1/auth/login -X POST \
  -H 'Content-Type: application/json' -d '{}'

# Должен вернуть JSON (пусть даже с ошибкой) — не "connection refused"
```

---

## 10. Запуск в фоне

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

## 11. Быстрая шпаргалка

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

## 12. Подключение через AmneziaWG (SSH-туннель)


Если сервер хостится у провайдера без доступа к панели управления firewall (например, IT Garage), а подключение к нему настроено через AmneziaWG — используй SSH reverse tunnel.

### Требования

- На сервере в `/etc/ssh/sshd_config` должна быть строка `GatewayPorts yes`
- После изменения: `sudo systemctl restart sshd`

### Настройка

**Шаг 1. Обнови `client/.env.local` на локальной машине:**

```bash
echo 'VITE_API_BASE=http://<IP_сервера>:443/api/v1' > client/.env.local
```

**Шаг 2. Запусти backend и frontend на локальной машине:**

```bash
# Терминал 1
cd /home/kirill/Desktop/Diploma/build/bin && ./server
# → выбрать 2 (Start)

# Терминал 2
cd /home/kirill/Desktop/Diploma/client
npm run dev -- --host --port 8000
```

**Шаг 3. Создай SSH reverse tunnel (отдельный терминал):**

```bash
ssh -N \
  -R 0.0.0.0:80:localhost:8000 \
  -R 0.0.0.0:443:localhost:50501 \
  root@<IP_сервера>
```

Процесс должен висеть — это нормально. Туннель активен пока SSH-сессия открыта.

**Пользователи открывают:** `http://<IP_сервера>`

### Схема

```
Браузер → :80  на сервере → SSH-туннель → localhost:8000  (Vite,    локальная машина)
Браузер → :443 на сервере → SSH-туннель → localhost:50501 (Backend, локальная машина)
```

### Запуск туннеля в фоне (screen)

```bash
screen -S tunnel
ssh -N \
  -R 0.0.0.0:80:localhost:8000 \
  -R 0.0.0.0:443:localhost:50501 \
  root@<IP_сервера>
# Ctrl+A, затем D — выйти, туннель продолжает работать
```

---

## 13. Настройка HTTPS через Nginx

HTTPS реализуется через **Nginx как reverse proxy** с SSL-терминацией. Crow продолжает работать на localhost:50501 по обычному HTTP — снаружи он не виден. Nginx принимает HTTPS-запросы на порту 443 и перенаправляет их внутрь.

```
Браузер
  │
  │  HTTPS :443
  ▼
[Nginx] ── /api/* ──────────────► Crow HTTP :50501
  │
  └── /* (статика) ──────────────► dist/ (Vite build)
```

Два варианта сертификата:
- **Let's Encrypt** — бесплатно, автопродление, **требует домен**
- **Self-signed** — без домена, браузер показывает предупреждение (для демо/диплома приемлемо)

---

### 13.1 Установка Nginx

```bash
sudo apt update
sudo apt install -y nginx
sudo systemctl enable nginx
sudo systemctl start nginx
```

---

### 13.2 Сборка клиента (production build)

При HTTPS Vite dev-сервер не нужен — раздаём готовую статику через Nginx.

```bash
cd /home/kirill/Desktop/Diploma/client

# Указываем HTTPS-адрес API
echo 'VITE_API_BASE=https://ВАШ_ДОМЕН_ИЛИ_IP/api/v1' > .env.local

npm install
npm run build
# Результат: client/dist/
```

---

### 13.3 Вариант A — Let's Encrypt (с доменом)

#### Получить сертификат

```bash
sudo apt install -y certbot python3-certbot-nginx

# Заменить example.com на ваш реальный домен
sudo certbot --nginx -d example.com

# Certbot сам пропишет SSL в конфиг Nginx и настроит автопродление
```

#### Конфиг Nginx (`/etc/nginx/sites-available/pulse`)

```nginx
server {
    listen 80;
    server_name example.com;
    # Certbot добавит редирект на HTTPS автоматически
    return 301 https://$host$request_uri;
}

server {
    listen 443 ssl;
    server_name example.com;

    # Пути выставляет Certbot — не менять вручную
    ssl_certificate     /etc/letsencrypt/live/example.com/fullchain.pem;
    ssl_certificate_key /etc/letsencrypt/live/example.com/privkey.pem;
    include             /etc/letsencrypt/options-ssl-nginx.conf;
    ssl_dhparam         /etc/letsencrypt/ssl-dhparams.pem;

    # Статика Vue-клиента
    root /home/kirill/Desktop/Diploma/client/dist;
    index index.html;

    # SPA: все пути отдаём index.html (Vue Router разберётся сам)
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
```

```bash
# Активировать конфиг
sudo ln -s /etc/nginx/sites-available/pulse /etc/nginx/sites-enabled/
sudo nginx -t          # проверить синтаксис
sudo systemctl reload nginx
```

---

### 13.4 Вариант Б — Self-signed сертификат (без домена, только IP)

Используется когда домена нет, а HTTPS нужен для демонстрации.
Браузер покажет предупреждение «соединение не защищено» — нужно принять исключение.

```bash
# Создать самоподписанный сертификат на 365 дней
sudo mkdir -p /etc/nginx/ssl

sudo openssl req -x509 -nodes -days 365 -newkey rsa:2048 \
  -keyout /etc/nginx/ssl/pulse.key \
  -out    /etc/nginx/ssl/pulse.crt \
  -subj   "/C=RU/ST=Moscow/L=Moscow/O=Pulse/CN=pulse.local"
```

#### Конфиг Nginx (`/etc/nginx/sites-available/pulse`)

```nginx
server {
    listen 80;
    return 301 https://$host$request_uri;
}

server {
    listen 443 ssl;
    server_name _;   # принимать любой hostname / IP

    ssl_certificate     /etc/nginx/ssl/pulse.crt;
    ssl_certificate_key /etc/nginx/ssl/pulse.key;

    ssl_protocols       TLSv1.2 TLSv1.3;
    ssl_ciphers         HIGH:!aNULL:!MD5;

    # Статика Vue-клиента
    root /home/kirill/Desktop/Diploma/client/dist;
    index index.html;

    location / {
        try_files $uri $uri/ /index.html;
    }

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
```

```bash
sudo ln -s /etc/nginx/sites-available/pulse /etc/nginx/sites-enabled/
sudo nginx -t
sudo systemctl reload nginx
```

---

### 13.5 Открытие портов

```bash
sudo ufw allow 80/tcp    # HTTP (редирект на HTTPS)
sudo ufw allow 443/tcp   # HTTPS
# Порт 8000 больше не нужен снаружи — всё через Nginx:443
```

---

### 13.6 Запуск с HTTPS

```bash
# Только backend — Nginx раздаёт статику сам
cd /home/kirill/Desktop/Diploma/build/bin
./server
# → выбрать 2 (Start)

# Vite dev-сервер запускать НЕ нужно
```

Пользователи открывают: `https://ВАШ_ДОМЕН_ИЛИ_IP`

---

### 13.7 HTTPS + SSH-туннель (AmneziaWG)

Если сервер недоступен напрямую и используется туннель — Nginx поднимается **на удалённом сервере**, а туннели перенаправляются на него.

```
Браузер
  │ HTTPS :443
  ▼
[Удалённый сервер]
  Nginx :443 (SSL) → localhost:8080 (туннель API)
  Nginx :443 /*     → localhost:8081 (туннель статики, опционально)
```

**На локальной машине** — собрать клиент и запустить backend как обычно.

**SSH-туннель** (новая версия — API на отдельном порту, не 443):

```bash
ssh -N \
  -R 0.0.0.0:8080:localhost:50501 \
  -R 0.0.0.0:8081:localhost:8000 \
  root@<IP_сервера>
```

**Nginx на удалённом сервере** (`/etc/nginx/sites-available/pulse`):

```nginx
server {
    listen 80;
    return 301 https://$host$request_uri;
}

server {
    listen 443 ssl;
    server_name _;

    ssl_certificate     /etc/nginx/ssl/pulse.crt;
    ssl_certificate_key /etc/nginx/ssl/pulse.key;
    ssl_protocols       TLSv1.2 TLSv1.3;

    location /api/ {
        proxy_pass http://127.0.0.1:8080;
        proxy_http_version 1.1;
        proxy_set_header Host $host;
        proxy_read_timeout 60s;
    }

    location / {
        proxy_pass http://127.0.0.1:8081;
        proxy_http_version 1.1;
        proxy_set_header Host $host;
    }
}
```

**`.env.local` на локальной машине:**

```bash
echo 'VITE_API_BASE=https://<IP_сервера>/api/v1' > client/.env.local
```

---

### 13.8 Проверка

```bash
# Сертификат и редирект
curl -I http://localhost          # должен вернуть 301
curl -sk https://localhost/api/v1/auth/login \
  -X POST -H 'Content-Type: application/json' -d '{}' | head -c 100

# Просмотр сертификата
echo | openssl s_client -connect localhost:443 2>/dev/null | openssl x509 -noout -dates
```

---

## 14. Частые проблемы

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
