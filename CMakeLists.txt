cmake_minimum_required(VERSION 3.27)
project(diploma_db_gen LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /WX)
else()
    add_compile_options(-Wall -Wextra -Werror -pedantic)
endif()


find_package(gRPC CONFIG REQUIRED)
find_package(Protobuf CONFIG REQUIRED)
find_package(Threads REQUIRED)
find_package(GTest REQUIRED)
find_package(errors CONFIG REQUIRED)
find_package(jsoncpp REQUIRED)

set(SOURCES
    main.cpp
    sql_generator.cpp
)

# Заголовки (для IDE)
set(HEADERS
    sql_generator.hpp
    errors.hpp  # если лежит рядом; иначе укажи include path
)

# Исполняемый файл
add_executable(db_gen ${SOURCES} ${HEADERS})

# Линковка
target_link_libraries(db_gen PRIVATE jsoncpp_lib)

target_include_directories(db_gen PRIVATE .)

set(CMAKE_GENERATOR "Ninja")