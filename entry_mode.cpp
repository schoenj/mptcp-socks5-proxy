#include "entry_mode.h"
#include "common.h"
#include "socks5.h"
#include <iostream>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <errno.h>

void handle_entry_client(int client_fd, const std::string& remote_host, int remote_port) {
    std::cout << "Entry mode: Handling client connection" << std::endl;

    if (!handle_socks5_auth(client_fd)) {
        std::cerr << "SOCKS5 authentication failed" << std::endl;
        close(client_fd);
        return;
    }

    std::string target_host;
    int target_port;
    if (!handle_socks5_connect(client_fd, target_host, target_port)) {
        std::cerr << "SOCKS5 connection request failed" << std::endl;
        close(client_fd);
        return;
    }
    
    std::cout << "SOCKS5 request: " << target_host << ":" << target_port << std::endl;

    struct addrinfo hints, *result;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    
    std::string remote_port_str = std::to_string(remote_port);
    if (getaddrinfo(remote_host.c_str(), remote_port_str.c_str(), &hints, &result) != 0) {
        std::cerr << "Failed to resolve remote host: " << remote_host << std::endl;
        send_socks5_failure(client_fd, SOCKS5_REP_HOST_UNREACHABLE);
        close(client_fd);
        return;
    }

    int remote_fd = create_mptcp_socket(result->ai_family);
    if (remote_fd < 0) {
        std::cerr << "Failed to create MPTCP socket" << std::endl;
        send_socks5_failure(client_fd, SOCKS5_REP_FAILURE);
        freeaddrinfo(result);
        close(client_fd);
        return;
    }

    if (connect(remote_fd, result->ai_addr, result->ai_addrlen) < 0) {
        std::cerr << "Failed to connect to remote: " << strerror(errno) << std::endl;
        send_socks5_failure(client_fd, SOCKS5_REP_CONNECTION_REFUSED);
        close(remote_fd);
        freeaddrinfo(result);
        close(client_fd);
        return;
    }
    
    freeaddrinfo(result);
    
    std::cout << "Connected to remote via MPTCP: " << remote_host << ":" << remote_port << std::endl;
    unsigned char socks5_greeting[3] = {SOCKS5_VERSION, 0x01, SOCKS5_AUTH_NONE};
    if (send(remote_fd, socks5_greeting, 3, 0) != 3) {
        std::cerr << "Failed to send SOCKS5 greeting to remote" << std::endl;
        send_socks5_failure(client_fd, SOCKS5_REP_FAILURE);
        close(remote_fd);
        close(client_fd);
        return;
    }

    unsigned char auth_response[2];
    ssize_t auth_bytes = recv(remote_fd, auth_response, 2, 0);
    if (auth_bytes <= 0) {
        if (auth_bytes < 0) {
            std::cerr << "Remote SOCKS5 authentication recv error: " << strerror(errno) << std::endl;
        } else {
            std::cerr << "Remote SOCKS5 connection closed during authentication" << std::endl;
        }
        send_socks5_failure(client_fd, SOCKS5_REP_FAILURE);
        close(remote_fd);
        close(client_fd);
        return;
    }

    if (auth_bytes != 2 || auth_response[1] != SOCKS5_AUTH_NONE) {
        std::cerr << "Remote SOCKS5 authentication failed (received " << auth_bytes << " bytes)" << std::endl;
        send_socks5_failure(client_fd, SOCKS5_REP_FAILURE);
        close(remote_fd);
        close(client_fd);
        return;
    }

    unsigned char connect_request[512];
    int request_len = 0;
    connect_request[request_len++] = SOCKS5_VERSION;
    connect_request[request_len++] = SOCKS5_CMD_CONNECT;
    connect_request[request_len++] = 0x00; // Reserved

    struct in_addr ipv4;
    struct in6_addr ipv6;
    if (inet_pton(AF_INET, target_host.c_str(), &ipv4) == 1) {
        connect_request[request_len++] = SOCKS5_ATYP_IPV4;
        memcpy(connect_request + request_len, &ipv4, 4);
        request_len += 4;
    } else if (inet_pton(AF_INET6, target_host.c_str(), &ipv6) == 1) {
        connect_request[request_len++] = SOCKS5_ATYP_IPV6;
        memcpy(connect_request + request_len, &ipv6, 16);
        request_len += 16;
    } else {
        // Domain name
        connect_request[request_len++] = SOCKS5_ATYP_DOMAIN;
        connect_request[request_len++] = target_host.length();
        memcpy(connect_request + request_len, target_host.c_str(), target_host.length());
        request_len += target_host.length();
    }
    
    connect_request[request_len++] = (target_port >> 8) & 0xFF;
    connect_request[request_len++] = target_port & 0xFF;
    
    if (send(remote_fd, connect_request, request_len, 0) != request_len) {
        std::cerr << "Failed to send connect request to remote" << std::endl;
        send_socks5_failure(client_fd, SOCKS5_REP_FAILURE);
        close(remote_fd);
        close(client_fd);
        return;
    }

    unsigned char connect_response[256];
    ssize_t n = recv(remote_fd, connect_response, 4, 0);

    if (n <= 0) {
        if (n < 0) {
            std::cerr << "Failed to read connect response header from remote: " << strerror(errno) << std::endl;
        } else {
            std::cerr << "Remote connection closed before sending connect response" << std::endl;
        }
        send_socks5_failure(client_fd, SOCKS5_REP_FAILURE);
        close(remote_fd);
        close(client_fd);
        return;
    }

    if (n < 4) {
        std::cerr << "Incomplete connect response header from remote (got " << n << " bytes, expected 4)" << std::endl;
        send_socks5_failure(client_fd, SOCKS5_REP_FAILURE);
        close(remote_fd);
        close(client_fd);
        return;
    }

    int remaining_bytes = 0;
    if (connect_response[3] == SOCKS5_ATYP_IPV4) {
        remaining_bytes = 6; // 4 bytes IP + 2 bytes port
    } else if (connect_response[3] == SOCKS5_ATYP_IPV6) {
        remaining_bytes = 18; // 16 bytes IP + 2 bytes port
    } else if (connect_response[3] == SOCKS5_ATYP_DOMAIN) {
        // Read domain length byte
        unsigned char len;
        ssize_t len_bytes = recv(remote_fd, &len, 1, 0);
        if (len_bytes <= 0) {
            if (len_bytes < 0) {
                std::cerr << "Failed to read domain length from remote: " << strerror(errno) << std::endl;
            } else {
                std::cerr << "Remote connection closed while reading domain length" << std::endl;
            }
            send_socks5_failure(client_fd, SOCKS5_REP_FAILURE);
            close(remote_fd);
            close(client_fd);
            return;
        }
        remaining_bytes = len + 2; // domain + 2 bytes port
    }
    
    if (remaining_bytes > 0) {
        ssize_t remaining = recv(remote_fd, connect_response + 4, remaining_bytes, 0);

        if (remaining <= 0) {
            if (remaining < 0) {
                std::cerr << "Failed to read complete connect response from remote: " << strerror(errno) << std::endl;
            } else {
                std::cerr << "Remote connection closed while reading connect response" << std::endl;
            }
            send_socks5_failure(client_fd, SOCKS5_REP_FAILURE);
            close(remote_fd);
            close(client_fd);
            return;
        }

        if (remaining != remaining_bytes) {
            std::cerr << "Incomplete connect response from remote (got " << remaining << " bytes, expected " << remaining_bytes << ")" << std::endl;
            send_socks5_failure(client_fd, SOCKS5_REP_FAILURE);
            close(remote_fd);
            close(client_fd);
            return;
        }
    }
    
    if (connect_response[1] != SOCKS5_REP_SUCCESS) {
        std::cerr << "Remote SOCKS5 connection failed: " << (int)connect_response[1] << std::endl;
        send_socks5_failure(client_fd, connect_response[1]);
        close(remote_fd);
        close(client_fd);
        return;
    }

    send_socks5_success(client_fd);
    std::cout << "Tunnel established: Client <-TCP-> Entry <-MPTCP-> Exit <-TCP-> " << target_host << ":" << target_port << std::endl;
    relay_data(client_fd, remote_fd);
    close(remote_fd);
    close(client_fd);
    std::cout << "Connection closed" << std::endl;
}
