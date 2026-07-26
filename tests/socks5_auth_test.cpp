#include "socks5.h"
#include "support/socket_test_fixture.h"

#include <cstdint>
#include <vector>

class Socks5AuthTest : public SocketTestFixture {
};

TEST_F(Socks5AuthTest, AcceptsNoAuthentication)
{
    sendToServer({0x05, 0x01, 0x00});

    ASSERT_TRUE(handle_socks5_auth(serverSocket()));
    EXPECT_EQ(readFromServer(2), (std::vector<std::uint8_t>{0x05, 0x00}));
}

TEST_F(Socks5AuthTest, RejectsUnsupportedVersion)
{
    sendToServer({0x04, 0x01, 0x00});

    EXPECT_FALSE(handle_socks5_auth(serverSocket()));
}
