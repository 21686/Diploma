cmake_minimum_required(VERSION 3.21)
project(Pulse)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# =======================================================
# Dependencies
# =======================================================

find_package(gRPC      CONFIG REQUIRED)
find_package(Protobuf  CONFIG REQUIRED)
find_package(Threads   REQUIRED)
find_package(clipp     CONFIG REQUIRED)
find_package(yaml-cpp  CONFIG REQUIRED)
find_package(GTest     REQUIRED)
find_package(errors    CONFIG REQUIRED)
find_package(kvalog    CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(jsoncpp   CONFIG REQUIRED)
find_package(libpqxx   REQUIRED CONFIG)
find_package(CURL      REQUIRED)
find_package(OpenSSL   REQUIRED)

# =======================================================
# Protobuf / gRPC code generation
# =======================================================

get_target_property(PROTOC_EXECUTABLE protobuf::protoc IMPORTED_LOCATION_RELEASE)
if(NOT PROTOC_EXECUTABLE)
    get_target_property(PROTOC_EXECUTABLE protobuf::protoc IMPORTED_LOCATION_DEBUG)
endif()

get_target_property(GRPC_CPP_PLUGIN_EXECUTABLE gRPC::grpc_cpp_plugin IMPORTED_LOCATION_RELEASE)
if(NOT GRPC_CPP_PLUGIN_EXECUTABLE)
    get_target_property(GRPC_CPP_PLUGIN_EXECUTABLE gRPC::grpc_cpp_plugin IMPORTED_LOCATION_DEBUG)
endif()

set(PROTO_BASE_DIR  "${CMAKE_SOURCE_DIR}/server/core/proto")
set(GENERATED_DIR   "${CMAKE_SOURCE_DIR}/generated")

file(GLOB_RECURSE ALL_PROTO_FILES "${PROTO_BASE_DIR}/*.proto")

function(add_grpc_proto PROTO_FILE OUTPUT_SUBDIR OUTPUT_FILENAME)
    get_filename_component(PROTO_PATH ${PROTO_FILE} ABSOLUTE)
    set(GEN_SUBDIR "${GENERATED_DIR}/${OUTPUT_SUBDIR}")

    set(PROTO_SOURCES "${GEN_SUBDIR}/${OUTPUT_FILENAME}.pb.cc")
    set(PROTO_HEADERS "${GEN_SUBDIR}/${OUTPUT_FILENAME}.pb.h")
    set(GRPC_SOURCES  "${GEN_SUBDIR}/${OUTPUT_FILENAME}.grpc.pb.cc")
    set(GRPC_HEADERS  "${GEN_SUBDIR}/${OUTPUT_FILENAME}.grpc.pb.h")

    add_custom_command(
        OUTPUT
            ${PROTO_SOURCES}
            ${PROTO_HEADERS}
            ${GRPC_SOURCES}
            ${GRPC_HEADERS}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${GEN_SUBDIR}
        COMMAND ${PROTOC_EXECUTABLE}
        ARGS
            --cpp_out=${GENERATED_DIR}
            --grpc_out=${GENERATED_DIR}
            --plugin=protoc-gen-grpc=${GRPC_CPP_PLUGIN_EXECUTABLE}
            --proto_path=${PROTO_BASE_DIR}
            ${PROTO_PATH}
        DEPENDS ${PROTO_PATH}
        COMMENT "Generating gRPC C++ code from ${PROTO_FILE}"
        VERBATIM
    )

    add_custom_target(generate_${OUTPUT_FILENAME} ALL
        DEPENDS
            ${PROTO_SOURCES}
            ${PROTO_HEADERS}
            ${GRPC_SOURCES}
            ${GRPC_HEADERS}
    )

    set(${OUTPUT_FILENAME}_SOURCES ${PROTO_SOURCES} ${GRPC_SOURCES} PARENT_SCOPE)
    set(${OUTPUT_FILENAME}_HEADERS ${PROTO_HEADERS} ${GRPC_HEADERS} PARENT_SCOPE)
endfunction()

set(GENERATED_SOURCES        "")
set(PROTO_GENERATION_TARGETS "")

foreach(PROTO_FILE ${ALL_PROTO_FILES})
    file(RELATIVE_PATH REL_PROTO_PATH "${PROTO_BASE_DIR}" "${PROTO_FILE}")
    get_filename_component(PROTO_DIR      "${REL_PROTO_PATH}" DIRECTORY)
    get_filename_component(PROTO_FILENAME "${REL_PROTO_PATH}" NAME_WE)

    add_grpc_proto("${PROTO_FILE}" "${PROTO_DIR}" "${PROTO_FILENAME}")

    list(APPEND GENERATED_SOURCES        ${${PROTO_FILENAME}_SOURCES})
    list(APPEND PROTO_GENERATION_TARGETS "generate_${PROTO_FILENAME}")
endforeach()

# =======================================================
# HTTP + gRPC server target
# =======================================================

add_executable(server
    # Entry point
    ${CMAKE_SOURCE_DIR}/server/core/main.cpp

    # Server lifecycle (signal handlers, shutdown flag definition)
    ${CMAKE_SOURCE_DIR}/server/core/server_on_off/on_off.cpp

    # Installation / first-run SQL generator
    ${CMAKE_SOURCE_DIR}/server/core/installation/sql_generator.cpp

    # Config loader utility
    ${CMAKE_SOURCE_DIR}/server/common/config_loader.cpp

    # Web layer
    ${CMAKE_SOURCE_DIR}/server/web_core/initialize_service/web_initialize.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/web_server/web_server.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/request_router/request_router.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/auth_service/auth_service.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/auth_service/password_hasher.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/services/profile_service/profile_service.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/messenger_service/messenger_service.cpp

    ${CMAKE_SOURCE_DIR}/server/web_core/mail_service/mail_service.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/mail_service/external_mail_stub.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/file_manager_service/file_manager_service.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/board_service/board_service.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/calendar_service/calendar_service.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/telemost_service/telemost_service.cpp
    # Protobuf / gRPC generated sources
    ${GENERATED_SOURCES}
)

if(PROTO_GENERATION_TARGETS)
    add_dependencies(server ${PROTO_GENERATION_TARGETS})
endif()

# ── Снижение пика оперативной памяти при компиляции ───────────────────────────
# -pipe: GCC использует каналы вместо временных файлов (меньше I/O overhead)
target_compile_options(server PRIVATE -pipe)

# Файлы с тяжёлыми header-only зависимостями (Crow, gRPC generated) компилируются
# без оптимизации — это резко снижает пик RAM при компиляции.
# Для финального Release-бинарника это не имеет значения: горячий путь — рантайм, не compile time.
set(MEMORY_HEAVY_SOURCES
    ${GENERATED_SOURCES}
    ${CMAKE_SOURCE_DIR}/server/web_core/web_server/web_server.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/request_router/request_router.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/initialize_service/web_initialize.cpp
)
set_source_files_properties(${MEMORY_HEAVY_SOURCES} PROPERTIES
    COMPILE_FLAGS "-O0"
)

target_include_directories(server PRIVATE
    # Core
    ${CMAKE_SOURCE_DIR}/server/core
    ${CMAKE_SOURCE_DIR}/server/core/installation
    ${CMAKE_SOURCE_DIR}/server/core/server_on_off

    # Common utilities (ConfigLoader, etc.)
    ${CMAKE_SOURCE_DIR}/server/common

    # Web layer
    ${CMAKE_SOURCE_DIR}/server/web_core
    ${CMAKE_SOURCE_DIR}/server/web_core/initialize_service
    ${CMAKE_SOURCE_DIR}/server/web_core/web_server
    ${CMAKE_SOURCE_DIR}/server/web_core/request_router
    ${CMAKE_SOURCE_DIR}/server/web_core/auth_service
    ${CMAKE_SOURCE_DIR}/server/web_core/profile_service
    ${CMAKE_SOURCE_DIR}/server/web_core/messenger_service
    ${CMAKE_SOURCE_DIR}/server/web_core/mail_service
    ${CMAKE_SOURCE_DIR}/server/web_core/file_manager_service
    ${CMAKE_SOURCE_DIR}/server/web_core/board_service
    ${CMAKE_SOURCE_DIR}/server/web_core/calendar_service
    ${CMAKE_SOURCE_DIR}/server/web_core/telemost_service

    # Crow (header-only)
    ${CMAKE_SOURCE_DIR}/extern/crow/include

    # Generated protobuf / gRPC headers
    ${GENERATED_DIR}
)

target_link_libraries(server PRIVATE
    gRPC::grpc++
    protobuf::libprotobuf
    errors::errors
    kvalog::kvalog
    nlohmann_json::nlohmann_json
    jsoncpp
    libpqxx::pqxx
    yaml-cpp::yaml-cpp
    Threads::Threads
    CURL::libcurl
    OpenSSL::Crypto
)

set_target_properties(server PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ── Copy config files to the build directory ──────────────────────────────────

set(CONFIG_SRC_DIR "${CMAKE_SOURCE_DIR}/server/core/configs")

foreach(CONFIG_FILE db_config.json grpc_config.json)
    add_custom_command(TARGET server POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CONFIG_SRC_DIR}/${CONFIG_FILE}"
            "$<TARGET_FILE_DIR:server>/${CONFIG_FILE}"
        COMMENT "Copying ${CONFIG_FILE} to build directory"
    )
endforeach()

# Generate web_config.json with the absolute path to the project-root storage
file(WRITE "${CMAKE_BINARY_DIR}/web_config.json"
    "{\n  \"port\": 8080,\n  \"storage_root\": \"${CMAKE_SOURCE_DIR}/storage\"\n}\n"
)

add_custom_command(TARGET server POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_BINARY_DIR}/web_config.json"
        "$<TARGET_FILE_DIR:server>/web_config.json"
    COMMENT "Copying generated web_config.json to build directory"
)

# Copy admin panel to build directory
add_custom_command(TARGET server POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:server>/admin"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/server/admin/index.html"
        "$<TARGET_FILE_DIR:server>/admin/index.html"
    COMMENT "Copying admin panel to build directory"
)

# ── Create storage directory structure at project root ─────────────────────────

file(WRITE "${CMAKE_BINARY_DIR}/test_storage_file.txt"
    "Тестовый файл файлового сервера Pulse.\n"
    "Создан автоматически при сборке проекта.\n"
)

add_custom_command(TARGET server POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_SOURCE_DIR}/storage/Общее"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_SOURCE_DIR}/storage/Тест"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_SOURCE_DIR}/storage/Вложения"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_BINARY_DIR}/test_storage_file.txt"
        "${CMAKE_SOURCE_DIR}/storage/Тест/test.txt"
    COMMENT "Creating storage directory structure at project root"
)

# =======================================================
# Standalone gRPC messenger server (отключён — запускается из main.cpp)
# =======================================================

# add_executable(messenger_server
#     ${CMAKE_SOURCE_DIR}/server/web_core/messenger_service/messenger_server_main.cpp
#     ${CMAKE_SOURCE_DIR}/server/web_core/messenger_service/messenger_service.cpp
#     ${CMAKE_SOURCE_DIR}/server/common/config_loader.cpp
#     ${GENERATED_SOURCES}
# )
#
# if(PROTO_GENERATION_TARGETS)
#     add_dependencies(messenger_server ${PROTO_GENERATION_TARGETS})
# endif()
#
# target_include_directories(messenger_server PRIVATE
#     ${CMAKE_SOURCE_DIR}/server/web_core/messenger_service
#     ${CMAKE_SOURCE_DIR}/server/core/server_on_off
#     ${CMAKE_SOURCE_DIR}/server/common
#     ${GENERATED_DIR}
# )
#
# target_link_libraries(messenger_server PRIVATE
#     gRPC::grpc++
#     protobuf::libprotobuf
#     errors::errors
#     kvalog::kvalog
#     nlohmann_json::nlohmann_json
#     libpqxx::pqxx
#     Threads::Threads
# )
#
# set_target_properties(messenger_server PROPERTIES
#     RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
# )

# =======================================================
# Tests
# =======================================================

# add_executable(tests
#     ${CMAKE_SOURCE_DIR}/tests/client_server_test.cpp
#     ${CMAKE_SOURCE_DIR}/tests/messenger_test.cpp
#     ${CMAKE_SOURCE_DIR}/server/web_core/messenger_service/messenger_service.cpp
#     ${CMAKE_SOURCE_DIR}/server/web_core/auth_service/auth_service.cpp
#     ${CMAKE_SOURCE_DIR}/server/common/ConfigLoader.cpp
#     ${GENERATED_SOURCES}
# )
#
# if(PROTO_GENERATION_TARGETS)
#     add_dependencies(tests ${PROTO_GENERATION_TARGETS})
# endif()
#
# target_include_directories(tests PRIVATE
#     ${GENERATED_DIR}
#     ${CMAKE_SOURCE_DIR}/server/web_core/messenger_service
#     ${CMAKE_SOURCE_DIR}/server/web_core/auth_service
#     ${CMAKE_SOURCE_DIR}/server/common
# )
#
# target_link_libraries(tests PRIVATE
#     GTest::gtest
#     GTest::gtest_main
#     gRPC::grpc++
#     protobuf::libprotobuf
#     errors::errors
#     kvalog::kvalog
#     nlohmann_json::nlohmann_json
#     libpqxx::pqxx
#     Threads::Threads
# )
#
# add_test(NAME pulse_tests COMMAND tests)

# =======================================================
# Installation rules  (cmake --install build  OR  cpack)
# =======================================================

# Default install prefix — platform-appropriate
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    if(WIN32)
        set(CMAKE_INSTALL_PREFIX "C:/Pulse" CACHE PATH "Installation prefix" FORCE)
    else()
        set(CMAKE_INSTALL_PREFIX "/opt/pulse" CACHE PATH "Installation prefix" FORCE)
    endif()
endif()

# ── Binary ────────────────────────────────────────────────────────────────────
install(TARGETS server
    RUNTIME DESTINATION bin
)

# ── Config templates ──────────────────────────────────────────────────────────
install(FILES
    "${CONFIG_SRC_DIR}/db_config.json"
    "${CONFIG_SRC_DIR}/grpc_config.json"
    DESTINATION .
)

# web_config.json: storage_root points to the platform's install directory
if(WIN32)
    set(_PKG_STORAGE_ROOT "C:/Pulse/storage")
else()
    set(_PKG_STORAGE_ROOT "/opt/pulse/storage")
endif()

set(_PKG_WEB_CONFIG "${CMAKE_BINARY_DIR}/web_config_package.json")
file(WRITE "${_PKG_WEB_CONFIG}"
    "{\n  \"port\": 50501,\n  \"storage_root\": \"${_PKG_STORAGE_ROOT}\"\n}\n"
)
install(FILES "${_PKG_WEB_CONFIG}"
    DESTINATION .
    RENAME web_config.json
)

# ── Admin panel ───────────────────────────────────────────────────────────────
install(FILES "${CMAKE_SOURCE_DIR}/server/admin/index.html"
    DESTINATION admin
)

# ── SQL schemas ───────────────────────────────────────────────────────────────
install(FILES
    "${CMAKE_SOURCE_DIR}/sql/mail_schema.sql"
    "${CMAKE_SOURCE_DIR}/sql/calendar_schema.sql"
    "${CMAKE_SOURCE_DIR}/sql/file_server_schema.sql"
    DESTINATION sql
)

# ── Setup wizard (web-based, runs on port 50500) ──────────────────────────────
install(PROGRAMS "${CMAKE_SOURCE_DIR}/packaging/setup.py"
    DESTINATION .
)
install(FILES "${CMAKE_SOURCE_DIR}/packaging/setup.html"
    DESTINATION .
)
install(FILES "${CMAKE_SOURCE_DIR}/packaging/pulse-admin.desktop"
    DESTINATION .
)

# ── Platform-specific scripts ─────────────────────────────────────────────────
if(WIN32)
    install(FILES
        "${CMAKE_SOURCE_DIR}/packaging/start.bat"
        "${CMAKE_SOURCE_DIR}/packaging/stop.bat"
        DESTINATION .
    )
else()
    install(PROGRAMS
        "${CMAKE_SOURCE_DIR}/packaging/start.sh"
        "${CMAKE_SOURCE_DIR}/packaging/stop.sh"
        DESTINATION .
    )
    # stdin fed to server.exe by the systemd unit ("2\n" → Start server)
    install(FILES "${CMAKE_SOURCE_DIR}/packaging/start_input.txt"
        DESTINATION .
    )
    # systemd unit lives at /opt/pulse/systemd/; postinst symlinks it to /etc/
    install(FILES "${CMAKE_SOURCE_DIR}/packaging/pulse-server.service"
        DESTINATION systemd
    )
endif()

# =======================================================
# CPack — common settings
# =======================================================

set(CPACK_PACKAGE_NAME                "pulse-server")
set(CPACK_PACKAGE_VENDOR              "Pulse")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Pulse Corporate System — Server")
set(CPACK_PACKAGE_VERSION_MAJOR       "1")
set(CPACK_PACKAGE_VERSION_MINOR       "0")
set(CPACK_PACKAGE_VERSION_PATCH       "0")
set(CPACK_PACKAGE_VERSION
    "${CPACK_PACKAGE_VERSION_MAJOR}.${CPACK_PACKAGE_VERSION_MINOR}.${CPACK_PACKAGE_VERSION_PATCH}")
set(CPACK_PACKAGE_CONTACT             "admin@pulse.local")
set(CPACK_SOURCE_GENERATOR            "")   # no source archives
set(CPACK_STRIP_FILES                 ON)   # strip debug symbols

# =======================================================
# CPack — Linux  (DEB + TGZ)
# =======================================================
if(NOT WIN32)
    set(CPACK_GENERATOR               "DEB;TGZ")
    set(CPACK_PACKAGING_INSTALL_PREFIX "/opt/pulse")

    set(CPACK_DEBIAN_PACKAGE_MAINTAINER   "Pulse Team <admin@pulse.local>")
    set(CPACK_DEBIAN_PACKAGE_SECTION      "net")
    set(CPACK_DEBIAN_PACKAGE_PRIORITY     "optional")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
    set(CPACK_DEBIAN_PACKAGE_DEPENDS
        "libstdc++6 (>= 12), libssl3 | libssl1.1, libpq5, docker.io | docker-ce")
    set(CPACK_DEBIAN_PACKAGE_RECOMMENDS
        "python3 (>= 3.9), python3-tk")
    set(CPACK_DEBIAN_PACKAGE_DESCRIPTION
        "Pulse Corporate System Server
 Pulse is a self-hosted corporate communication platform providing
 HTTP + gRPC services for messaging, mail, file management, task board
 (Kanban) and calendar. PostgreSQL is managed via Docker.
 .
 After installation a web-based setup wizard opens automatically at
 http://localhost:50500 — fill in database credentials and admin account,
 then the wizard initialises PostgreSQL and starts the server for you.")
    set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
        "${CMAKE_SOURCE_DIR}/packaging/postinst"
        "${CMAKE_SOURCE_DIR}/packaging/prerm"
        "${CMAKE_SOURCE_DIR}/packaging/postrm"
    )
endif()

# =======================================================
# CPack — Windows  (NSIS installer + ZIP)
# =======================================================
if(WIN32)
    set(CPACK_GENERATOR               "NSIS;ZIP")

    # NSIS install root + subdirectory → C:\Program Files\Pulse\
    set(CPACK_NSIS_INSTALL_ROOT       "$PROGRAMFILES64")
    set(CPACK_PACKAGE_INSTALL_DIRECTORY "Pulse")

    set(CPACK_NSIS_PACKAGE_NAME       "Pulse Server ${CPACK_PACKAGE_VERSION}")
    set(CPACK_NSIS_DISPLAY_NAME       "Pulse Corporate System Server")
    set(CPACK_NSIS_CONTACT            "admin@pulse.local")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_NSIS_MODIFY_PATH        OFF)

    # Start Menu shortcuts
    set(CPACK_NSIS_CREATE_ICONS_EXTRA
        "CreateShortCut '$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Start Pulse.lnk' \
'$INSTDIR\\\\start.bat'
         CreateShortCut '$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Stop Pulse.lnk'  \
'$INSTDIR\\\\stop.bat'")
    set(CPACK_NSIS_DELETE_ICONS_EXTRA
        "Delete '$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Start Pulse.lnk'
         Delete '$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\Stop Pulse.lnk'")

    # Post-install: create storage dirs, register Windows service, launch setup
    set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS
        "CreateDirectory '$INSTDIR\\\\storage'
         CreateDirectory '$INSTDIR\\\\storage\\\\General'
         CreateDirectory '$INSTDIR\\\\storage\\\\Attachments'
         ExecWait 'sc.exe create PulseServer \
binPath= \\\"$INSTDIR\\\\bin\\\\server.exe\\\" \
start= demand DisplayName= \\\"Pulse Server\\\"'
         Exec 'pythonw.exe \\\"$INSTDIR\\\\setup.py\\\"'")

    # Pre-uninstall: stop and remove the Windows service
    set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS
        "ExecWait 'sc.exe stop   PulseServer'
         ExecWait 'sc.exe delete PulseServer'")
endif()

include(CPack)