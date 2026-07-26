#include "socks5_client.h"

#include "common.h"
#include "socket_io.h"

#include <arpa/inet.h>
#include <array>
#include <iostream>
#include <utility>
#include <vector>

namespace {

std::optional<std::vector<std::uint8_t>> encode_request(const Socks5Request& request)
{
    if (request.port < 1 || request.port > 65535) {
        return std::nullopt;
    }

    std::vector<std::uint8_t> bytes{SOCKS5_VERSION, SOCKS5_CMD_CONNECT, 0x00};

    in_addr ipv4{};
    in6_addr ipv6{};
    if (inet_pton(AF_INET, request.host.c_str(), &ipv4) == 1) {
        bytes.push_back(SOCKS5_ATYP_IPV4);
        const auto* address = reinterpret_cast<const std::uint8_t*>(&ipv4);
        bytes.insert(bytes.end(), address, address + sizeof(ipv4));
    } else if (inet_pton(AF_INET6, request.host.c_str(), &ipv6) == 1) {
        bytes.push_back(SOCKS5_ATYP_IPV6);
        const auto* address = reinterpret_cast<const std::uint8_t*>(&ipv6);
        bytes.insert(bytes.end(), address, address + sizeof(ipv6));
    } else {
        if (request.host.empty() || request.host.size() > 255) {
            return std::nullopt;
        }

        bytes.push_back(SOCKS5_ATYP_DOMAIN);
        bytes.push_back(static_cast<std::uint8_t>(request.host.size()));
        bytes.insert(bytes.end(), request.host.begin(), request.host.end());
    }

    bytes.push_back(static_cast<std::uint8_t>((request.port >> 8) & 0xff));
    bytes.push_back(static_cast<std::uint8_t>(request.port & 0xff));
    return bytes;
}

bool discard_response_address(int socket, std::uint8_t address_type)
{
    std::size_t size = 0;
    switch (address_type) {
    case SOCKS5_ATYP_IPV4:
    case SOCKS5_ATYP_IPV6:
        size = address_type == SOCKS5_ATYP_IPV4 ? 4 + 2 : 16 + 2;
        break;
    case SOCKS5_ATYP_DOMAIN: {
        std::uint8_t domain_length = 0;
        if (!receive_exact(socket, &domain_length, sizeof(domain_length))) {
            return false;
        }
        size = domain_length + 2;
        break;
    }
    default:
        return false;
    }

    std::vector<std::uint8_t> ignored(size);
    return receive_exact(socket, ignored.data(), ignored.size());
}

} // namespace

Socks5Client::Socks5Client(int socket, std::string username, std::string password)
    : socket_(socket), username_(std::move(username)), password_(std::move(password))
{}

bool Socks5Client::authenticate()
{
    const bool usesCredentials = !username_.empty() || !password_.empty();
    if (usesCredentials && (username_.empty() || password_.empty() || username_.size() > 255 ||
                            password_.size() > 255)) {
        std::cerr << "Invalid SOCKS5 upstream credentials" << std::endl;
        return false;
    }

    const auto authenticationMethod = static_cast<std::uint8_t>(
        usesCredentials ? SOCKS5_AUTH_USERNAME_PASSWORD : SOCKS5_AUTH_NONE);
    const std::array<std::uint8_t, 3> greeting{{SOCKS5_VERSION, 0x01, authenticationMethod}};
    if (!send_all(socket_, greeting.data(), greeting.size())) {
        std::cerr << "Failed to send SOCKS5 greeting to remote" << std::endl;
        return false;
    }

    std::array<std::uint8_t, 2> response{};
    if (!receive_exact(socket_, response.data(), response.size())) {
        std::cerr << "Failed to read remote SOCKS5 authentication response" << std::endl;
        return false;
    }

    const std::uint8_t expectedMethod =
        usesCredentials ? SOCKS5_AUTH_USERNAME_PASSWORD : SOCKS5_AUTH_NONE;
    if (response[0] != SOCKS5_VERSION || response[1] != expectedMethod) {
        return false;
    }
    if (!usesCredentials) {
        return true;
    }

    std::vector<std::uint8_t> authentication{0x01, static_cast<std::uint8_t>(username_.size())};
    authentication.insert(authentication.end(), username_.begin(), username_.end());
    authentication.push_back(static_cast<std::uint8_t>(password_.size()));
    authentication.insert(authentication.end(), password_.begin(), password_.end());
    if (!send_all(socket_, authentication.data(), authentication.size())) {
        return false;
    }

    std::array<std::uint8_t, 2> authenticationResponse{};
    return receive_exact(socket_, authenticationResponse.data(), authenticationResponse.size()) &&
           authenticationResponse[0] == 0x01 && authenticationResponse[1] == 0x00;
}

std::optional<std::uint8_t> Socks5Client::requestConnection(const Socks5Request& request)
{
    const auto encoded = encode_request(request);
    if (!encoded || !send_all(socket_, encoded->data(), encoded->size())) {
        std::cerr << "Failed to send connect request to remote" << std::endl;
        return std::nullopt;
    }

    std::array<std::uint8_t, 4> header{};
    if (!receive_exact(socket_, header.data(), header.size()) || header[0] != SOCKS5_VERSION ||
        !discard_response_address(socket_, header[3])) {
        std::cerr << "Failed to read connect response from remote" << std::endl;
        return std::nullopt;
    }

    return header[1];
}
