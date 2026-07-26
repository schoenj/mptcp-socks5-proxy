#ifndef SOCKET_H
#define SOCKET_H

class Socket
{
  public:
    explicit Socket(int descriptor = -1) noexcept;
    ~Socket();

    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;

    int get() const noexcept;
    explicit operator bool() const noexcept;

    int release() noexcept;
    void reset(int descriptor = -1) noexcept;

  private:
    int descriptor_;
};

#endif
