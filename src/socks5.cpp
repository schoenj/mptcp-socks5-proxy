#include "socks5.h"
#include "common.h"
#include <iostream>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>

bool handle_socks5_auth(int client_fd) {
    unsigned char buffer[257];

    ssize_t n = recv(client_fd, buffer, 2, 0);
    if (n <= 0) {
        if (n < 0) {
            std::cerr << "Failed to read SOCKS5 greeting: " << strerror(errno) << std::endl;
        } else {
            std::cerr << "Client closed connection during SOCKS5 greeting" << std::endl;
        }
        return false;
    }

    if (n != 2) {
        std::cerr << "Incomplete SOCKS5 greeting (got " << n << " bytes, expected 2)" << std::endl;
        return false;
    }
    
    if (buffer[0] != SOCKS5_VERSION) {
        std::cerr << "Invalid SOCKS5 version: " << (int)buffer[0] << std::endl;
        return false;
    }
    
    int nmethods = buffer[1];
    if (nmethods < 1) {
        std::cerr << "No authentication methods provided" << std::endl;
        return false;
    }

    n = recv(client_fd, buffer, nmethods, 0);
    if (n <= 0) {
        if (n < 0) {
            std::cerr << "Failed to read authentication methods: " << strerror(errno) << std::endl;
        } else {
            std::cerr << "Client closed connection while reading authentication methods" << std::endl;
        }
        return false;
    }

    if (n != nmethods) {
        std::cerr << "Incomplete authentication methods (got " << n << " bytes, expected " << nmethods << ")" << std::endl;
        return false;
    }
    

    unsigned char response[2] = {SOCKS5_VERSION, SOCKS5_AUTH_NONE};
    if (send(client_fd, response, 2, 0) != 2) {
        std::cerr << "Failed to send authentication response" << std::endl;
        return false;
    }
    
    return true;
}

bool handle_socks5_connect(int client_fd, std::string& target_host, int& target_port) {
    unsigned char buffer[512];

    ssize_t n = recv(client_fd, buffer, 4, 0);
    if (n <= 0) {
        if (n < 0) {
            std::cerr << "Failed to read SOCKS5 request header: " << strerror(errno) << std::endl;
        } else {
            std::cerr << "Client closed connection during SOCKS5 request" << std::endl;
        }
        return false;
    }

    if (n != 4) {
        std::cerr << "Incomplete SOCKS5 request header (got " << n << " bytes, expected 4)" << std::endl;
        return false;
    }
    
    if (buffer[0] != SOCKS5_VERSION) {
        std::cerr << "Invalid SOCKS5 version in request" << std::endl;
        return false;
    }
    
    if (buffer[1] != SOCKS5_CMD_CONNECT) {
        std::cerr << "Unsupported SOCKS5 command: " << (int)buffer[1] << std::endl;
        unsigned char response[10] = {SOCKS5_VERSION, SOCKS5_REP_COMMAND_NOT_SUPPORTED, 0x00, 0x01, 0, 0, 0, 0, 0, 0};
        send(client_fd, response, 10, 0);
        return false;
    }
    
    int atyp = buffer[3];
    

    if (atyp == SOCKS5_ATYP_IPV4) {
        n = recv(client_fd, buffer, 6, 0); // 4 bytes IP + 2 bytes port
        if (n <= 0) {
            if (n < 0) {
                std::cerr << "Failed to read IPv4 address: " << strerror(errno) << std::endl;
            } else {
                std::cerr << "Client closed connection while reading IPv4 address" << std::endl;
            }
            return false;
        }

        if (n != 6) {
            std::cerr << "Incomplete IPv4 address (got " << n << " bytes, expected 6)" << std::endl;
            return false;
        }
        
        char ip_str[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, buffer, ip_str, INET_ADDRSTRLEN);
        target_host = ip_str;
        target_port = (buffer[4] << 8) | buffer[5];
    } else if (atyp == SOCKS5_ATYP_DOMAIN) {
        unsigned char len;
        n = recv(client_fd, &len, 1, 0);

        if (n <= 0) {
            if (n < 0) {
                std::cerr << "Failed to read domain length: " << strerror(errno) << std::endl;
            } else {
                std::cerr << "Client closed connection while reading domain length" << std::endl;
            }
            return false;
        }
        
        n = recv(client_fd, buffer, len + 2, 0); // domain + 2 bytes port
        if (n <= 0) {
            if (n < 0) {
                std::cerr << "Failed to read domain name: " << strerror(errno) << std::endl;
            } else {
                std::cerr << "Client closed connection while reading domain name" << std::endl;
            }
            return false;
        }

        if (n != len + 2) {
            std::cerr << "Incomplete domain name (got " << n << " bytes, expected " << (len + 2) << ")" << std::endl;
            return false;
        }
        
        target_host = std::string((char*)buffer, len);
        target_port = (buffer[len] << 8) | buffer[len + 1];
        
    } else if (atyp == SOCKS5_ATYP_IPV6) {
        n = recv(client_fd, buffer, 18, 0); // 16 bytes IP + 2 bytes port

        if (n <= 0) {
            if (n < 0) {
                std::cerr << "Failed to read IPv6 address: " << strerror(errno) << std::endl;
            } else {
                std::cerr << "Client closed connection while reading IPv6 address" << std::endl;
            }
            return false;
        }

        if (n != 18) {
            std::cerr << "Incomplete IPv6 address (got " << n << " bytes, expected 18)" << std::endl;
            return false;
        }
        
        char ip_str[INET6_ADDRSTRLEN];
        inet_ntop(AF_INET6, buffer, ip_str, INET6_ADDRSTRLEN);
        target_host = ip_str;
        target_port = (buffer[16] << 8) | buffer[17];
        
    } else {
        std::cerr << "Unsupported address type: " << atyp << std::endl;
        unsigned char response[10] = {SOCKS5_VERSION, SOCKS5_REP_ADDRESS_TYPE_NOT_SUPPORTED, 0x00, 0x01, 0, 0, 0, 0, 0, 0};
        send(client_fd, response, 10, 0);
        return false;
    }
    
    return true;
}

void send_socks5_success(int client_fd) {
    unsigned char response[10] = {
        SOCKS5_VERSION, SOCKS5_REP_SUCCESS, 0x00, SOCKS5_ATYP_IPV4,
        0, 0, 0, 0, // Bound address (0.0.0.0)
        0, 0        // Bound port (0)
    };
    send(client_fd, response, 10, 0);
}

void send_socks5_failure(int client_fd, unsigned char rep) {
    unsigned char response[10] = {
        SOCKS5_VERSION, rep, 0x00, SOCKS5_ATYP_IPV4,
        0, 0, 0, 0,
        0, 0
    };
    send(client_fd, response, 10, 0);
}
