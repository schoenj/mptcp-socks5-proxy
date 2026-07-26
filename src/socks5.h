#ifndef SOCKS5_H
#define SOCKS5_H

#include <string>

bool handle_socks5_auth(int client_fd);
bool handle_socks5_connect(int client_fd, std::string& target_host, int& target_port);
void send_socks5_success(int client_fd);
void send_socks5_failure(int client_fd, unsigned char rep);

#endif
