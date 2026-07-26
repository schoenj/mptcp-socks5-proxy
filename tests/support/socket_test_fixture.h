#ifndef SOCKET_TEST_FIXTURE_H
#define SOCKET_TEST_FIXTURE_H

#include "socket.h"

#include <array>
#include <cstdint>
#include <gtest/gtest.h>
#include <sys/socket.h>
#include <vector>

class SocketTestFixture : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        int descriptors[2]{-1, -1};
        ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors), 0);
        sockets_[0].reset(descriptors[0]);
        sockets_[1].reset(descriptors[1]);
    }

    void sendToServer(const std::vector<std::uint8_t>& bytes)
    {
        sendAll(sockets_[0].get(), bytes);
    }

    std::vector<std::uint8_t> readFromServer(std::size_t size)
    {
        return readExact(sockets_[0].get(), size);
    }

    int serverSocket() const
    {
        return sockets_[1].get();
    }
    int clientSocket() const
    {
        return sockets_[0].get();
    }

    void sendToClient(const std::vector<std::uint8_t>& bytes)
    {
        sendAll(sockets_[1].get(), bytes);
    }

    std::vector<std::uint8_t> readFromClient(std::size_t size)
    {
        return readExact(sockets_[1].get(), size);
    }

    void closeClientWrite()
    {
        ASSERT_EQ(shutdown(sockets_[0].get(), SHUT_WR), 0);
    }

    void closeServerWrite()
    {
        ASSERT_EQ(shutdown(sockets_[1].get(), SHUT_WR), 0);
    }

  private:
    void sendAll(int socket, const std::vector<std::uint8_t>& bytes)
    {
        std::size_t sent = 0;
        while (sent < bytes.size()) {
            const auto result = send(socket, bytes.data() + sent, bytes.size() - sent, 0);
            ASSERT_GT(result, 0);
            sent += static_cast<std::size_t>(result);
        }
    }

    std::vector<std::uint8_t> readExact(int socket, std::size_t size)
    {
        std::vector<std::uint8_t> bytes(size);
        std::size_t received = 0;
        while (received < bytes.size()) {
            const auto result = recv(socket, bytes.data() + received, bytes.size() - received, 0);
            if (result <= 0) {
                ADD_FAILURE() << "Socket closed before the complete data arrived";
                break;
            }
            received += static_cast<std::size_t>(result);
        }
        return bytes;
    }

    std::array<Socket, 2> sockets_;
};

#endif
