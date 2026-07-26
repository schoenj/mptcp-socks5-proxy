#ifndef UPSTREAM_H
#define UPSTREAM_H

#include "connection.h"
#include "network_policy.h"

#include <string>

enum class UpstreamType : std::uint8_t
{
    direct,
    http,
    socks5
};

struct ProxyCredentials
{
    std::string username;
    std::string password;

    bool configured() const noexcept;
};

struct UpstreamConfig
{
    UpstreamType type = UpstreamType::direct;
    Endpoint endpoint;
    ProxyCredentials credentials;
};

class TargetConnector
{
  public:
    TargetConnector(const TargetPolicy& policy, UpstreamConfig upstream);

    ConnectResult connectTo(const Endpoint& target) const;

  private:
    ConnectResult connectCandidate(const Endpoint& target) const;

    const TargetPolicy& policy_;
    UpstreamConfig upstream_;
};

ConnectionError perform_http_connect(int socket, const Endpoint& target,
                                     const ProxyCredentials& credentials = {});
ConnectionError perform_socks5_connect(int socket, const Endpoint& target,
                                       const ProxyCredentials& credentials = {});
const char* upstream_type_name(UpstreamType type) noexcept;

#endif
