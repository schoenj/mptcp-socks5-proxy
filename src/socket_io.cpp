#include "socket_io.h"

#include <cerrno>
#include <cstdint>

#include <sys/socket.h>

bool receive_exact(int socket, void* buffer, std::size_t size)
{
    auto* bytes = static_cast<std::uint8_t*>(buffer);
    std::size_t received = 0;

    while (received < size) {
        const auto result =
            recv(socket, bytes + received, size - received, 0);

        if (result == 0) {
            return false;
        }
        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }

        received += static_cast<std::size_t>(result);
    }

    return true;
}

bool send_all(int socket, const void* buffer, std::size_t size)
{
    const auto* bytes = static_cast<const std::uint8_t*>(buffer);
    std::size_t sent = 0;

#ifdef MSG_NOSIGNAL
    constexpr int send_flags = MSG_NOSIGNAL;
#else
    constexpr int send_flags = 0;
#endif

    while (sent < size) {
        const auto result =
            send(socket, bytes + sent, size - sent, send_flags);

        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (result == 0) {
            return false;
        }

        sent += static_cast<std::size_t>(result);
    }

    return true;
}
