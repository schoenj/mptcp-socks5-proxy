#include "common.h"
#include <iostream>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <sys/select.h>
#include <errno.h>

bool running = true;

void signal_handler(int signum) {
    std::cout << "\nReceived signal " << signum << ", shutting down..." << std::endl;
    running = false;
}

int set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

int create_mptcp_socket(int family) {
    int sock = socket(family, SOCK_STREAM, IPPROTO_MPTCP);
    if (sock < 0) {
        perror("Failed to create MPTCP socket");
        return -1;
    }
    
    // Enable SO_REUSEADDR
    int enable = 1;
    if (setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(int)) < 0) {
        perror("setsockopt SO_REUSEADDR failed");
    }
    
    return sock;
}

int create_tcp_socket(int family) {
    int sock = socket(family, SOCK_STREAM, 0);

    if (sock < 0) {
        perror("Failed to create TCP socket");
        return -1;
    }
    
    int enable = 1;
    if (setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(int)) < 0) {
        perror("setsockopt SO_REUSEADDR failed");
    }
    
    return sock;
}

void relay_data(int client_fd, int remote_fd) {
    fd_set read_fds;
    char buffer[BUFFER_SIZE];
    int max_fd = (client_fd > remote_fd) ? client_fd : remote_fd;
    
    while (running) {
        FD_ZERO(&read_fds);
        FD_SET(client_fd, &read_fds);
        FD_SET(remote_fd, &read_fds);
        
        struct timeval timeout;
        timeout.tv_sec = 1;
        timeout.tv_usec = 0;
        
        int activity = select(max_fd + 1, &read_fds, NULL, NULL, &timeout);
        
        if (activity < 0) {
            if (errno == EINTR) continue;
            perror("select error");
            break;
        }
        
        if (activity == 0) continue; // timeout
        
        // Check client socket
        if (FD_ISSET(client_fd, &read_fds)) {
            ssize_t n = recv(client_fd, buffer, BUFFER_SIZE, 0);
            if (n <= 0) {
                if (n < 0) {
                    std::cerr << "Error receiving from client: " << strerror(errno) << std::endl;
                }
                // Connection closed (n == 0) is normal, no error message needed
                break;
            }
            
            ssize_t sent = 0;
            while (sent < n) {
                ssize_t s = send(remote_fd, buffer + sent, n - sent, 0);
                if (s <= 0) {
                    if (s < 0) {
                        std::cerr << "Error sending to remote: " << strerror(errno) << std::endl;
                    }
                    return;
                }
                sent += s;
            }
        }

        if (FD_ISSET(remote_fd, &read_fds)) {
            ssize_t n = recv(remote_fd, buffer, BUFFER_SIZE, 0);
            if (n <= 0) {
                if (n < 0) {
                    std::cerr << "Error receiving from remote: " << strerror(errno) << std::endl;
                }
                // Connection closed (n == 0) is normal, no error message needed
                break;
            }
            
            ssize_t sent = 0;
            while (sent < n) {
                ssize_t s = send(client_fd, buffer + sent, n - sent, 0);
                if (s <= 0) {
                    if (s < 0) {
                        std::cerr << "Error sending to client: " << strerror(errno) << std::endl;
                    }
                    return;
                }
                sent += s;
            }
        }
    }
}
