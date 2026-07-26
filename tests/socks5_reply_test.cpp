#include "socks5.h"
#include "support/socket_test_fixture.h"

#include <cstdint>
#include <vector>

class Socks5ReplyTest : public SocketTestFixture {
};

TEST_F(Socks5ReplyTest, SendsSuccessReply)
{
    send_socks5_success(serverSocket());

    EXPECT_EQ(
        readFromServer(10),
        (std::vector<std::uint8_t>{
            0x05, 0x00, 0x00, 0x01, 0, 0, 0, 0, 0, 0
        }));
}

TEST_F(Socks5ReplyTest, SendsFailureReply)
{
    send_socks5_failure(serverSocket(), 0x05);

    EXPECT_EQ(
        readFromServer(10),
        (std::vector<std::uint8_t>{
            0x05, 0x05, 0x00, 0x01, 0, 0, 0, 0, 0, 0
        }));
}
