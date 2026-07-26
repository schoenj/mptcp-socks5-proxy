#include "support/socket_test_fixture.h"
#include "upstream.h"

#include <cstdint>
#include <gtest/gtest.h>
#include <string>
#include <thread>
#include <vector>

class HttpUpstreamTest : public SocketTestFixture
{
};

TEST_F(HttpUpstreamTest, EstablishesConnectTunnel)
{
    std::thread server([&] {
        const std::string expected = "CONNECT example.com:443 HTTP/1.1\r\nHost: example.com:443\r\n"
                                     "Proxy-Connection: Keep-Alive\r\n\r\n";
        const auto received = readFromClient(expected.size());
        EXPECT_EQ(std::string(received.begin(), received.end()), expected);
        const std::string response = "HTTP/1.1 200 Connection established\r\n\r\n";
        sendToClient(std::vector<std::uint8_t>(response.begin(), response.end()));
    });

    const ConnectionError result = perform_http_connect(clientSocket(), {"example.com", 443});
    server.join();

    EXPECT_EQ(result, ConnectionError::none);
}

TEST_F(HttpUpstreamTest, FormatsIpv6Authority)
{
    std::thread server([&] {
        const std::string expected =
            "CONNECT [2001:db8::1]:443 HTTP/1.1\r\nHost: [2001:db8::1]:443\r\n"
            "Proxy-Connection: Keep-Alive\r\n\r\n";
        const auto received = readFromClient(expected.size());
        EXPECT_EQ(std::string(received.begin(), received.end()), expected);
        const std::string response = "HTTP/1.1 200 OK\r\n\r\n";
        sendToClient(std::vector<std::uint8_t>(response.begin(), response.end()));
    });

    const ConnectionError result = perform_http_connect(clientSocket(), {"2001:db8::1", 443});
    server.join();

    EXPECT_EQ(result, ConnectionError::none);
}

TEST_F(HttpUpstreamTest, SendsBasicAuthentication)
{
    std::thread server([&] {
        const std::string expected = "CONNECT example.com:443 HTTP/1.1\r\nHost: example.com:443\r\n"
                                     "Proxy-Authorization: Basic cmVsYXk6c2VjcmV0\r\n"
                                     "Proxy-Connection: Keep-Alive\r\n\r\n";
        const auto received = readFromClient(expected.size());
        EXPECT_EQ(std::string(received.begin(), received.end()), expected);
        const std::string response = "HTTP/1.1 200 Connection established\r\n\r\n";
        sendToClient(std::vector<std::uint8_t>(response.begin(), response.end()));
    });

    const ConnectionError result =
        perform_http_connect(clientSocket(), {"example.com", 443}, {"relay", "secret"});
    server.join();

    EXPECT_EQ(result, ConnectionError::none);
}

TEST_F(HttpUpstreamTest, MapsForbiddenResponse)
{
    std::thread server([&] {
        const std::string request = "CONNECT example.com:443 HTTP/1.1\r\nHost: example.com:443\r\n"
                                    "Proxy-Connection: Keep-Alive\r\n\r\n";
        readFromClient(request.size());
        const std::string response = "HTTP/1.1 403 Forbidden\r\n\r\n";
        sendToClient(std::vector<std::uint8_t>(response.begin(), response.end()));
    });

    const ConnectionError result = perform_http_connect(clientSocket(), {"example.com", 443});
    server.join();

    EXPECT_EQ(result, ConnectionError::notAllowed);
}

TEST_F(HttpUpstreamTest, RejectsMalformedResponse)
{
    std::thread server([&] {
        const std::string request = "CONNECT example.com:443 HTTP/1.1\r\nHost: example.com:443\r\n"
                                    "Proxy-Connection: Keep-Alive\r\n\r\n";
        readFromClient(request.size());
        const std::string response = "not HTTP\r\n\r\n";
        sendToClient(std::vector<std::uint8_t>(response.begin(), response.end()));
    });

    const ConnectionError result = perform_http_connect(clientSocket(), {"example.com", 443});
    server.join();

    EXPECT_EQ(result, ConnectionError::generalFailure);
}

class Socks5UpstreamTest : public SocketTestFixture
{
};

TEST_F(Socks5UpstreamTest, EstablishesTunnel)
{
    std::thread server([&] {
        EXPECT_EQ(readFromClient(3), (std::vector<std::uint8_t>{0x05, 0x01, 0x00}));
        sendToClient({0x05, 0x00});
        readFromClient(18);
        sendToClient({0x05, 0x00, 0x00, 0x01, 0, 0, 0, 0, 0, 0});
    });

    const ConnectionError result = perform_socks5_connect(clientSocket(), {"example.com", 443});
    server.join();

    EXPECT_EQ(result, ConnectionError::none);
}

TEST_F(Socks5UpstreamTest, PreservesConnectionRefused)
{
    std::thread server([&] {
        readFromClient(3);
        sendToClient({0x05, 0x00});
        readFromClient(10);
        sendToClient({0x05, 0x05, 0x00, 0x01, 0, 0, 0, 0, 0, 0});
    });

    const ConnectionError result = perform_socks5_connect(clientSocket(), {"192.0.2.10", 80});
    server.join();

    EXPECT_EQ(result, ConnectionError::connectionRefused);
}
