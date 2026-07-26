#include "entry_mode.h"
#include "common.h"
#include "socket.h"
#include "socks5.h"
#include "socks5_client.h"
#include <iostream>
#include <cstring>
#include <sys/socket.h>
#include <netdb.h>
#include <errno.h>

void handle_entry_client(int client_fd, const std::string& remote_host, int remote_port) {
    Socket client(client_fd);
    std::cout << "Entry mode: Handling client connection" << std::endl;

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
    
    std::string remote_port_str = std::to_string(remote_port);
    if (getaddrinfo(remote_host.c_str(), remote_port_str.c_str(), &hints, &result) != 0) {
        std::cerr << "Failed to resolve remote host: " << remote_host << std::endl;
        send_socks5_failure(client.get(), SOCKS5_REP_HOST_UNREACHABLE);
        return;
    }

    Socket remote(create_mptcp_socket(result->ai_family));
    if (!remote) {
        std::cerr << "Failed to create MPTCP socket" << std::endl;
        send_socks5_failure(client.get(), SOCKS5_REP_FAILURE);
        freeaddrinfo(result);
        return;
    }

    if (connect(remote.get(), result->ai_addr, result->ai_addrlen) < 0) {
        std::cerr << "Failed to connect to remote: " << strerror(errno) << std::endl;
        send_socks5_failure(client.get(), SOCKS5_REP_CONNECTION_REFUSED);
        freeaddrinfo(result);
        return;
    }
    
    freeaddrinfo(result);
    
    std::cout << "Connected to remote via MPTCP: " << remote_host << ":" << remote_port << std::endl;
    Socks5Client exit_proxy(remote.get());
    if (!exit_proxy.authenticate()) {
        std::cerr << "Remote SOCKS5 authentication failed" << std::endl;
        send_socks5_failure(client.get(), SOCKS5_REP_FAILURE);
        return;
    }

    const auto reply = exit_proxy.requestConnection(request);
    if (!reply) {
        send_socks5_failure(client.get(), SOCKS5_REP_FAILURE);
        return;
    }
    if (*reply != SOCKS5_REP_SUCCESS) {
        std::cerr << "Remote SOCKS5 connection failed: "
                  << static_cast<int>(*reply) << std::endl;
        send_socks5_failure(client.get(), *reply);
        return;
    }

    send_socks5_success(client.get());
    std::cout << "Tunnel established: Client <-TCP-> Entry <-MPTCP-> Exit <-TCP-> "
              << request.host << ":" << request.port << std::endl;
    relay_data(client.get(), remote.get());
    std::cout << "Connection closed" << std::endl;
}
