#ifndef SOCKS5_H
#define SOCKS5_H

#include <string>

struct Socks5Request {
    std::string host;
    int port = 0;
};

bool handle_socks5_auth(int client_fd);
bool handle_socks5_connect(int client_fd, Socks5Request& request);
void send_socks5_success(int client_fd);
void send_socks5_failure(int client_fd, unsigned char rep);

#endif
