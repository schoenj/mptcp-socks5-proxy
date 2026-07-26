#ifndef SOCKET_IO_H
#define SOCKET_IO_H

#include <cstddef>

bool receive_exact(int socket, void* buffer, std::size_t size);
bool send_all(int socket, const void* buffer, std::size_t size);

#endif
