# ─────────────────────────────────────────────────────────────────────────────
# CMakeLists.txt — Updated untuk cpp-httplib + Boost.Beast
# ─────────────────────────────────────────────────────────────────────────────
cmake_minimum_required(VERSION 3.16)
project(mainan-bot VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ─── Dependencies ───

# DPP (Discord C++ library)
find_package(DPP REQUIRED)

# Boost (Beast + Asio untuk async streaming)
find_package(Boost 1.74 REQUIRED COMPONENTS system)

# OpenSSL (untuk HTTPS)
find_package(OpenSSL REQUIRED)

# nlohmann_json
find_package(nlohmann_json QUIET)
if(NOT nlohmann_json_FOUND)
    include(FetchContent)
    FetchContent_Declare(
        nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG v3.11.3
    )
    FetchContent_MakeAvailable(nlohmann_json)
endif()

# cpp-httplib — Fetch dari source.
# HTTPLIB_COMPILE diset ON supaya httplib di-build sebagai static library
# (menghindari masalah multiple-definition di header-only mode lintas banyak TU).
set(HTTPLIB_COMPILE ON CACHE BOOL "Compile httplib as a library")
set(HTTPLIB_REQUIRE_OPENSSL ON CACHE BOOL "Require OpenSSL for httplib")

include(FetchContent)
FetchContent_Declare(
    cpp_httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG v0.15.3
)
FetchContent_MakeAvailable(cpp_httplib)

# ─── Source Files ───
# CATATAN: source/lib/http_client.cpp TIDAK dimasukkan karena sudah
# diganti oleh lib/http_client.cpp. File lama dikosongkan sebagai stub.

set(SOURCES
    source/main.cpp

    # Library modules (existing)
    source/lib/handler.cpp
    source/lib/cooldown.cpp
    source/lib/regsvr.cpp
    source/lib/config.cpp
    source/lib/xml_parser.cpp

    # New: cpp-httplib based HTTP client
    lib/http_client.cpp
    lib/http_proxy.cpp

    # New: Boost.Beast async streaming engine
    lib/async_stream.cpp

    # New: Sidecar bridge module
    modules/sidecar_bridge.cpp

    # New: HTTP handler utilities
    packet/http_handler.cpp

    # Commands
    source/commands/bot.cpp
    source/commands/msg/menu.cpp
    source/commands/msg/dev.cpp
    source/commands/features/music/queue.cpp
    source/commands/features/music/music_queue.cpp
    source/commands/features/music/pause.cpp
    source/commands/features/music/resume.cpp
    source/commands/features/music/stop.cpp
    source/commands/features/music/exit.cpp
    source/commands/features/music/list.cpp
    source/commands/features/music/remove.cpp
    source/commands/features/music/remove_management.cpp
    source/commands/features/music/repeat.cpp
    source/commands/features/music/repeatall.cpp
    source/commands/features/music/delete_cmd.cpp
    source/commands/features/music/autoleave.cpp
    source/commands/features/education/latex.cpp
    source/commands/features/education/scholars.cpp
    source/commands/features/role_management/mention_role.cpp
)

add_executable(${PROJECT_NAME} ${SOURCES})

# ─── Include Directories ───

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/source
    ${CMAKE_SOURCE_DIR}/lib
    ${CMAKE_SOURCE_DIR}/modules
    ${CMAKE_SOURCE_DIR}/packet
    ${DPP_INCLUDE_DIR}
    ${Boost_INCLUDE_DIRS}
)

# ─── Compile Definitions ───
# CPPHTTPLIB_OPENSSL_SUPPORT HARUS defined di semua TU yang include httplib.h
target_compile_definitions(${PROJECT_NAME} PRIVATE
    CPPHTTPLIB_OPENSSL_SUPPORT
    BOOST_ASIO_NO_DEPRECATED
)

# ─── Link Libraries ───
# httplib::httplib dari FetchContent (compiled mode = static lib)
target_link_libraries(${PROJECT_NAME} PRIVATE
    dpp
    httplib::httplib
    Boost::system
    OpenSSL::SSL
    OpenSSL::Crypto
    nlohmann_json::nlohmann_json
    pthread
)

# ─── Copy config ───
configure_file(${CMAKE_SOURCE_DIR}/api.conf ${CMAKE_BINARY_DIR}/api.conf COPYONLY)