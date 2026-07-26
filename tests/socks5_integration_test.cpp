#include "socks5.h"
#include "socks5_client.h"
#include "support/socket_test_fixture.h"

#include <optional>
#include <thread>

class Socks5IntegrationTest : public SocketTestFixture
{
};

TEST_F(Socks5IntegrationTest, ClientAndServerCompleteHandshake)
{
    bool server_authenticated = false;
    bool server_received_request = false;
    Socks5Request received_request;

    std::thread server([&] {
        server_authenticated = handle_socks5_auth(serverSocket());
        if (!server_authenticated) {
            return;
        }

        server_received_request = handle_socks5_connect(serverSocket(), received_request);
        if (server_received_request) {
            send_socks5_success(serverSocket());
        }
    });

    Socks5Client client(clientSocket());
    const bool client_authenticated = client.authenticate();
    std::optional<std::uint8_t> reply;
    if (client_authenticated) {
        reply = client.requestConnection({"example.com", 443});
    } else {
        closeClientWrite();
    }
    server.join();

    EXPECT_TRUE(client_authenticated);
    EXPECT_TRUE(server_authenticated);
    EXPECT_TRUE(server_received_request);
    EXPECT_EQ(received_request.host, "example.com");
    EXPECT_EQ(received_request.port, 443);
    ASSERT_TRUE(reply.has_value());
    EXPECT_EQ(reply.value_or(0xff), 0x00);
}
