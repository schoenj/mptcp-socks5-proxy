#include "connection.h"

#include "common.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <netdb.h>
#include <string>
#include <utility>

const sockaddr* ResolvedAddress::address() const noexcept
{
    return reinterpret_cast<const sockaddr*>(&storage);
}

ResolveResult::operator bool() const noexcept
{
    return error == ConnectionError::none && !addresses.empty();
}

ConnectResult::operator bool() const noexcept
{
    return static_cast<bool>(socket);
}

ResolveResult SystemAddressResolver::resolve(const Endpoint& endpoint) const
{
    if (endpoint.host.empty() || endpoint.port < 1 || endpoint.port > 65535) {
        return {{}, ConnectionError::invalidEndpoint};
    }

    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* first = nullptr;
    const std::string port = std::to_string(endpoint.port);
    const int result = getaddrinfo(endpoint.host.c_str(), port.c_str(), &hints, &first);
    if (result != 0) {
        return {{}, ConnectionError::dnsFailure};
    }

    std::vector<ResolvedAddress> addresses;
    for (const addrinfo* current = first; current != nullptr; current = current->ai_next) {
        if (current->ai_addr == nullptr || current->ai_addrlen > sizeof(sockaddr_storage)) {
            continue;
        }

        ResolvedAddress address;
        address.family = current->ai_family;
        address.length = static_cast<socklen_t>(current->ai_addrlen);
        std::memcpy(&address.storage, current->ai_addr, current->ai_addrlen);
        addresses.push_back(address);
    }
    freeaddrinfo(first);

    if (addresses.empty()) {
        return {{}, ConnectionError::hostUnreachable};
    }
    return {std::move(addresses), ConnectionError::none};
}

SocketCreationResult SystemNetworkOperations::createSocket(Transport transport, int family) const
{
    const int protocol = transport == Transport::mptcp ? IPPROTO_MPTCP : 0;
    const int descriptor = socket(family, SOCK_STREAM, protocol);
    if (descriptor < 0) {
        return {Socket(), errno};
    }

    const int enabled = 1;
    setsockopt(descriptor, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled));
    return {Socket(descriptor), 0};
}

int SystemNetworkOperations::connectSocket(int socketDescriptor, const sockaddr* address,
                                           socklen_t length) const
{
    if (connect(socketDescriptor, address, length) == 0) {
        return 0;
    }
    return errno;
}

Connector::Connector(const AddressResolver& resolver, const NetworkOperations& network) noexcept
    : resolver_(resolver), network_(network)
{}

ConnectResult Connector::connectTo(const Endpoint& endpoint, Transport transport) const
{
    const ResolveResult resolved = resolver_.resolve(endpoint);
    if (!resolved) {
        return {Socket(), resolved.error};
    }

    ConnectionError lastError = ConnectionError::hostUnreachable;
    for (const ResolvedAddress& address : resolved.addresses) {
        SocketCreationResult created = network_.createSocket(transport, address.family);
        if (!created.socket) {
            lastError = created.errorNumber == 0 ? ConnectionError::socketCreationFailed
                                                 : connection_error_from_errno(created.errorNumber);
            continue;
        }

        const int error =
            network_.connectSocket(created.socket.get(), address.address(), address.length);
        if (error == 0) {
            return {std::move(created.socket), ConnectionError::none};
        }

        lastError = connection_error_from_errno(error);
    }

    return {Socket(), lastError};
}

ConnectResult connect_to(const Endpoint& endpoint, Transport transport)
{
    const SystemAddressResolver resolver;
    const SystemNetworkOperations network;
    return Connector(resolver, network).connectTo(endpoint, transport);
}

ConnectionError connection_error_from_errno(int errorNumber) noexcept
{
    switch (errorNumber) {
    case ENETUNREACH:
    case ENETDOWN:
        return ConnectionError::networkUnreachable;
    case EHOSTUNREACH:
    case EADDRNOTAVAIL:
        return ConnectionError::hostUnreachable;
    case ECONNREFUSED:
        return ConnectionError::connectionRefused;
    case ETIMEDOUT:
        return ConnectionError::timedOut;
    case EACCES:
    case EPERM:
        return ConnectionError::notAllowed;
    default:
        return ConnectionError::generalFailure;
    }
}

std::uint8_t socks5_reply_for(ConnectionError error) noexcept
{
    switch (error) {
    case ConnectionError::none:
        return SOCKS5_REP_SUCCESS;
    case ConnectionError::notAllowed:
        return SOCKS5_REP_NOT_ALLOWED;
    case ConnectionError::networkUnreachable:
        return SOCKS5_REP_NETWORK_UNREACHABLE;
    case ConnectionError::invalidEndpoint:
    case ConnectionError::dnsFailure:
    case ConnectionError::hostUnreachable:
        return SOCKS5_REP_HOST_UNREACHABLE;
    case ConnectionError::connectionRefused:
        return SOCKS5_REP_CONNECTION_REFUSED;
    case ConnectionError::timedOut:
        return SOCKS5_REP_TTL_EXPIRED;
    case ConnectionError::socketCreationFailed:
    case ConnectionError::generalFailure:
        return SOCKS5_REP_FAILURE;
    }
    return SOCKS5_REP_FAILURE;
}

const char* connection_error_name(ConnectionError error) noexcept
{
    switch (error) {
    case ConnectionError::none:
        return "none";
    case ConnectionError::invalidEndpoint:
        return "invalid endpoint";
    case ConnectionError::dnsFailure:
        return "DNS failure";
    case ConnectionError::socketCreationFailed:
        return "socket creation failed";
    case ConnectionError::networkUnreachable:
        return "network unreachable";
    case ConnectionError::hostUnreachable:
        return "host unreachable";
    case ConnectionError::connectionRefused:
        return "connection refused";
    case ConnectionError::timedOut:
        return "connection timed out";
    case ConnectionError::notAllowed:
        return "connection not allowed";
    case ConnectionError::generalFailure:
        return "general failure";
    }
    return "unknown";
}
