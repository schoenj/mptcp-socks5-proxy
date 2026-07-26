#include "socket.h"

#include <utility>

#include <unistd.h>

Socket::Socket(int descriptor) noexcept
    : descriptor_(descriptor)
{
}

Socket::~Socket()
{
    reset();
}

Socket::Socket(Socket&& other) noexcept
    : descriptor_(other.release())
{
}

Socket& Socket::operator=(Socket&& other) noexcept
{
    if (this != &other) {
        reset(other.release());
    }
    return *this;
}

int Socket::get() const noexcept
{
    return descriptor_;
}

Socket::operator bool() const noexcept
{
    return descriptor_ >= 0;
}

int Socket::release() noexcept
{
    return std::exchange(descriptor_, -1);
}

void Socket::reset(int descriptor) noexcept
{
    if (descriptor_ >= 0) {
        close(descriptor_);
    }
    descriptor_ = descriptor;
}
