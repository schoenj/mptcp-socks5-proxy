#ifndef CONNECTION_H
#define CONNECTION_H

#include "socket.h"

#include <cstdint>
#include <string>
#include <sys/socket.h>
#include <vector>

enum class Transport : std::uint8_t
{
    tcp,
    mptcp
};

enum class ConnectionError : std::uint8_t
{
    none,
    invalidEndpoint,
    dnsFailure,
    socketCreationFailed,
    networkUnreachable,
    hostUnreachable,
    connectionRefused,
    timedOut,
    notAllowed,
    generalFailure
};

struct Endpoint
{
    std::string host;
    int port = 0;
};

struct ResolvedAddress
{
    sockaddr_storage storage{};
    socklen_t length = 0;
    int family = AF_UNSPEC;

    const sockaddr* address() const noexcept;
};

struct ResolveResult
{
    std::vector<ResolvedAddress> addresses;
    ConnectionError error = ConnectionError::none;

    explicit operator bool() const noexcept;
};

struct SocketCreationResult
{
    Socket socket;
    int errorNumber = 0;
};

struct ConnectResult
{
    Socket socket;
    ConnectionError error = ConnectionError::none;

    explicit operator bool() const noexcept;
};

class AddressResolver
{
  public:
    virtual ~AddressResolver() = default;
    virtual ResolveResult resolve(const Endpoint& endpoint) const = 0;
};

class SystemAddressResolver final : public AddressResolver
{
  public:
    ResolveResult resolve(const Endpoint& endpoint) const override;
};

class NetworkOperations
{
  public:
    virtual ~NetworkOperations() = default;

    virtual SocketCreationResult createSocket(Transport transport, int family) const = 0;
    virtual int connectSocket(int socket, const sockaddr* address, socklen_t length) const = 0;
};

class SystemNetworkOperations final : public NetworkOperations
{
  public:
    SocketCreationResult createSocket(Transport transport, int family) const override;
    int connectSocket(int socket, const sockaddr* address, socklen_t length) const override;
};

class Connector
{
  public:
    Connector(const AddressResolver& resolver, const NetworkOperations& network) noexcept;

    ConnectResult connectTo(const Endpoint& endpoint, Transport transport) const;

  private:
    const AddressResolver& resolver_;
    const NetworkOperations& network_;
};

ConnectResult connect_to(const Endpoint& endpoint, Transport transport);
ConnectionError connection_error_from_errno(int errorNumber) noexcept;
std::uint8_t socks5_reply_for(ConnectionError error) noexcept;
const char* connection_error_name(ConnectionError error) noexcept;

#endif
