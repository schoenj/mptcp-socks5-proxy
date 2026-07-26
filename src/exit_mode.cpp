#include "exit_mode.h"

#include "common.h"
#include "connection.h"
#include "socket.h"
#include "socks5.h"
#include "upstream.h"

#include <iostream>
#include <utility>

void handle_exit_client(int client_fd, const TargetPolicy& targetPolicy,
                        const UpstreamConfig& upstream)
{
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

    std::cout << "SOCKS5 request: " << request.host << ":" << request.port << std::endl;

    const TargetConnector connector(targetPolicy, upstream);
    ConnectResult connected = connector.connectTo({request.host, request.port});
    if (!connected) {
        std::cerr << "Failed to connect to target " << request.host << ":" << request.port << ": "
                  << connection_error_name(connected.error) << std::endl;
        send_socks5_failure(client.get(), socks5_reply_for(connected.error));
        return;
    }

    Socket target = std::move(connected.socket);
    std::cout << "Connected to target via " << upstream_type_name(upstream.type) << ": "
              << request.host << ":" << request.port << std::endl;
    send_socks5_success(client.get());
    std::cout << "Tunnel established: Entry <-MPTCP-> Exit <-TCP-> " << request.host << ":"
              << request.port << std::endl;
    relay_data(client.get(), target.get());
    std::cout << "Connection closed" << std::endl;
}
