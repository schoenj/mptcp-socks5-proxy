#include "relay_config.h"

#include <cstdlib>
#include <gtest/gtest.h>
#include <string>
#include <unistd.h>

namespace {

constexpr const char* environmentNames[]{
    "TARGET_BLOCKLIST",  "TARGET_BLOCKLIST_RESOLVE_DOMAINS",
    "CLIENT_ALLOWLIST",  "UPSTREAM_TYPE",
    "UPSTREAM_HOST",     "UPSTREAM_PORT",
    "UPSTREAM_USERNAME", "UPSTREAM_PASSWORD",
};

class RelayConfigTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        clearEnvironment();
    }

    void TearDown() override
    {
        clearEnvironment();
    }

    static void clearEnvironment()
    {
        for (const char* name : environmentNames) {
            ASSERT_EQ(unsetenv(name), 0);
        }
    }

    static std::string createNetworkList()
    {
        char path[] = "/tmp/mptcp-config-list-XXXXXX";
        const int descriptor = mkstemp(path);
        EXPECT_GE(descriptor, 0);
        constexpr char content[] = "10.0.0.0/8\n";
        EXPECT_EQ(write(descriptor, content, sizeof(content) - 1),
                  static_cast<ssize_t>(sizeof(content) - 1));
        close(descriptor);
        return path;
    }
};

TEST_F(RelayConfigTest, UsesOptionalFeaturesOnlyWhenConfigured)
{
    const RelayConfigResult result = load_relay_config("exit");

    ASSERT_TRUE(result);
    EXPECT_FALSE(result.config.targetPolicy.enabled());
    EXPECT_FALSE(result.config.clientAllowlist.has_value());
    EXPECT_EQ(result.config.upstream.type, UpstreamType::direct);
}

TEST_F(RelayConfigTest, LoadsTargetBlocklistAndDomainSwitch)
{
    const std::string path = createNetworkList();
    ASSERT_EQ(setenv("TARGET_BLOCKLIST", path.c_str(), 1), 0);
    ASSERT_EQ(setenv("TARGET_BLOCKLIST_RESOLVE_DOMAINS", "false", 1), 0);

    const RelayConfigResult result = load_relay_config("entry");
    unlink(path.c_str());

    ASSERT_TRUE(result) << result.error;
    EXPECT_TRUE(result.config.targetPolicy.enabled());
    EXPECT_FALSE(result.config.targetPolicy.resolvesDomains());
}

TEST_F(RelayConfigTest, RequiresCompleteUpstreamEndpoint)
{
    ASSERT_EQ(setenv("UPSTREAM_TYPE", "http", 1), 0);
    ASSERT_EQ(setenv("UPSTREAM_HOST", "proxy.example", 1), 0);

    const RelayConfigResult result = load_relay_config("exit");

    EXPECT_FALSE(result);
    EXPECT_FALSE(result.error.empty());
}

TEST_F(RelayConfigTest, LoadsAuthenticatedSocks5Upstream)
{
    ASSERT_EQ(setenv("UPSTREAM_TYPE", "socks5", 1), 0);
    ASSERT_EQ(setenv("UPSTREAM_HOST", "proxy.example", 1), 0);
    ASSERT_EQ(setenv("UPSTREAM_PORT", "1080", 1), 0);
    ASSERT_EQ(setenv("UPSTREAM_USERNAME", "relay", 1), 0);
    ASSERT_EQ(setenv("UPSTREAM_PASSWORD", "secret", 1), 0);

    const RelayConfigResult result = load_relay_config("exit");

    ASSERT_TRUE(result) << result.error;
    EXPECT_EQ(result.config.upstream.type, UpstreamType::socks5);
    EXPECT_EQ(result.config.upstream.endpoint.host, "proxy.example");
    EXPECT_EQ(result.config.upstream.endpoint.port, 1080);
    EXPECT_EQ(result.config.upstream.credentials.username, "relay");
    EXPECT_EQ(result.config.upstream.credentials.password, "secret");
}

TEST_F(RelayConfigTest, RejectsIncompleteCredentials)
{
    ASSERT_EQ(setenv("UPSTREAM_TYPE", "http", 1), 0);
    ASSERT_EQ(setenv("UPSTREAM_HOST", "proxy.example", 1), 0);
    ASSERT_EQ(setenv("UPSTREAM_PORT", "3128", 1), 0);
    ASSERT_EQ(setenv("UPSTREAM_USERNAME", "relay", 1), 0);

    const RelayConfigResult result = load_relay_config("exit");

    EXPECT_FALSE(result);
    EXPECT_FALSE(result.error.empty());
}

} // namespace
