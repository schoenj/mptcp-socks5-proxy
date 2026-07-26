#include "socks5_client.h"
#include "support/socket_test_fixture.h"

#include <array>
#include <cstdint>
#include <thread>
#include <vector>

class Socks5ClientTest : public SocketTestFixture {
};

TEST_F(Socks5ClientTest, AuthenticatesWithNoAuthentication)
{
    std::thread server([&] {
        EXPECT_EQ(readFromClient(3),
                  (std::vector<std::uint8_t>{0x05, 0x01, 0x00}));
        sendToClient({0x05, 0x00});
    });

    Socks5Client client(clientSocket());
    EXPECT_TRUE(client.authenticate());
    server.join();
}

TEST_F(Socks5ClientTest, SendsDomainConnectionRequest)
{
    std::thread server([&] {
        EXPECT_EQ(
            readFromClient(18),
            (std::vector<std::uint8_t>{
                0x05, 0x01, 0x00, 0x03,
                0x0b, 'e', 'x', 'a', 'm', 'p', 'l', 'e', '.', 'c', 'o', 'm',
                0x01, 0xbb
            }));
        sendToClient({0x05, 0x00, 0x00, 0x01, 0, 0, 0, 0, 0, 0});
    });

    Socks5Client client(clientSocket());
    const auto reply = client.requestConnection({"example.com", 443});

    ASSERT_TRUE(reply.has_value());
    EXPECT_EQ(*reply, 0x00);
    server.join();
}
