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
find_package(jsoncpp   CONFIG REQUIRED)
find_package(libpqxx   REQUIRED CONFIG)

# =======================================================
# Protobuf / gRPC code generation
# =======================================================

# Locate protoc and grpc_cpp_plugin executables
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

# Discover all .proto files under proto/
file(GLOB_RECURSE ALL_PROTO_FILES "${PROTO_BASE_DIR}/*.proto")

# -------------------------------------------------------
# Helper: generate .pb.cc / .grpc.pb.cc from a .proto file
# Usage: add_grpc_proto(<abs-proto-path> <output-subdir> <base-filename>)
# After the call the following variables are set in PARENT_SCOPE:
#   <base-filename>_SOURCES  — .pb.cc + .grpc.pb.cc
#   <base-filename>_HEADERS  — .pb.h  + .grpc.pb.h
# -------------------------------------------------------
function(add_grpc_proto PROTO_FILE OUTPUT_SUBDIR OUTPUT_FILENAME)
    get_filename_component(PROTO_PATH ${PROTO_FILE} ABSOLUTE)

    message(STATUS "Proto path: ${PROTO_PATH}")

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

# -------------------------------------------------------
# Run the generator for every discovered .proto
# -------------------------------------------------------
set(GENERATED_SOURCES        "")
set(PROTO_GENERATION_TARGETS "")

foreach(PROTO_FILE ${ALL_PROTO_FILES})
    file(RELATIVE_PATH REL_PROTO_PATH "${PROTO_BASE_DIR}" "${PROTO_FILE}")

    get_filename_component(PROTO_DIR      "${REL_PROTO_PATH}" DIRECTORY)
    get_filename_component(PROTO_FILENAME "${REL_PROTO_PATH}" NAME_WE)

    add_grpc_proto("${PROTO_FILE}" "${PROTO_DIR}" "${PROTO_FILENAME}")

    list(APPEND GENERATED_SOURCES        ${${PROTO_FILENAME}_SOURCES})
    list(APPEND PROTO_GENERATION_TARGETS "generate_${PROTO_FILENAME}")

    message(STATUS "Added proto target: generate_${PROTO_FILENAME} from ${REL_PROTO_PATH}")
endforeach()

# =======================================================
# Server Target
# =======================================================

# add_executable(server
#     ${CMAKE_SOURCE_DIR}/server/server.cpp
#     ${CMAKE_SOURCE_DIR}/server/command_handler.cpp
#     ${CMAKE_SOURCE_DIR}/server/database_manager.cpp
#     ${CMAKE_SOURCE_DIR}/server/heater_controller.cpp
#     ${CMAKE_SOURCE_DIR}/server/communication_monitor.cpp
#     ${CMAKE_SOURCE_DIR}/server/ui_interface.cpp
#     ${CMAKE_SOURCE_DIR}/server/config_loader.cpp
#     ${CMAKE_SOURCE_DIR}/server/log_processor.cpp
#     ${CMAKE_SOURCE_DIR}/server/web_interface.cpp
#     ${GENERATED_SOURCES}
# )

# if(PROTO_GENERATION_TARGETS)
#     add_dependencies(server ${PROTO_GENERATION_TARGETS})
# endif()

# target_include_directories(server PRIVATE
#     ${CMAKE_SOURCE_DIR}/server
#     ${CMAKE_SOURCE_DIR}/common
#     ${GENERATED_DIR}
# )

# target_link_libraries(server PRIVATE
#     gRPC::grpc++
#     protobuf::libprotobuf
#     Threads::Threads
#     errors::errors
#     kvalog::kvalog
#     yaml-cpp::yaml-cpp
#     JSONCpp::jsoncpp
# )

# # Copy server config file to build directory
# add_custom_command(TARGET server POST_BUILD
#     COMMAND ${CMAKE_COMMAND} -E copy_if_different
#         ${CMAKE_SOURCE_DIR}/configs/server-config.yaml
#         $<TARGET_FILE_DIR:server>/server-config.yaml
#     COMMENT "Copying server config file to build directory"
# )

# =======================================================
# Client Target
# =======================================================

# add_executable(client 
#     ${CMAKE_SOURCE_DIR}/client/src/client.cpp
#     #${CMAKE_SOURCE_DIR}/client/src/cli_parser.cpp
#     #${CMAKE_SOURCE_DIR}/client/src/command_executor.cpp
#     #${CMAKE_SOURCE_DIR}/client/src/ui_handler.cpp
#     #${CMAKE_SOURCE_DIR}/client/src/data_visualizer.cpp
#     #${CMAKE_SOURCE_DIR}/client/src/config_parser.cpp
#     #${CMAKE_SOURCE_DIR}/client/src/web_client.cpp
#     #${CMAKE_SOURCE_DIR}/client/src/log_viewer.cpp
#     ${GENERATED_SOURCES}
# )

# target_include_directories(client PRIVATE
#     ${GENERATED_DIR}
#     ${CMAKE_SOURCE_DIR}/client/include 
#     ${CMAKE_SOURCE_DIR}/common
# )

# target_link_libraries(client PRIVATE
#     gRPC::grpc++
#     protobuf::libprotobuf
#     Threads::Threads
#     clipp::clipp
#     errors::errors
#     kvalog::kvalog
#     yaml-cpp::yaml-cpp
#     JSONCpp::jsoncpp
# )

# if(PROTO_GENERATION_TARGETS)
#     add_dependencies(client ${PROTO_GENERATION_TARGETS})
# endif()

# # Copy client config file to build directory
# add_custom_command(TARGET client POST_BUILD
#     COMMAND ${CMAKE_COMMAND} -E copy_if_different
#         ${CMAKE_SOURCE_DIR}/configs/client-config.yaml
#         $<TARGET_FILE_DIR:client>/client-config.yaml
#     COMMENT "Copying client config file to build directory"
# )

# # Place binaries in bin directory
# set_target_properties(server client PROPERTIES
#     RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
# )

# =======================================================
# Tests Target
# =======================================================

# add_executable(tests
#     ${CMAKE_SOURCE_DIR}/tests/client_server_test.cpp
#     ${CMAKE_SOURCE_DIR}/tests/heater_control_test.cpp
#     ${CMAKE_SOURCE_DIR}/tests/database_test.cpp
#     ${CMAKE_SOURCE_DIR}/tests/command_parser_test.cpp
#     ${CMAKE_SOURCE_DIR}/client/src/cli_parser.cpp
#     ${CMAKE_SOURCE_DIR}/client/src/command_executor.cpp
#     ${CMAKE_SOURCE_DIR}/client/src/config_parser.cpp
#     ${CMAKE_SOURCE_DIR}/server/command_handler.cpp
#     ${CMAKE_SOURCE_DIR}/server/database_manager.cpp
#     ${CMAKE_SOURCE_DIR}/server/heater_controller.cpp
#     ${GENERATED_SOURCES}  
# )

# target_include_directories(tests PRIVATE
#     ${GENERATED_DIR}
#     ${CMAKE_SOURCE_DIR}/client/src
#     ${CMAKE_SOURCE_DIR}/client/include
#     ${CMAKE_SOURCE_DIR}/server
#     ${CMAKE_SOURCE_DIR}/tests 
#     ${CMAKE_SOURCE_DIR}/common
# )

# target_link_libraries(tests PRIVATE
#     GTest::gtest
#     GTest::gtest_main
#     gRPC::grpc++
#     protobuf::libprotobuf
#     Threads::Threads
#     clipp::clipp
#     errors::errors
#     kvalog::kvalog
#     yaml-cpp::yaml-cpp
#     JSONCpp::jsoncpp
# )

# add_test(NAME client_tests COMMAND tests)

# # Copy config files to test directory
# add_custom_command(TARGET tests POST_BUILD
#     COMMAND ${CMAKE_COMMAND} -E copy_if_different
#         ${CMAKE_SOURCE_DIR}/configs/client-config.yaml
#         $<TARGET_FILE_DIR:tests>/client-config.yaml
#     COMMAND ${CMAKE_COMMAND} -E copy_if_different
#         ${CMAKE_SOURCE_DIR}/configs/server-config.yaml
#         $<TARGET_FILE_DIR:tests>/server-config.yaml
#     COMMENT "Copying config files to test directory"
# )

# =======================================================
# Database Schema Generator Target
# =======================================================
# HTTP server target  (Crow + auth + messenger + SQL gen)
# =======================================================

add_executable(server
    # Entry point
    ${CMAKE_SOURCE_DIR}/server/core/main.cpp

    # Installation / first-run SQL generator
    ${CMAKE_SOURCE_DIR}/server/core/installation/sql_generator.cpp

    # Web layer
    ${CMAKE_SOURCE_DIR}/server/web_core/initialize_service/web_initialize.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/web_server/web_server.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/request_router/request_router.cpp
    ${CMAKE_SOURCE_DIR}/server/web_core/auth_service/auth_service.cpp

    # Messenger HTTP→gRPC bridge
    ${CMAKE_SOURCE_DIR}/server/web_core/messenger_service/messenger_service.cpp

    # Protobuf / gRPC generated sources
    ${GENERATED_SOURCES}
)

# server depends on all proto generation targets
if(PROTO_GENERATION_TARGETS)
    add_dependencies(server ${PROTO_GENERATION_TARGETS})
endif()

target_include_directories(server PRIVATE
    # Core
    ${CMAKE_SOURCE_DIR}/server/core
    ${CMAKE_SOURCE_DIR}/server/core/installation

    # Web layer
    ${CMAKE_SOURCE_DIR}/server/web_core
    ${CMAKE_SOURCE_DIR}/server/web_core/initialize_service
    ${CMAKE_SOURCE_DIR}/server/web_core/web_server
    ${CMAKE_SOURCE_DIR}/server/web_core/request_router
    ${CMAKE_SOURCE_DIR}/server/web_core/auth_service
    ${CMAKE_SOURCE_DIR}/server/web_core/messenger_service

    # Common / shared headers
    ${CMAKE_SOURCE_DIR}/server/server_manager
    ${CMAKE_SOURCE_DIR}/common

    # Crow (header-only, adjust path if installed via vcpkg)
    ${CMAKE_SOURCE_DIR}/extern/crow/include
    # Generated protobuf / gRPC headers
    ${GENERATED_DIR}
)

target_link_libraries(server PRIVATE
    # gRPC + Protobuf
    gRPC::grpc++
    protobuf::libprotobuf

    # Project libraries
    errors::errors
    kvalog::kvalog

    # Storage
    libpqxx::pqxx

    # Misc
    yaml-cpp::yaml-cpp
    JsonCpp::JsonCpp
    Threads::Threads
)

set_target_properties(server PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# Copy DB config to build dir
add_custom_command(TARGET server POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/server/core/configs/db_config.json
        $<TARGET_FILE_DIR:server>/db_config.json
    COMMENT "Copying database config to build directory"
)

# =======================================================
# gRPC messenger server target  (standalone process)
# =======================================================
# Runs on localhost:50501 and is called by the HTTP server via gRPC.
# Start it independently before (or alongside) the HTTP server.

add_executable(messenger_server
    ${CMAKE_SOURCE_DIR}/server/web_core/messenger_service/messenger_service.cpp
    ${GENERATED_SOURCES}
)

if(PROTO_GENERATION_TARGETS)
    add_dependencies(messenger_server ${PROTO_GENERATION_TARGETS})
endif()

# Provide a minimal main() that calls RunMessengerServer()
target_compile_definitions(messenger_server PRIVATE MESSENGER_SERVER_MAIN)

target_include_directories(messenger_server PRIVATE
    ${CMAKE_SOURCE_DIR}/server/web_core/messenger_service
    ${CMAKE_SOURCE_DIR}/common
    ${GENERATED_DIR}
)

target_link_libraries(messenger_server PRIVATE
    gRPC::grpc++
    protobuf::libprotobuf
    errors::errors
    kvalog::kvalog
    libpqxx::pqxx
    Threads::Threads
)

set_target_properties(messenger_server PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# =======================================================
# Tests target
# =======================================================

# add_executable(tests
#     ${CMAKE_SOURCE_DIR}/tests/client_server_test.cpp
#     ${CMAKE_SOURCE_DIR}/tests/messenger_test.cpp
#     ${CMAKE_SOURCE_DIR}/server/web_core/messenger_service/messenger_service.cpp
#     ${CMAKE_SOURCE_DIR}/server/web_core/auth_service/auth_service.cpp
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
#     ${CMAKE_SOURCE_DIR}/common
# )
#
# target_link_libraries(tests PRIVATE
#     GTest::gtest
#     GTest::gtest_main
#     gRPC::grpc++
#     protobuf::libprotobuf
#     errors::errors
#     kvalog::kvalog
#     libpqxx::pqxx
#     Threads::Threads
# )
#
# add_test(NAME pulse_tests COMMAND tests)