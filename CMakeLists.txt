cmake_minimum_required(VERSION 3.14)

project(mptcp_socks5_relay LANGUAGES CXX)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/.llvm-version" LLVM_TOOLCHAIN_VERSION LIMIT_COUNT 1)
string(STRIP "${LLVM_TOOLCHAIN_VERSION}" LLVM_TOOLCHAIN_VERSION)
if(NOT LLVM_TOOLCHAIN_VERSION MATCHES "^[0-9]+$")
    message(FATAL_ERROR ".llvm-version must contain one LLVM major version")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(
    ENABLE_SANITIZERS
    "Enable AddressSanitizer and UndefinedBehaviorSanitizer"
    OFF
)
option(ENABLE_CLANG_TIDY "Run clang-tidy while compiling project targets" OFF)
option(ENABLE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

if(ENABLE_SANITIZERS)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        add_compile_options(
            -fsanitize=address,undefined
            -fno-omit-frame-pointer
        )
        add_link_options(-fsanitize=address,undefined)
    else()
        message(FATAL_ERROR "Sanitizers are only configured for GCC and Clang")
    endif()
endif()

if(ENABLE_CLANG_TIDY)
    set(
        CLANG_TIDY_COMMAND
        "clang-tidy-${LLVM_TOOLCHAIN_VERSION}"
        CACHE STRING
        "clang-tidy executable name"
    )
    find_program(CLANG_TIDY_EXECUTABLE NAMES "${CLANG_TIDY_COMMAND}" REQUIRED)
endif()

function(configure_project_target target)
    target_compile_options("${target}" PRIVATE -Wall -Wextra -Wpedantic)

    if(ENABLE_WARNINGS_AS_ERRORS)
        target_compile_options("${target}" PRIVATE -Werror)
    endif()

    if(ENABLE_CLANG_TIDY)
        set_target_properties(
            "${target}"
            PROPERTIES CXX_CLANG_TIDY "${CLANG_TIDY_EXECUTABLE}"
        )
    endif()
endfunction()

find_package(Threads REQUIRED)

add_library(relay_core
    src/common.cpp
    src/connection.cpp
    src/entry_mode.cpp
    src/exit_mode.cpp
    src/network_policy.cpp
    src/relay_config.cpp
    src/socket.cpp
    src/socket_io.cpp
    src/socks5.cpp
    src/socks5_client.cpp
    src/upstream.cpp
)

target_include_directories(relay_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(relay_core PUBLIC Threads::Threads)
configure_project_target(relay_core)

add_executable(mptcp_proxy src/main.cpp)
target_link_libraries(mptcp_proxy PRIVATE relay_core)
configure_project_target(mptcp_proxy)

include(CTest)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
