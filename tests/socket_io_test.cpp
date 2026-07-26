#include "socket.h"
#include "socket_io.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <thread>
#include <vector>

#include <sys/socket.h>

namespace {

std::array<Socket, 2> createSocketPair()
{
    int descriptors[2]{-1, -1};
    EXPECT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors), 0);
    return {Socket(descriptors[0]), Socket(descriptors[1])};
}

TEST(SocketIoTest, ReceivesFragmentedData)
{
    auto sockets = createSocketPair();
    const std::array<std::uint8_t, 5> expected{{1, 2, 3, 4, 5}};

    std::thread writer([&] {
        EXPECT_EQ(send(sockets[0].get(), expected.data(), 2, 0), 2);
        EXPECT_EQ(send(sockets[0].get(), expected.data() + 2, 3, 0), 3);
    });

    std::array<std::uint8_t, 5> actual{};
    EXPECT_TRUE(receive_exact(sockets[1].get(), actual.data(), actual.size()));
    EXPECT_EQ(actual, expected);

    writer.join();
}

TEST(SocketIoTest, SendsCompletePayload)
{
    auto sockets = createSocketPair();
    const std::vector<std::uint8_t> expected(64 * 1024, 0x5a);
    std::vector<std::uint8_t> actual(expected.size());

    std::thread reader([&] {
        EXPECT_TRUE(receive_exact(
            sockets[1].get(), actual.data(), actual.size()));
    });

    EXPECT_TRUE(send_all(sockets[0].get(), expected.data(), expected.size()));
    reader.join();
    EXPECT_EQ(actual, expected);
}

TEST(SocketIoTest, ReturnsFalseWhenPeerClosesBeforeCompleteRead)
{
    auto sockets = createSocketPair();
    const std::array<std::uint8_t, 2> partial{{1, 2}};
    ASSERT_EQ(send(sockets[0].get(), partial.data(), partial.size(), 0), 2);
    ASSERT_EQ(shutdown(sockets[0].get(), SHUT_WR), 0);

    std::array<std::uint8_t, 3> destination{};
    EXPECT_FALSE(receive_exact(
        sockets[1].get(), destination.data(), destination.size()));
}

TEST(SocketIoTest, AcceptsEmptyOperations)
{
    auto sockets = createSocketPair();

    EXPECT_TRUE(receive_exact(sockets[0].get(), nullptr, 0));
    EXPECT_TRUE(send_all(sockets[0].get(), nullptr, 0));
}

TEST(SocketIoTest, ReturnsFalseWithoutSignalWhenPeerIsClosed)
{
    auto sockets = createSocketPair();
    sockets[1].reset();
    const std::uint8_t byte = 0x5a;

    EXPECT_FALSE(send_all(sockets[0].get(), &byte, sizeof(byte)));
}

} // namespace
