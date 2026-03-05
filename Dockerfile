FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
ENV VCPKG_ROOT=/opt/vcpkg
ENV VCPKG_OVERLAY_PORTS=/ports
# Установка системных зависимостей
RUN apt-get update && apt-get install -y \
    build-essential cmake g++ ninja-build git curl zip unzip tar libssl-dev pkg-config \
    && rm -rf /var/lib/apt/lists/*

# Установка vcpkg
RUN git clone https://github.com/microsoft/vcpkg.git $VCPKG_ROOT
RUN $VCPKG_ROOT/bootstrap-vcpkg.sh

# Копируем конфигурацию vcpkg ДО копирования всего кода (для кэширования)
COPY vcpkg.json vcpkg-configuration.json ./
COPY ports/ ./ports/

RUN $VCPKG_ROOT/vcpkg install --overlay-ports=./ports --clean-after-build

# Копируем остальной код
COPY . .

# Сборка
# Сборка
RUN mkdir -p build && cd build && \
    rm -f CMakeCache.txt && \ 
    cmake .. \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake \
    -G Ninja && \
    cmake --build .

CMD ["./build/main"]