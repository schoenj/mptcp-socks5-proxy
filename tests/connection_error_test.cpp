#include "common.h"
#include "connection.h"

#include <cerrno>
#include <gtest/gtest.h>

namespace {

TEST(ConnectionErrorTest, MapsSystemErrors)
{
    EXPECT_EQ(connection_error_from_errno(ENETUNREACH), ConnectionError::networkUnreachable);
    EXPECT_EQ(connection_error_from_errno(EHOSTUNREACH), ConnectionError::hostUnreachable);
    EXPECT_EQ(connection_error_from_errno(ECONNREFUSED), ConnectionError::connectionRefused);
    EXPECT_EQ(connection_error_from_errno(ETIMEDOUT), ConnectionError::timedOut);
    EXPECT_EQ(connection_error_from_errno(EACCES), ConnectionError::notAllowed);
    EXPECT_EQ(connection_error_from_errno(EINVAL), ConnectionError::generalFailure);
}

TEST(ConnectionErrorTest, MapsToSocks5Replies)
{
    EXPECT_EQ(socks5_reply_for(ConnectionError::none), SOCKS5_REP_SUCCESS);
    EXPECT_EQ(socks5_reply_for(ConnectionError::notAllowed), SOCKS5_REP_NOT_ALLOWED);
    EXPECT_EQ(socks5_reply_for(ConnectionError::networkUnreachable),
              SOCKS5_REP_NETWORK_UNREACHABLE);
    EXPECT_EQ(socks5_reply_for(ConnectionError::dnsFailure), SOCKS5_REP_HOST_UNREACHABLE);
    EXPECT_EQ(socks5_reply_for(ConnectionError::hostUnreachable), SOCKS5_REP_HOST_UNREACHABLE);
    EXPECT_EQ(socks5_reply_for(ConnectionError::connectionRefused), SOCKS5_REP_CONNECTION_REFUSED);
    EXPECT_EQ(socks5_reply_for(ConnectionError::timedOut), SOCKS5_REP_TTL_EXPIRED);
    EXPECT_EQ(socks5_reply_for(ConnectionError::socketCreationFailed), SOCKS5_REP_FAILURE);
}

TEST(ConnectionErrorTest, ProvidesReadableNames)
{
    EXPECT_STREQ(connection_error_name(ConnectionError::dnsFailure), "DNS failure");
    EXPECT_STREQ(connection_error_name(ConnectionError::connectionRefused), "connection refused");
    EXPECT_STREQ(connection_error_name(ConnectionError::timedOut), "connection timed out");
}

} // namespace
