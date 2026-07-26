include(FetchContent)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG 52eb8108c5bdec04579160ae17225d66034bd723
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(googletest)

add_executable(
    relay_tests
    address_resolver_test.cpp
    common_test.cpp
    connection_error_test.cpp
    connector_integration_test.cpp
    connector_test.cpp
    network_policy_test.cpp
    relay_config_test.cpp
    relay_test.cpp
    socket_test.cpp
    socket_io_test.cpp
    socks5_auth_test.cpp
    socks5_client_test.cpp
    socks5_connect_test.cpp
    socks5_integration_test.cpp
    socks5_reply_test.cpp
    upstream_test.cpp
)
target_link_libraries(relay_tests PRIVATE relay_core GTest::gtest_main)
configure_project_target(relay_tests)

include(GoogleTest)
gtest_discover_tests(
    relay_tests
    DISCOVERY_TIMEOUT 10
    PROPERTIES TIMEOUT 5
)
