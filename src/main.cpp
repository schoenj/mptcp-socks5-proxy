#include "common.h"
#include "entry_mode.h"
#include "exit_mode.h"
#include "network_policy.h"
#include "relay_config.h"
#include "socket.h"

#include <arpa/inet.h>
#include <cstdlib>
#include <cstring>
#include <errno.h>
#include <iostream>
#include <memory>
#include <netinet/in.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <utility>

int main(int argc, char* argv[])
{
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    if (argc < 3) {
        std::cerr << "Usage:" << std::endl;
        std::cerr << "  Entry mode: " << argv[0] << " entry <localport> <remote-ip> <remote-port>"
                  << std::endl;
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
        std::cout << "Forwarding to " << remote_host << ":" << remote_port << " via MPTCP"
                  << std::endl;

    } else if (mode == "exit") {
        std::cout << "Starting in EXIT mode" << std::endl;
        std::cout << "Listening on port " << local_port << " (MPTCP)" << std::endl;
    } else {
        std::cerr << "Invalid mode: " << mode << std::endl;
        std::cerr << "Mode must be 'entry' or 'exit'" << std::endl;
        return 1;
    }

    RelayConfigResult configured = load_relay_config(mode);
    if (!configured) {
        std::cerr << "Invalid configuration: " << configured.error << std::endl;
        return 78;
    }
    const auto config = std::make_shared<const RelayConfig>(std::move(configured.config));

    if (config->targetPolicy.enabled()) {
        std::cout << "Target blocklist enabled; domain resolution is "
                  << (config->targetPolicy.resolvesDomains() ? "enabled" : "disabled") << std::endl;
        if (!config->targetPolicy.resolvesDomains()) {
            std::cout << "Warning: domain targets cannot be checked against IP networks"
                      << std::endl;
        }
    }
    if (mode == "exit") {
        std::cout << "Outbound route: " << upstream_type_name(config->upstream.type) << std::endl;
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
    addr.sin6_addr = in6addr_any; // :: (any IPv6 address)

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

        int activity = select(listener.get() + 1, &read_fds, nullptr, nullptr, &timeout);

        if (activity < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("select error");
            break;
        }

        if (activity == 0) {
            continue; // timeout
        }

        sockaddr_storage client_addr{};
        socklen_t client_len = sizeof(client_addr);
        int client_fd =
            accept(listener.get(), reinterpret_cast<sockaddr*>(&client_addr), &client_len);

        if (client_fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("accept failed");
            continue;
        }

        const sockaddr* clientAddress = reinterpret_cast<const sockaddr*>(&client_addr);
        const std::string clientIp = numeric_host(clientAddress).value_or("unknown");
        std::cout << "New connection from " << clientIp << std::endl;

        if (mode == "exit" && config->clientAllowlist.has_value() &&
            !config->clientAllowlist->contains(clientAddress)) {
            std::cerr << "Rejected connection from " << clientIp << " by client allowlist"
                      << std::endl;
            close(client_fd);
            continue;
        }

        std::thread client_thread([client_fd, mode, remote_host, remote_port, config]() {
            if (mode == "entry") {
                handle_entry_client(client_fd, remote_host, remote_port, config->targetPolicy);
            } else {
                handle_exit_client(client_fd, config->targetPolicy, config->upstream);
            }
        });
        client_thread.detach();
    }

    std::cout << "Server shutdown complete" << std::endl;

    return 0;
}
