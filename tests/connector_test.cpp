#include "connection.h"

#include <cerrno>
#include <cstddef>
#include <gtest/gtest.h>
#include <sys/socket.h>
#include <utility>
#include <vector>

namespace {

ResolvedAddress fakeAddress(int family)
{
    ResolvedAddress address;
    address.family = family;
    address.length = sizeof(sockaddr_storage);
    return address;
}

class FakeAddressResolver final : public AddressResolver
{
  public:
    ResolveResult result;
    mutable int calls = 0;

    ResolveResult resolve(const Endpoint&) const override
    {
        ++calls;
        return result;
    }
};

class FakeNetworkOperations final : public NetworkOperations
{
  public:
    std::vector<int> creationErrors;
    std::vector<int> connectionErrors;
    mutable std::vector<Transport> transports;
    mutable std::vector<int> families;
    mutable std::size_t creationIndex = 0;
    mutable std::size_t connectionIndex = 0;

    SocketCreationResult createSocket(Transport transport, int family) const override
    {
        transports.push_back(transport);
        families.push_back(family);

        const int error = creationIndex < creationErrors.size() ? creationErrors[creationIndex] : 0;
        ++creationIndex;
        if (error != 0) {
            return {Socket(), error};
        }

        return {Socket(socket(AF_UNIX, SOCK_STREAM, 0)), 0};
    }

    int connectSocket(int, const sockaddr*, socklen_t) const override
    {
        const int error =
            connectionIndex < connectionErrors.size() ? connectionErrors[connectionIndex] : 0;
        ++connectionIndex;
        return error;
    }
};

TEST(ConnectorTest, ReturnsResolverFailureWithoutCreatingSocket)
{
    FakeAddressResolver resolver;
    resolver.result.error = ConnectionError::dnsFailure;
    FakeNetworkOperations network;
    const Connector connector(resolver, network);

    const ConnectResult result = connector.connectTo({"example.invalid", 80}, Transport::tcp);

    EXPECT_FALSE(result);
    EXPECT_EQ(result.error, ConnectionError::dnsFailure);
    EXPECT_EQ(resolver.calls, 1);
    EXPECT_TRUE(network.transports.empty());
}

TEST(ConnectorTest, TriesNextAddressAfterConnectionFailure)
{
    FakeAddressResolver resolver;
    resolver.result.addresses = {fakeAddress(AF_INET6), fakeAddress(AF_INET)};
    FakeNetworkOperations network;
    network.connectionErrors = {ECONNREFUSED, 0};
    const Connector connector(resolver, network);

    const ConnectResult result = connector.connectTo({"relay.example", 443}, Transport::mptcp);

    EXPECT_TRUE(result);
    EXPECT_EQ(result.error, ConnectionError::none);
    EXPECT_EQ(network.families, (std::vector<int>{AF_INET6, AF_INET}));
    EXPECT_EQ(network.transports, (std::vector<Transport>{Transport::mptcp, Transport::mptcp}));
    EXPECT_EQ(network.connectionIndex, 2U);
}

TEST(ConnectorTest, TriesNextAddressAfterSocketCreationFailure)
{
    FakeAddressResolver resolver;
    resolver.result.addresses = {fakeAddress(AF_INET6), fakeAddress(AF_INET)};
    FakeNetworkOperations network;
    network.creationErrors = {EAFNOSUPPORT, 0};
    network.connectionErrors = {0};
    const Connector connector(resolver, network);

    const ConnectResult result = connector.connectTo({"relay.example", 443}, Transport::tcp);

    EXPECT_TRUE(result);
    EXPECT_EQ(network.creationIndex, 2U);
    EXPECT_EQ(network.connectionIndex, 1U);
}

TEST(ConnectorTest, ReturnsLastConnectionErrorWhenAllAddressesFail)
{
    FakeAddressResolver resolver;
    resolver.result.addresses = {fakeAddress(AF_INET6), fakeAddress(AF_INET)};
    FakeNetworkOperations network;
    network.connectionErrors = {ENETUNREACH, ECONNREFUSED};
    const Connector connector(resolver, network);

    const ConnectResult result = connector.connectTo({"relay.example", 443}, Transport::tcp);

    EXPECT_FALSE(result);
    EXPECT_EQ(result.error, ConnectionError::connectionRefused);
    EXPECT_EQ(network.connectionIndex, 2U);
}

TEST(ConnectorTest, ReturnsSocketCreationErrorWhenNoSocketCanBeCreated)
{
    FakeAddressResolver resolver;
    resolver.result.addresses = {fakeAddress(AF_INET)};
    FakeNetworkOperations network;
    const Connector connector(resolver, network);

    network.creationErrors = {EMFILE};
    const ConnectResult result = connector.connectTo({"relay.example", 443}, Transport::tcp);

    EXPECT_FALSE(result);
    EXPECT_EQ(result.error, ConnectionError::generalFailure);
    EXPECT_EQ(network.connectionIndex, 0U);
}

} // namespace
