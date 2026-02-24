# Diploma
Клиент-серверное приложение по реализации деловых коммуникаций внутри компании

README: Установка и настройка окружения для проекта Pulse
Pulse — клиент-серверное приложение для корпоративных коммуникаций (внутренняя почта, мессенджер, документооборот).
Стек: C++23, gRPC, vcpkg, CMake, Ninja, Docker.
Требования

    ОС: Linux (Ubuntu 22.04+), Windows (с WSL2) или macOS
    Docker Desktop (на Windows/macOS) или Docker Engine + Docker Compose Plugin (на Linux)
    Доступ в интернет (для загрузки зависимостей)

Быстрый старт
git clone https://github.com/yourname/pulse.git
cd pulse
docker compose up --build
После сборки:

    Сервер запустится на порту 50501
    SQL-схема будет сгенерирована в ./output/schema.sql

Подробная инструкция по настройке

    Установка Docker

Ubuntu / Debian
Обновление системы
sudo apt update
Установка зависимостей
sudo apt install ca-certificates curl gnupg lsb-release
Добавление GPG-ключа Docker
sudo mkdir -p /etc/apt/keyrings
curl -fsSL https://download.docker.com/linux/ubuntu/gpg | sudo gpg --dearmor -o /etc/apt/keyrings/docker.gpg
Добавление репозитория
echo "deb [arch=(dpkg−−print−architecture)signed−by=/etc/apt/keyrings/docker.gpg]https://download.docker.com/linux/ubuntu
(dpkg−−print−architecture)signed−by=/etc/apt/keyrings/docker.gpg]https://download.docker.com/linux/ubuntu(lsb_release -cs) stable" | sudo tee /etc/apt/sources.list.d/docker.list > /dev/null
Установка Docker
sudo apt update
sudo apt install docker-ce docker-ce-cli containerd.io docker-compose-plugin
Добавление пользователя в группу docker
sudo usermod -aG docker $USER
Важно! После выполнения usermod выйдите из системы и зайдите снова, чтобы изменения вступили в силу.
Windows

    Установите Docker Desktop for Windows
    Включите WSL2 (рекомендуется)
    Убедитесь, что в настройках выбран режим Linux Containers

macOS

    Установите Docker Desktop for Mac
    Запустите приложение — CLI будет доступен автоматически
    Структура проекта

pulse/
├── CMakeLists.txt
├── vcpkg.json                 # Зависимости через vcpkg manifest
├── vcpkg-configuration.json   # Overlay-порты (errors, kvalog)
├── ports/                     # Локальные порты vcpkg
│   ├── errors/
│   └── kvalog/
├── deps/                      # Исходники собственных библиотек
│   ├── errors/
│   └── kvalog/
├── src/
│   ├── installation/          # Генератор SQL-схемы
│   ├── server_manager/        # gRPC-сервер
│   └── core/                  # Общая логика
├── Dockerfile
└── docker-compose.yml

    Сборка и запуск

Вариант A: Через Docker Compose (рекомендуется)
Сборка и запуск всех сервисов
docker compose up --build
Запуск в фоне
docker compose up --build -d
Остановка
docker compose down
Вариант B: Вручную через Docker
Сборка образа
docker build -t pulse .
Запуск контейнера
docker run --rm -p 50501:50501 -v $(pwd)/output:/app/output pulse

    Файлы конфигурации vcpkg

vcpkg.json
{
  "name": "pulse",
  "version-string": "0.1.0",
  "dependencies": [
    "grpc",
    "protobuf",
    "jsoncpp",
    "gtest",
    "errors",
    "kvalog"
  ]
}
vcpkg-configuration.json
{
  "registries": [
    {
      "kind": "filesystem",
      "path": "ports",
      "packages": ["errors", "kvalog"]
    }
  ],
  "default-registry": {
    "kind": "git",
    "repository": "https://github.com/microsoft/vcpkg",
    "baseline": "195276f71622bc41392db5c5c5c5141c95ff9a36"
  }
}
Обязательно: папка ports/ должна содержать подкаталоги errors/ и kvalog/ с файлами portfile.cmake и vcpkg.json.

    Решение частых проблем

❌ permission denied while trying to connect to the Docker daemon socket
→ Вы не добавили пользователя в группу docker. Выполните:
sudo usermod -aG docker $USER
и перезайдите в систему.
❌ /ports: not found или /vcpkg-configuration.json: not found
→ Убедитесь, что файлы ports/, vcpkg.json и vcpkg-configuration.json находятся в корне проекта.
❌ Could not find zip
→ В Dockerfile добавьте zip в список устанавливаемых пакетов:
RUN apt-get install -y ... zip unzip tar ...
Выходные данные

    Сгенерированный SQL-скрипт: ./output/schema.sql
    Логи сервера: выводятся в терминал (или docker compose logs)

Локальная разработка (без Docker)
Если вы хотите собирать проект локально:
Установите vcpkg
git clone https://github.com/microsoft/vcpkg.git
export VCPKG_ROOT=$(pwd)/vcpkg
Соберите зависимости
./vcpkg/bootstrap-vcpkg.sh
./vcpkg/vcpkg install --clean-after-build
Сборка проекта
mkdir build && cd build
cmake .. -DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake -G Ninja
cmake --build .
Лицензия
© 2026 Kirill Maltsev
Дипломный проект по теме «Клиент-серверное приложение по реализации деловых коммуникаций внутри компании».

sudo docker compose up --build




sudo docker build -t pulse .