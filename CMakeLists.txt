cmake_minimum_required(VERSION 3.14)

project(mptcp_socks5_relay LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_library(relay_core
    src/common.cpp
    src/entry_mode.cpp
    src/exit_mode.cpp
    src/socket.cpp
    src/socket_io.cpp
    src/socks5.cpp
    src/socks5_client.cpp
)

target_include_directories(relay_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(relay_core PUBLIC Threads::Threads)
target_compile_options(relay_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(mptcp_proxy src/main.cpp)
target_link_libraries(mptcp_proxy PRIVATE relay_core)
target_compile_options(mptcp_proxy PRIVATE -Wall -Wextra -Wpedantic)

include(CTest)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
