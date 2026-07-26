#ifndef SOCKS5_CLIENT_H
#define SOCKS5_CLIENT_H

#include "socks5.h"

#include <cstdint>
#include <optional>
#include <string>

class Socks5Client
{
  public:
    explicit Socks5Client(int socket, std::string username = {}, std::string password = {});

    bool authenticate();
    std::optional<std::uint8_t> requestConnection(const Socks5Request& request);

  private:
    int socket_;
    std::string username_;
    std::string password_;
};

#endif
