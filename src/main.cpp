#include "common.h"
#include "entry_mode.h"
#include "exit_mode.h"
#include "socket.h"
#include <iostream>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>
#include <errno.h>
#include <sys/select.h>
#include <thread>

int main(int argc, char* argv[]) {
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    if (argc < 3) {
        std::cerr << "Usage:" << std::endl;
        std::cerr << "  Entry mode: " << argv[0] << " entry <localport> <remote-ip> <remote-port>" << std::endl;
        std::cerr << "  Exit mode:  " << argv[0] << " exit <localport>" << std::endl;
        return 1;
    }
    
    std::string mode = argv[1];
    int local_port = std::atoi(argv[2]);
    
    if (local_port <= 0 || local_port > 65535) {
        std::cerr << "Invalid local port: " << local_port << std::endl;
        return 1;
    }
    
    std::string remote_host;
    int remote_port = 0;
    
    if (mode == "entry") {
        if (argc != 5) {
            std::cerr << "Entry mode requires: <localport> <remote-ip> <remote-port>" << std::endl;
            return 1;
        }
        remote_host = argv[3];
        remote_port = std::atoi(argv[4]);
        
        if (remote_port <= 0 || remote_port > 65535) {
            std::cerr << "Invalid remote port: " << remote_port << std::endl;
            return 1;
        }
        
        std::cout << "Starting in ENTRY mode" << std::endl;
        std::cout << "Listening on port " << local_port << std::endl;
        std::cout << "Forwarding to " << remote_host << ":" << remote_port << " via MPTCP" << std::endl;
        
    } else if (mode == "exit") {
        std::cout << "Starting in EXIT mode" << std::endl;
        std::cout << "Listening on port " << local_port << " (MPTCP)" << std::endl;
    } else {
        std::cerr << "Invalid mode: " << mode << std::endl;
        std::cerr << "Mode must be 'entry' or 'exit'" << std::endl;
        return 1;
    }
    
    // Create listening socket for dual-stack (IPv4 and IPv6)
    // We use AF_INET6 with IPV6_V6ONLY=0 to accept both IPv4 and IPv6 connections
    // on a single socket. This binds to [::]:port which also accepts IPv4 connections
    // mapped as ::ffff:x.x.x.x
    Socket listener;
    if (mode == "entry") {
        // Entry mode: TCP listener
        listener.reset(create_tcp_socket(AF_INET6));
    } else {
        // Exit mode: MPTCP listener
        listener.reset(create_mptcp_socket(AF_INET6));
    }
    
    if (!listener) {
        std::cerr << "Failed to create listening socket" << std::endl;
        return 1;
    }
    
    // Disable IPV6_V6ONLY to enable dual-stack mode
    // This allows the socket to accept both IPv4 and IPv6 connections
    int no = 0;
    if (setsockopt(listener.get(), IPPROTO_IPV6, IPV6_V6ONLY, &no, sizeof(no)) < 0) {
        perror("Warning: Failed to disable IPV6_V6ONLY (dual-stack mode may not work)");
        // Continue anyway - some systems may not support this option
    }
    
    // Bind to [::]:port (any IPv6 address, which also accepts IPv4 with dual-stack)
    struct sockaddr_in6 addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin6_family = AF_INET6;
    addr.sin6_port = htons(local_port);
    addr.sin6_addr = in6addr_any;  // :: (any IPv6 address)
    
    if (bind(listener.get(), (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("Failed to bind");
        return 1;
    }

    if (listen(listener.get(), 10) < 0) {
        perror("Failed to listen");
        return 1;
    }
    
    std::cout << "Server started successfully" << std::endl;

    while (running) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(listener.get(), &read_fds);
        
        struct timeval timeout;
        timeout.tv_sec = 1;
        timeout.tv_usec = 0;
        
        int activity =
            select(listener.get() + 1, &read_fds, NULL, NULL, &timeout);
        
        if (activity < 0) {
            if (errno == EINTR) continue;
            perror("select error");
            break;
        }
        
        if (activity == 0) continue; // timeout
        
        struct sockaddr_in6 client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_fd =
            accept(listener.get(), (struct sockaddr*)&client_addr, &client_len);
        
        if (client_fd < 0) {
            if (errno == EINTR) continue;
            perror("accept failed");
            continue;
        }
        
        char client_ip[INET6_ADDRSTRLEN];
        inet_ntop(AF_INET6, &client_addr.sin6_addr, client_ip, INET6_ADDRSTRLEN);
        std::cout << "New connection from " << client_ip << std::endl;

        std::thread client_thread([client_fd, &mode, &remote_host, &remote_port]() {
            if (mode == "entry") {
                handle_entry_client(client_fd, remote_host, remote_port);
            } else {
                handle_exit_client(client_fd);
            }
        });
        client_thread.detach();
    }
    
    std::cout << "Server shutdown complete" << std::endl;
    
    return 0;
}
