#ifndef SOCKET_TEST_FIXTURE_H
#define SOCKET_TEST_FIXTURE_H

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <vector>

#include <sys/socket.h>
#include <unistd.h>

class SocketTestFixture : public ::testing::Test {
protected:
    void SetUp() override
    {
        ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets_.data()), 0);
    }

    void TearDown() override
    {
        for (int socket : sockets_) {
            if (socket >= 0) {
                close(socket);
            }
        }
    }

    void sendToServer(const std::vector<std::uint8_t>& bytes)
    {
        std::size_t sent = 0;
        while (sent < bytes.size()) {
            const auto result =
                send(sockets_[0], bytes.data() + sent, bytes.size() - sent, 0);
            ASSERT_GT(result, 0);
            sent += static_cast<std::size_t>(result);
        }
    }

    std::vector<std::uint8_t> readFromServer(std::size_t size)
    {
        std::vector<std::uint8_t> bytes(size);
        std::size_t received = 0;
        while (received < bytes.size()) {
            const auto result = recv(
                sockets_[0], bytes.data() + received, bytes.size() - received, 0);
            if (result <= 0) {
                ADD_FAILURE() << "Socket closed before the complete response arrived";
                break;
            }
            received += static_cast<std::size_t>(result);
        }
        return bytes;
    }

    int serverSocket() const { return sockets_[1]; }

private:
    std::array<int, 2> sockets_{{-1, -1}};
};

#endif
