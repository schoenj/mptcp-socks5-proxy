#include "connection.h"

#include <arpa/inet.h>
#include <gtest/gtest.h>

namespace {

TEST(AddressResolverTest, RejectsInvalidEndpoint)
{
    const SystemAddressResolver resolver;

    EXPECT_EQ(resolver.resolve({"", 80}).error, ConnectionError::invalidEndpoint);
    EXPECT_EQ(resolver.resolve({"127.0.0.1", 0}).error, ConnectionError::invalidEndpoint);
    EXPECT_EQ(resolver.resolve({"127.0.0.1", 65536}).error, ConnectionError::invalidEndpoint);
}

TEST(AddressResolverTest, ResolvesNumericIpv4Address)
{
    const SystemAddressResolver resolver;
    const ResolveResult result = resolver.resolve({"127.0.0.1", 1080});

    ASSERT_TRUE(result);
    ASSERT_FALSE(result.addresses.empty());
    EXPECT_EQ(result.error, ConnectionError::none);
    EXPECT_EQ(result.addresses.front().family, AF_INET);

    const auto* address = reinterpret_cast<const sockaddr_in*>(result.addresses.front().address());
    EXPECT_EQ(ntohs(address->sin_port), 1080);
}

TEST(AddressResolverTest, ResolvesNumericIpv6Address)
{
    const SystemAddressResolver resolver;
    const ResolveResult result = resolver.resolve({"::1", 1080});

    ASSERT_TRUE(result);
    ASSERT_FALSE(result.addresses.empty());
    EXPECT_EQ(result.addresses.front().family, AF_INET6);

    const auto* address = reinterpret_cast<const sockaddr_in6*>(result.addresses.front().address());
    EXPECT_EQ(ntohs(address->sin6_port), 1080);
}

} // namespace
