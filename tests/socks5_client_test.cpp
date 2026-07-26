#include "socks5_client.h"
#include "support/socket_test_fixture.h"

#include <cstdint>
#include <string>
#include <thread>
#include <vector>

class Socks5ClientTest : public SocketTestFixture
{
};

TEST_F(Socks5ClientTest, AuthenticatesWithNoAuthentication)
{
    std::thread server([&] {
        EXPECT_EQ(readFromClient(3), (std::vector<std::uint8_t>{0x05, 0x01, 0x00}));
        sendToClient({0x05, 0x00});
    });

    Socks5Client client(clientSocket());
    const bool authenticated = client.authenticate();
    server.join();

    EXPECT_TRUE(authenticated);
}

TEST_F(Socks5ClientTest, RejectsUnsupportedAuthenticationMethod)
{
    std::thread server([&] {
        readFromClient(3);
        sendToClient({0x05, 0xff});
    });

    Socks5Client client(clientSocket());
    const bool authenticated = client.authenticate();
    server.join();

    EXPECT_FALSE(authenticated);
}

TEST_F(Socks5ClientTest, RejectsAuthenticationResponseWithInvalidVersion)
{
    std::thread server([&] {
        readFromClient(3);
        sendToClient({0x04, 0x00});
    });

    Socks5Client client(clientSocket());
    const bool authenticated = client.authenticate();
    server.join();

    EXPECT_FALSE(authenticated);
}

TEST_F(Socks5ClientTest, AuthenticatesWithUsernameAndPassword)
{
    std::thread server([&] {
        EXPECT_EQ(readFromClient(3), (std::vector<std::uint8_t>{0x05, 0x01, 0x02}));
        sendToClient({0x05, 0x02});
        EXPECT_EQ(readFromClient(13),
                  (std::vector<std::uint8_t>{0x01, 0x04, 'u', 's', 'e', 'r', 0x06, 's', 'e', 'c',
                                             'r', 'e', 't'}));
        sendToClient({0x01, 0x00});
    });

    Socks5Client client(clientSocket(), "user", "secret");
    const bool authenticated = client.authenticate();
    server.join();

    EXPECT_TRUE(authenticated);
}

TEST_F(Socks5ClientTest, RejectsFailedUsernameAndPasswordAuthentication)
{
    std::thread server([&] {
        readFromClient(3);
        sendToClient({0x05, 0x02});
        readFromClient(13);
        sendToClient({0x01, 0x01});
    });

    Socks5Client client(clientSocket(), "user", "secret");
    const bool authenticated = client.authenticate();
    server.join();

    EXPECT_FALSE(authenticated);
}

TEST_F(Socks5ClientTest, SendsDomainConnectionRequest)
{
    std::thread server([&] {
        EXPECT_EQ(readFromClient(18),
                  (std::vector<std::uint8_t>{0x05, 0x01, 0x00, 0x03, 0x0b, 'e', 'x', 'a', 'm', 'p',
                                             'l', 'e', '.', 'c', 'o', 'm', 0x01, 0xbb}));
        sendToClient({0x05, 0x00, 0x00, 0x01, 0, 0, 0, 0, 0, 0});
    });

    Socks5Client client(clientSocket());
    const auto reply = client.requestConnection({"example.com", 443});
    server.join();

    ASSERT_TRUE(reply.has_value());
    EXPECT_EQ(reply.value_or(0xff), 0x00);
}

TEST_F(Socks5ClientTest, SendsIpv4ConnectionRequest)
{
    std::thread server([&] {
        EXPECT_EQ(readFromClient(10),
                  (std::vector<std::uint8_t>{0x05, 0x01, 0x00, 0x01, 192, 0, 2, 10, 0x00, 0x50}));
        sendToClient({0x05, 0x00, 0x00, 0x01, 0, 0, 0, 0, 0, 0});
    });

    Socks5Client client(clientSocket());
    const auto reply = client.requestConnection({"192.0.2.10", 80});
    server.join();

    ASSERT_TRUE(reply.has_value());
    EXPECT_EQ(reply.value_or(0xff), 0x00);
}

TEST_F(Socks5ClientTest, SendsIpv6ConnectionRequest)
{
    std::thread server([&] {
        EXPECT_EQ(readFromClient(22),
                  (std::vector<std::uint8_t>{0x05, 0x01, 0x00, 0x04, 0x20, 0x01, 0x0d, 0xb8,
                                             0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                             0x00, 0x00, 0x00, 0x01, 0x01, 0xbb}));
        sendToClient(
            {0x05, 0x00, 0x00, 0x04, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    });

    Socks5Client client(clientSocket());
    const auto reply = client.requestConnection({"2001:db8::1", 443});
    server.join();

    ASSERT_TRUE(reply.has_value());
    EXPECT_EQ(reply.value_or(0xff), 0x00);
}

TEST_F(Socks5ClientTest, PreservesRemoteFailureCode)
{
    std::thread server([&] {
        readFromClient(10);
        sendToClient({0x05, 0x05, 0x00, 0x01, 0, 0, 0, 0, 0, 0});
    });

    Socks5Client client(clientSocket());
    const auto reply = client.requestConnection({"192.0.2.10", 80});
    server.join();

    ASSERT_TRUE(reply.has_value());
    EXPECT_EQ(reply.value_or(0xff), 0x05);
}

TEST_F(Socks5ClientTest, ReadsDomainAddressFromResponse)
{
    std::thread server([&] {
        readFromClient(10);
        sendToClient({0x05, 0x00, 0x00, 0x03, 0x03, 'f', 'o', 'o', 0x00, 0x50});
    });

    Socks5Client client(clientSocket());
    const auto reply = client.requestConnection({"192.0.2.10", 80});
    server.join();

    ASSERT_TRUE(reply.has_value());
    EXPECT_EQ(reply.value_or(0xff), 0x00);
}

TEST_F(Socks5ClientTest, RejectsUnsupportedResponseAddressType)
{
    std::thread server([&] {
        readFromClient(10);
        sendToClient({0x05, 0x00, 0x00, 0x7f});
    });

    Socks5Client client(clientSocket());
    const auto reply = client.requestConnection({"192.0.2.10", 80});
    server.join();

    EXPECT_FALSE(reply.has_value());
}

TEST_F(Socks5ClientTest, RejectsTruncatedResponse)
{
    std::thread server([&] {
        readFromClient(10);
        sendToClient({0x05, 0x00, 0x00, 0x01, 127});
        closeServerWrite();
    });

    Socks5Client client(clientSocket());
    const auto reply = client.requestConnection({"192.0.2.10", 80});
    server.join();

    EXPECT_FALSE(reply.has_value());
}

TEST_F(Socks5ClientTest, RejectsEmptyDomain)
{
    Socks5Client client(clientSocket());

    EXPECT_FALSE(client.requestConnection({"", 80}).has_value());
}

TEST_F(Socks5ClientTest, RejectsOversizedDomain)
{
    Socks5Client client(clientSocket());

    EXPECT_FALSE(client.requestConnection({std::string(256, 'a'), 80}).has_value());
}

TEST_F(Socks5ClientTest, RejectsInvalidPort)
{
    Socks5Client client(clientSocket());

    EXPECT_FALSE(client.requestConnection({"example.com", 0}).has_value());
    EXPECT_FALSE(client.requestConnection({"example.com", 65536}).has_value());
}
