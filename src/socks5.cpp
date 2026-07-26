#include "socks5.h"

#include "common.h"
#include "socket_io.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <vector>

#include <arpa/inet.h>
#include <netinet/in.h>

namespace {

bool read_port(int socket, int& port)
{
    std::array<std::uint8_t, 2> bytes{};
    if (!receive_exact(socket, bytes.data(), bytes.size())) {
        std::cerr << "Failed to read SOCKS5 port" << std::endl;
        return false;
    }

    port = (static_cast<int>(bytes[0]) << 8) | bytes[1];
    return true;
}

bool read_ipv4_address(int socket, Socks5Request& request)
{
    std::array<std::uint8_t, 4> address{};
    if (!receive_exact(socket, address.data(), address.size())) {
        std::cerr << "Failed to read SOCKS5 IPv4 address" << std::endl;
        return false;
    }

    std::array<char, INET_ADDRSTRLEN> text{};
    if (inet_ntop(AF_INET, address.data(), text.data(), text.size()) == nullptr) {
        std::cerr << "Failed to format SOCKS5 IPv4 address" << std::endl;
        return false;
    }

    request.host = text.data();
    return read_port(socket, request.port);
}

bool read_ipv6_address(int socket, Socks5Request& request)
{
    std::array<std::uint8_t, 16> address{};
    if (!receive_exact(socket, address.data(), address.size())) {
        std::cerr << "Failed to read SOCKS5 IPv6 address" << std::endl;
        return false;
    }

    std::array<char, INET6_ADDRSTRLEN> text{};
    if (inet_ntop(AF_INET6, address.data(), text.data(), text.size()) == nullptr) {
        std::cerr << "Failed to format SOCKS5 IPv6 address" << std::endl;
        return false;
    }

    request.host = text.data();
    return read_port(socket, request.port);
}

bool read_domain(int socket, Socks5Request& request)
{
    std::uint8_t length = 0;
    if (!receive_exact(socket, &length, sizeof(length))) {
        std::cerr << "Failed to read SOCKS5 domain length" << std::endl;
        return false;
    }
    if (length == 0) {
        std::cerr << "SOCKS5 domain must not be empty" << std::endl;
        return false;
    }

    std::vector<char> domain(length);
    if (!receive_exact(socket, domain.data(), domain.size())) {
        std::cerr << "Failed to read SOCKS5 domain" << std::endl;
        return false;
    }

    request.host.assign(domain.begin(), domain.end());
    return read_port(socket, request.port);
}

void send_reply(int socket, std::uint8_t reply)
{
    const std::array<std::uint8_t, 10> response{{
        SOCKS5_VERSION, reply, 0x00, SOCKS5_ATYP_IPV4,
        0, 0, 0, 0,
        0, 0
    }};
    send_all(socket, response.data(), response.size());
}

} // namespace

bool handle_socks5_auth(int client_fd)
{
    std::array<std::uint8_t, 2> greeting{};
    if (!receive_exact(client_fd, greeting.data(), greeting.size())) {
        std::cerr << "Failed to read SOCKS5 greeting" << std::endl;
        return false;
    }

    if (greeting[0] != SOCKS5_VERSION) {
        std::cerr << "Invalid SOCKS5 version: "
                  << static_cast<int>(greeting[0]) << std::endl;
        return false;
    }

    const auto method_count = greeting[1];
    if (method_count == 0) {
        std::cerr << "No authentication methods provided" << std::endl;
        return false;
    }

    std::vector<std::uint8_t> methods(method_count);
    if (!receive_exact(client_fd, methods.data(), methods.size())) {
        std::cerr << "Failed to read SOCKS5 authentication methods" << std::endl;
        return false;
    }

    if (std::find(methods.begin(), methods.end(), SOCKS5_AUTH_NONE) ==
        methods.end()) {
        const std::array<std::uint8_t, 2> response{{
            SOCKS5_VERSION, SOCKS5_AUTH_NO_ACCEPTABLE_METHOD
        }};
        send_all(client_fd, response.data(), response.size());
        return false;
    }

    const std::array<std::uint8_t, 2> response{{
        SOCKS5_VERSION, SOCKS5_AUTH_NONE
    }};
    if (!send_all(client_fd, response.data(), response.size())) {
        std::cerr << "Failed to send SOCKS5 authentication response" << std::endl;
        return false;
    }

    return true;
}

bool handle_socks5_connect(int client_fd, Socks5Request& request)
{
    std::array<std::uint8_t, 4> header{};
    if (!receive_exact(client_fd, header.data(), header.size())) {
        std::cerr << "Failed to read SOCKS5 request header" << std::endl;
        return false;
    }

    if (header[0] != SOCKS5_VERSION) {
        std::cerr << "Invalid SOCKS5 version in request" << std::endl;
        return false;
    }

    if (header[2] != 0x00) {
        std::cerr << "Invalid SOCKS5 reserved byte" << std::endl;
        return false;
    }

    if (header[1] != SOCKS5_CMD_CONNECT) {
        std::cerr << "Unsupported SOCKS5 command: "
                  << static_cast<int>(header[1]) << std::endl;
        send_socks5_failure(client_fd, SOCKS5_REP_COMMAND_NOT_SUPPORTED);
        return false;
    }

    switch (header[3]) {
    case SOCKS5_ATYP_IPV4:
        return read_ipv4_address(client_fd, request);
    case SOCKS5_ATYP_DOMAIN:
        return read_domain(client_fd, request);
    case SOCKS5_ATYP_IPV6:
        return read_ipv6_address(client_fd, request);
    default:
        std::cerr << "Unsupported address type: "
                  << static_cast<int>(header[3]) << std::endl;
        send_socks5_failure(
            client_fd, SOCKS5_REP_ADDRESS_TYPE_NOT_SUPPORTED);
        return false;
    }
}

void send_socks5_success(int client_fd)
{
    send_reply(client_fd, SOCKS5_REP_SUCCESS);
}

void send_socks5_failure(int client_fd, unsigned char rep)
{
    send_reply(client_fd, rep);
}
