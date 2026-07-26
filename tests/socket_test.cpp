#include "socket.h"

#include <gtest/gtest.h>

#include <cerrno>
#include <type_traits>
#include <utility>

#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {

TEST(SocketTest, IsMoveOnly)
{
    static_assert(!std::is_copy_constructible<Socket>::value);
    static_assert(!std::is_copy_assignable<Socket>::value);
    static_assert(std::is_move_constructible<Socket>::value);
    static_assert(std::is_move_assignable<Socket>::value);
}

TEST(SocketTest, ClosesOwnedDescriptor)
{
    int descriptors[2];
    ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors), 0);

    {
        Socket owned(descriptors[0]);
        EXPECT_TRUE(owned);
    }

    errno = 0;
    EXPECT_EQ(fcntl(descriptors[0], F_GETFD), -1);
    EXPECT_EQ(errno, EBADF);
    close(descriptors[1]);
}

TEST(SocketTest, TransfersOwnershipWhenMoved)
{
    int descriptors[2];
    ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors), 0);

    Socket source(descriptors[0]);
    Socket destination(std::move(source));

    EXPECT_FALSE(source);
    EXPECT_TRUE(destination);
    EXPECT_EQ(destination.get(), descriptors[0]);
    close(descriptors[1]);
}

TEST(SocketTest, ReleaseReturnsDescriptorWithoutClosingIt)
{
    int descriptors[2];
    ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors), 0);

    Socket socket(descriptors[0]);
    const int released = socket.release();

    EXPECT_FALSE(socket);
    EXPECT_NE(fcntl(released, F_GETFD), -1);
    close(released);
    close(descriptors[1]);
}

} // namespace
