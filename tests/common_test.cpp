#include "common.h"
#include "socket.h"

#include <gtest/gtest.h>

#include <fcntl.h>
#include <sys/socket.h>

namespace {

TEST(CommonTest, CreatesReusableTcpSocket)
{
    Socket socket(create_tcp_socket(AF_INET));
    ASSERT_TRUE(socket);

    int enabled = 0;
    socklen_t size = sizeof(enabled);
    ASSERT_EQ(
        getsockopt(
            socket.get(), SOL_SOCKET, SO_REUSEADDR, &enabled, &size),
        0);
    EXPECT_EQ(enabled, 1);
}

TEST(CommonTest, SetsSocketToNonBlocking)
{
    int descriptors[2];
    ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors), 0);
    Socket first(descriptors[0]);
    Socket second(descriptors[1]);

    ASSERT_EQ(set_nonblocking(first.get()), 0);
    const int flags = fcntl(first.get(), F_GETFL, 0);
    ASSERT_NE(flags, -1);
    EXPECT_NE(flags & O_NONBLOCK, 0);
}

} // namespace
