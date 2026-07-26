#include "common.h"
#include "socket.h"
#include "socket_io.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <thread>

#include <sys/socket.h>

namespace {

std::array<Socket, 2> createRelaySocketPair()
{
    int descriptors[2]{-1, -1};
    EXPECT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors), 0);
    return {Socket(descriptors[0]), Socket(descriptors[1])};
}

TEST(RelayTest, TransfersDataInBothDirections)
{
    auto client = createRelaySocketPair();
    auto remote = createRelaySocketPair();
    running = true;

    std::thread relay([&] {
        relay_data(client[1].get(), remote[1].get());
    });

    const std::array<std::uint8_t, 4> outbound{{1, 2, 3, 4}};
    std::array<std::uint8_t, 4> received_outbound{};
    EXPECT_TRUE(send_all(
        client[0].get(), outbound.data(), outbound.size()));
    EXPECT_TRUE(receive_exact(
        remote[0].get(),
        received_outbound.data(),
        received_outbound.size()));
    EXPECT_EQ(received_outbound, outbound);

    const std::array<std::uint8_t, 3> inbound{{5, 6, 7}};
    std::array<std::uint8_t, 3> received_inbound{};
    EXPECT_TRUE(send_all(
        remote[0].get(), inbound.data(), inbound.size()));
    EXPECT_TRUE(receive_exact(
        client[0].get(),
        received_inbound.data(),
        received_inbound.size()));
    EXPECT_EQ(received_inbound, inbound);

    EXPECT_EQ(shutdown(client[0].get(), SHUT_WR), 0);
    relay.join();
}

} // namespace
