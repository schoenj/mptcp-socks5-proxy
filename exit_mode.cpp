#include "exit_mode.h"
#include "common.h"
#include "socks5.h"
#include <iostream>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <netdb.h>
#include <errno.h>

void handle_exit_client(int client_fd) {
    std::cout << "Exit mode: Handling MPTCP client connection" << std::endl;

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
    
    std::string target_port_str = std::to_string(target_port);
    if (getaddrinfo(target_host.c_str(), target_port_str.c_str(), &hints, &result) != 0) {
        std::cerr << "Failed to resolve target: " << target_host << std::endl;
        send_socks5_failure(client_fd, SOCKS5_REP_HOST_UNREACHABLE);
        close(client_fd);
        return;
    }

    int target_fd = create_tcp_socket(result->ai_family);
    if (target_fd < 0) {
        std::cerr << "Failed to create TCP socket" << std::endl;
        send_socks5_failure(client_fd, SOCKS5_REP_FAILURE);
        freeaddrinfo(result);
        close(client_fd);
        return;
    }

    if (connect(target_fd, result->ai_addr, result->ai_addrlen) < 0) {
        std::cerr << "Failed to connect to target: " << strerror(errno) << std::endl;
        send_socks5_failure(client_fd, SOCKS5_REP_CONNECTION_REFUSED);
        close(target_fd);
        freeaddrinfo(result);
        close(client_fd);
        return;
    }
    
    freeaddrinfo(result);
    std::cout << "Connected to target via TCP: " << target_host << ":" << target_port << std::endl;
    send_socks5_success(client_fd);
    std::cout << "Tunnel established: Entry <-MPTCP-> Exit <-TCP-> " << target_host << ":" << target_port << std::endl;
    relay_data(client_fd, target_fd);
    close(target_fd);
    close(client_fd);
    std::cout << "Connection closed" << std::endl;
}
