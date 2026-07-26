#include "socks5.h"
#include "support/socket_test_fixture.h"

#include <string>

class Socks5ConnectTest : public SocketTestFixture {
};

TEST_F(Socks5ConnectTest, ReadsDomainConnectRequest)
{
    sendToServer({
        0x05, 0x01, 0x00, 0x03,
        0x0b, 'e', 'x', 'a', 'm', 'p', 'l', 'e', '.', 'c', 'o', 'm',
        0x01, 0xbb
    });

    Socks5Request request;

    ASSERT_TRUE(handle_socks5_connect(serverSocket(), request));
    EXPECT_EQ(request.host, "example.com");
    EXPECT_EQ(request.port, 443);
}

TEST_F(Socks5ConnectTest, ReportsUnsupportedCommand)
{
    sendToServer({0x05, 0x02, 0x00, 0x01});

    Socks5Request request;

    EXPECT_FALSE(handle_socks5_connect(serverSocket(), request));
    const auto response = readFromServer(10);
    EXPECT_EQ(response[0], 0x05);
    EXPECT_EQ(response[1], 0x07);
}

TEST_F(Socks5ConnectTest, ReadsIpv4ConnectRequest)
{
    sendToServer({
        0x05, 0x01, 0x00, 0x01,
        192, 0, 2, 10,
        0x01, 0xbb
    });

    Socks5Request request;
    ASSERT_TRUE(handle_socks5_connect(serverSocket(), request));
    EXPECT_EQ(request.host, "192.0.2.10");
    EXPECT_EQ(request.port, 443);
}

TEST_F(Socks5ConnectTest, ReadsIpv6ConnectRequest)
{
    sendToServer({
        0x05, 0x01, 0x00, 0x04,
        0x20, 0x01, 0x0d, 0xb8, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
        0x1f, 0x90
    });

    Socks5Request request;
    ASSERT_TRUE(handle_socks5_connect(serverSocket(), request));
    EXPECT_EQ(request.host, "2001:db8::1");
    EXPECT_EQ(request.port, 8080);
}

TEST_F(Socks5ConnectTest, ReportsUnsupportedAddressType)
{
    sendToServer({0x05, 0x01, 0x00, 0x7f});

    Socks5Request request;
    EXPECT_FALSE(handle_socks5_connect(serverSocket(), request));

    const auto response = readFromServer(10);
    EXPECT_EQ(response[1], 0x08);
}

TEST_F(Socks5ConnectTest, RejectsInvalidVersion)
{
    sendToServer({0x04, 0x01, 0x00, 0x01});

    Socks5Request request;
    EXPECT_FALSE(handle_socks5_connect(serverSocket(), request));
}

TEST_F(Socks5ConnectTest, RejectsNonZeroReservedByte)
{
    sendToServer({0x05, 0x01, 0x01, 0x01});

    Socks5Request request;
    EXPECT_FALSE(handle_socks5_connect(serverSocket(), request));
}

TEST_F(Socks5ConnectTest, RejectsEmptyDomain)
{
    sendToServer({0x05, 0x01, 0x00, 0x03, 0x00});

    Socks5Request request;
    EXPECT_FALSE(handle_socks5_connect(serverSocket(), request));
}

TEST_F(Socks5ConnectTest, RejectsTruncatedIpv4Address)
{
    sendToServer({0x05, 0x01, 0x00, 0x01, 192, 0});
    closeClientWrite();

    Socks5Request request;
    EXPECT_FALSE(handle_socks5_connect(serverSocket(), request));
}
