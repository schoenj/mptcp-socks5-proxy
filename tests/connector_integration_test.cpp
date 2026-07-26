#include "connection.h"
#include "socket.h"

#include <arpa/inet.h>
#include <gtest/gtest.h>
#include <sys/socket.h>
#include <utility>

namespace {

TEST(ConnectorIntegrationTest, ConnectsToLoopbackListener)
{
    Socket listener(socket(AF_INET, SOCK_STREAM, 0));
    ASSERT_TRUE(listener);

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    ASSERT_EQ(bind(listener.get(), reinterpret_cast<sockaddr*>(&address), sizeof(address)), 0);
    ASSERT_EQ(listen(listener.get(), 1), 0);

    socklen_t addressLength = sizeof(address);
    ASSERT_EQ(getsockname(listener.get(), reinterpret_cast<sockaddr*>(&address), &addressLength),
              0);

    ConnectResult result = connect_to({"127.0.0.1", ntohs(address.sin_port)}, Transport::tcp);
    ASSERT_TRUE(result);

    Socket accepted(accept(listener.get(), nullptr, nullptr));
    EXPECT_TRUE(accepted);
}

} // namespace
