#ifndef NETWORK_POLICY_H
#define NETWORK_POLICY_H

#include "connection.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct IpNetwork
{
    int family = AF_UNSPEC;
    std::array<std::uint8_t, 16> address{};
    unsigned int prefixLength = 0;

    bool contains(const sockaddr* candidate) const noexcept;
};

class NetworkList
{
  public:
    static std::optional<NetworkList> load(const std::string& path, std::string& error);
    static std::optional<IpNetwork> parse(const std::string& value);

    bool contains(const sockaddr* address) const noexcept;
    bool containsLiteral(const std::string& address) const noexcept;
    bool empty() const noexcept;

  private:
    std::vector<IpNetwork> networks_;
};

struct TargetSelection
{
    std::vector<Endpoint> endpoints;
    ConnectionError error = ConnectionError::none;

    explicit operator bool() const noexcept;
};

class TargetPolicy
{
  public:
    TargetPolicy() = default;
    TargetPolicy(NetworkList blocklist, bool resolveDomains);

    bool enabled() const noexcept;
    bool resolvesDomains() const noexcept;
    TargetSelection select(const Endpoint& target, const AddressResolver& resolver) const;

  private:
    std::optional<NetworkList> blocklist_;
    bool resolveDomains_ = true;
};

std::optional<std::string> numeric_host(const sockaddr* address) noexcept;

#endif
