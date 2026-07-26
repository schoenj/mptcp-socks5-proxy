#ifndef SOCKS5_CLIENT_H
#define SOCKS5_CLIENT_H

#include "socks5.h"

#include <cstdint>
#include <optional>

class Socks5Client {
public:
    explicit Socks5Client(int socket) noexcept;

    bool authenticate();
    std::optional<std::uint8_t> requestConnection(
        const Socks5Request& request);

private:
    int socket_;
};

#endif
