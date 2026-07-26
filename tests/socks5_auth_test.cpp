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

TEST_F(Socks5AuthTest, AcceptsNoAuthenticationAmongMultipleMethods)
{
    sendToServer({0x05, 0x03, 0x02, 0x00, 0x01});

    ASSERT_TRUE(handle_socks5_auth(serverSocket()));
    EXPECT_EQ(readFromServer(2), (std::vector<std::uint8_t>{0x05, 0x00}));
}

TEST_F(Socks5AuthTest, RejectsEmptyMethodList)
{
    sendToServer({0x05, 0x00});

    EXPECT_FALSE(handle_socks5_auth(serverSocket()));
}

TEST_F(Socks5AuthTest, ReportsWhenNoSupportedMethodWasOffered)
{
    sendToServer({0x05, 0x02, 0x01, 0x02});

    EXPECT_FALSE(handle_socks5_auth(serverSocket()));
    EXPECT_EQ(readFromServer(2), (std::vector<std::uint8_t>{0x05, 0xff}));
}

TEST_F(Socks5AuthTest, RejectsTruncatedGreeting)
{
    sendToServer({0x05});
    closeClientWrite();

    EXPECT_FALSE(handle_socks5_auth(serverSocket()));
}

TEST_F(Socks5AuthTest, RejectsTruncatedMethodList)
{
    sendToServer({0x05, 0x02, 0x00});
    closeClientWrite();

    EXPECT_FALSE(handle_socks5_auth(serverSocket()));
}
