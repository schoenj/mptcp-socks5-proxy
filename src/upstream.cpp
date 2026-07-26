#include "upstream.h"

#include "common.h"
#include "socket_io.h"
#include "socks5.h"
#include "socks5_client.h"

#include <array>
#include <cctype>
#include <string>
#include <utility>

namespace {

std::string base64_encode(const std::string& input)
{
    static constexpr char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string encoded;
    encoded.reserve(((input.size() + 2) / 3) * 4);

    for (std::size_t index = 0; index < input.size(); index += 3) {
        const auto first = static_cast<unsigned char>(input[index]);
        const auto second =
            index + 1 < input.size() ? static_cast<unsigned char>(input[index + 1]) : 0;
        const auto third =
            index + 2 < input.size() ? static_cast<unsigned char>(input[index + 2]) : 0;
        const unsigned int value = (static_cast<unsigned int>(first) << 16U) |
                                   (static_cast<unsigned int>(second) << 8U) |
                                   static_cast<unsigned int>(third);

        encoded.push_back(alphabet[(value >> 18U) & 0x3fU]);
        encoded.push_back(alphabet[(value >> 12U) & 0x3fU]);
        encoded.push_back(index + 1 < input.size() ? alphabet[(value >> 6U) & 0x3fU] : '=');
        encoded.push_back(index + 2 < input.size() ? alphabet[value & 0x3fU] : '=');
    }
    return encoded;
}

std::string http_authority(const Endpoint& endpoint)
{
    const bool isIpv6 = endpoint.host.find(':') != std::string::npos;
    return (isIpv6 ? "[" + endpoint.host + "]" : endpoint.host) + ":" +
           std::to_string(endpoint.port);
}

ConnectionError error_from_http_status(int status) noexcept
{
    if (status >= 200 && status < 300) {
        return ConnectionError::none;
    }
    if (status == 403 || status == 407) {
        return ConnectionError::notAllowed;
    }
    if (status == 502) {
        return ConnectionError::hostUnreachable;
    }
    if (status == 504) {
        return ConnectionError::timedOut;
    }
    return ConnectionError::generalFailure;
}

ConnectionError error_from_socks5_reply(std::uint8_t reply) noexcept
{
    switch (reply) {
    case SOCKS5_REP_SUCCESS:
        return ConnectionError::none;
    case SOCKS5_REP_NOT_ALLOWED:
        return ConnectionError::notAllowed;
    case SOCKS5_REP_NETWORK_UNREACHABLE:
        return ConnectionError::networkUnreachable;
    case SOCKS5_REP_HOST_UNREACHABLE:
        return ConnectionError::hostUnreachable;
    case SOCKS5_REP_CONNECTION_REFUSED:
        return ConnectionError::connectionRefused;
    case SOCKS5_REP_TTL_EXPIRED:
        return ConnectionError::timedOut;
    default:
        return ConnectionError::generalFailure;
    }
}

} // namespace

bool ProxyCredentials::configured() const noexcept
{
    return !username.empty() || !password.empty();
}

TargetConnector::TargetConnector(const TargetPolicy& policy, UpstreamConfig upstream)
    : policy_(policy), upstream_(std::move(upstream))
{}

ConnectResult TargetConnector::connectTo(const Endpoint& target) const
{
    const SystemAddressResolver resolver;
    const TargetSelection selected = policy_.select(target, resolver);
    if (!selected) {
        return {Socket(), selected.error};
    }

    ConnectionError lastError = ConnectionError::hostUnreachable;
    for (const Endpoint& candidate : selected.endpoints) {
        ConnectResult result = connectCandidate(candidate);
        if (result) {
            return result;
        }
        lastError = result.error;
    }
    return {Socket(), lastError};
}

ConnectResult TargetConnector::connectCandidate(const Endpoint& target) const
{
    if (upstream_.type == UpstreamType::direct) {
        return connect_to(target, Transport::tcp);
    }

    ConnectResult connected = connect_to(upstream_.endpoint, Transport::tcp);
    if (!connected) {
        return connected;
    }

    const ConnectionError handshake =
        upstream_.type == UpstreamType::http
            ? perform_http_connect(connected.socket.get(), target, upstream_.credentials)
            : perform_socks5_connect(connected.socket.get(), target, upstream_.credentials);
    if (handshake != ConnectionError::none) {
        return {Socket(), handshake};
    }
    return connected;
}

ConnectionError perform_http_connect(int socket, const Endpoint& target,
                                     const ProxyCredentials& credentials)
{
    if (target.host.empty() || target.port < 1 || target.port > 65535) {
        return ConnectionError::invalidEndpoint;
    }

    const std::string authority = http_authority(target);
    std::string request = "CONNECT " + authority + " HTTP/1.1\r\nHost: " + authority + "\r\n";
    if (credentials.configured()) {
        request += "Proxy-Authorization: Basic " +
                   base64_encode(credentials.username + ":" + credentials.password) + "\r\n";
    }
    request += "Proxy-Connection: Keep-Alive\r\n\r\n";
    if (!send_all(socket, request.data(), request.size())) {
        return ConnectionError::generalFailure;
    }

    std::string response;
    response.reserve(512);
    std::array<char, 1> byte{};
    while (response.size() < 8192 && response.find("\r\n\r\n") == std::string::npos) {
        if (!receive_exact(socket, byte.data(), byte.size())) {
            return ConnectionError::generalFailure;
        }
        response.push_back(byte[0]);
    }
    if (response.find("\r\n\r\n") == std::string::npos) {
        return ConnectionError::generalFailure;
    }

    const auto firstSpace = response.find(' ');
    if (response.rfind("HTTP/", 0) != 0 || firstSpace == std::string::npos ||
        firstSpace + 4 > response.size()) {
        return ConnectionError::generalFailure;
    }

    const std::string statusText = response.substr(firstSpace + 1, 3);
    if (!std::isdigit(static_cast<unsigned char>(statusText[0])) ||
        !std::isdigit(static_cast<unsigned char>(statusText[1])) ||
        !std::isdigit(static_cast<unsigned char>(statusText[2]))) {
        return ConnectionError::generalFailure;
    }
    const int status =
        (statusText[0] - '0') * 100 + (statusText[1] - '0') * 10 + statusText[2] - '0';
    return error_from_http_status(status);
}

ConnectionError perform_socks5_connect(int socket, const Endpoint& target,
                                       const ProxyCredentials& credentials)
{
    Socks5Client client(socket, credentials.username, credentials.password);
    if (!client.authenticate()) {
        return ConnectionError::generalFailure;
    }

    const auto reply = client.requestConnection({target.host, target.port});
    return reply.has_value() ? error_from_socks5_reply(*reply) : ConnectionError::generalFailure;
}

const char* upstream_type_name(UpstreamType type) noexcept
{
    switch (type) {
    case UpstreamType::direct:
        return "direct";
    case UpstreamType::http:
        return "HTTP CONNECT";
    case UpstreamType::socks5:
        return "SOCKS5";
    }
    return "unknown";
}
