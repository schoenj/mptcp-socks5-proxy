#include "exit_mode.h"
#include "common.h"
#include "socket.h"
#include "socks5.h"
#include <iostream>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <netdb.h>
#include <errno.h>

void handle_exit_client(int client_fd) {
    Socket client(client_fd);
    std::cout << "Exit mode: Handling MPTCP client connection" << std::endl;

    if (!handle_socks5_auth(client.get())) {
        std::cerr << "SOCKS5 authentication failed" << std::endl;
        return;
    }

    Socks5Request request;
    if (!handle_socks5_connect(client.get(), request)) {
        std::cerr << "SOCKS5 connection request failed" << std::endl;
        return;
    }
    
    std::cout << "SOCKS5 request: " << request.host << ":"
              << request.port << std::endl;

    struct addrinfo hints, *result;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    
    std::string target_port_str = std::to_string(request.port);
    if (getaddrinfo(request.host.c_str(), target_port_str.c_str(), &hints, &result) != 0) {
        std::cerr << "Failed to resolve target: " << request.host << std::endl;
        send_socks5_failure(client.get(), SOCKS5_REP_HOST_UNREACHABLE);
        return;
    }

    Socket target(create_tcp_socket(result->ai_family));
    if (!target) {
        std::cerr << "Failed to create TCP socket" << std::endl;
        send_socks5_failure(client.get(), SOCKS5_REP_FAILURE);
        freeaddrinfo(result);
        return;
    }

    if (connect(target.get(), result->ai_addr, result->ai_addrlen) < 0) {
        std::cerr << "Failed to connect to target: " << strerror(errno) << std::endl;
        send_socks5_failure(client.get(), SOCKS5_REP_CONNECTION_REFUSED);
        freeaddrinfo(result);
        return;
    }
    
    freeaddrinfo(result);
    std::cout << "Connected to target via TCP: " << request.host << ":"
              << request.port << std::endl;
    send_socks5_success(client.get());
    std::cout << "Tunnel established: Entry <-MPTCP-> Exit <-TCP-> "
              << request.host << ":" << request.port << std::endl;
    relay_data(client.get(), target.get());
    std::cout << "Connection closed" << std::endl;
}
