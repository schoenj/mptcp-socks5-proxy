#include "network_policy.h"

#include <arpa/inet.h>
#include <cstring>
#include <gtest/gtest.h>
#include <netinet/in.h>
#include <optional>
#include <string>
#include <unistd.h>
#include <utility>

namespace {

ResolvedAddress resolvedAddress(const std::string& text)
{
    ResolvedAddress result;
    sockaddr_in ipv4{};
    if (inet_pton(AF_INET, text.c_str(), &ipv4.sin_addr) == 1) {
        ipv4.sin_family = AF_INET;
        result.family = AF_INET;
        result.length = sizeof(ipv4);
        std::memcpy(&result.storage, &ipv4, sizeof(ipv4));
        return result;
    }

    sockaddr_in6 ipv6{};
    EXPECT_EQ(inet_pton(AF_INET6, text.c_str(), &ipv6.sin6_addr), 1);
    ipv6.sin6_family = AF_INET6;
    result.family = AF_INET6;
    result.length = sizeof(ipv6);
    std::memcpy(&result.storage, &ipv6, sizeof(ipv6));
    return result;
}

NetworkList networkList(const std::string& value)
{
    const auto parsed = NetworkList::parse(value);
    EXPECT_TRUE(parsed.has_value());

    char path[] = "/tmp/mptcp-network-list-XXXXXX";
    const int descriptor = mkstemp(path);
    EXPECT_GE(descriptor, 0);
    const std::string line = value + "\n";
    EXPECT_EQ(write(descriptor, line.data(), line.size()), static_cast<ssize_t>(line.size()));
    close(descriptor);

    std::string error;
    auto loaded = NetworkList::load(path, error);
    unlink(path);
    EXPECT_TRUE(loaded.has_value()) << error;
    return loaded.value_or(NetworkList{});
}

class FakeResolver final : public AddressResolver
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

TEST(NetworkPolicyTest, ParsesIpv4AndIpv6Networks)
{
    EXPECT_TRUE(NetworkList::parse("192.0.2.0/24").has_value());
    EXPECT_TRUE(NetworkList::parse("2001:db8::/32").has_value());
    EXPECT_TRUE(NetworkList::parse("192.0.2.1").has_value());
    EXPECT_FALSE(NetworkList::parse("192.0.2.0/33").has_value());
    EXPECT_FALSE(NetworkList::parse("not-an-address").has_value());
}

TEST(NetworkPolicyTest, MatchesAddressesInsideNetwork)
{
    const NetworkList list = networkList("192.0.2.0/24");

    EXPECT_TRUE(list.containsLiteral("192.0.2.42"));
    EXPECT_FALSE(list.containsLiteral("192.0.3.42"));
    EXPECT_FALSE(list.containsLiteral("example.com"));
}

TEST(NetworkPolicyTest, NormalizesIpv4MappedIpv6Addresses)
{
    const NetworkList list = networkList("192.0.2.0/24");
    const ResolvedAddress mapped = resolvedAddress("::ffff:192.0.2.42");

    EXPECT_TRUE(list.contains(mapped.address()));
    EXPECT_EQ(numeric_host(mapped.address()), std::optional<std::string>("192.0.2.42"));
}

TEST(TargetPolicyTest, RejectsBlockedLiteralWithoutResolving)
{
    const TargetPolicy policy(networkList("10.0.0.0/8"), true);
    FakeResolver resolver;

    const TargetSelection result = policy.select({"10.2.3.4", 443}, resolver);

    EXPECT_FALSE(result);
    EXPECT_EQ(result.error, ConnectionError::notAllowed);
    EXPECT_EQ(resolver.calls, 0);
}

TEST(TargetPolicyTest, LeavesDomainUnchangedWhenResolutionIsDisabled)
{
    const TargetPolicy policy(networkList("10.0.0.0/8"), false);
    FakeResolver resolver;

    const TargetSelection result = policy.select({"example.com", 443}, resolver);

    ASSERT_TRUE(result);
    ASSERT_EQ(result.endpoints.size(), 1U);
    EXPECT_EQ(result.endpoints.front().host, "example.com");
    EXPECT_EQ(resolver.calls, 0);
}

TEST(TargetPolicyTest, RemovesBlockedResolvedAddresses)
{
    const TargetPolicy policy(networkList("10.0.0.0/8"), true);
    FakeResolver resolver;
    resolver.result.addresses = {resolvedAddress("10.1.2.3"), resolvedAddress("192.0.2.20")};

    const TargetSelection result = policy.select({"example.com", 443}, resolver);

    ASSERT_TRUE(result);
    ASSERT_EQ(result.endpoints.size(), 1U);
    EXPECT_EQ(result.endpoints.front().host, "192.0.2.20");
    EXPECT_EQ(resolver.calls, 1);
}

TEST(TargetPolicyTest, RejectsDomainWhenEveryResolvedAddressIsBlocked)
{
    const TargetPolicy policy(networkList("10.0.0.0/8"), true);
    FakeResolver resolver;
    resolver.result.addresses = {resolvedAddress("10.1.2.3")};

    const TargetSelection result = policy.select({"example.com", 443}, resolver);

    EXPECT_FALSE(result);
    EXPECT_EQ(result.error, ConnectionError::notAllowed);
}

} // namespace
