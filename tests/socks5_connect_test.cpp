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
