# mptcp-socks5-proxy

This repository implements a SOCKS5 relay, that i use to "bond" my two internet connections (VDSL and 5G) together.
My hole setup took me like two weeks to get everything properly setup. My findings about MPTCP were old (old kernel before it was merged into the mainline).
It was really frustrating (i had other issues as well, like having the lan cable for my PPPoE adapter to near to the power cable *facepalm*, which resulted in many broken packages), but finally i got it working.
My second biggest issue was, that i could not get squid properly to work with MPTCP (neither `mptcpize run` nor `LD_PRELOAD` worked).
So, i wrote my own simple socks5 relay first in C#, which had other issues. 

Now i let copilot do the work and let him wrote a c++ implementation, which works really nicely (i can read c++ code, but writing is still hard and doing it properly therefore too much effort for me).

## Setup

Debian 13 (6.12.63 kernel) has MPTCP support out of the box.
Both tunnel go to the same server, but with different destination ports.
I use OPNsense to explicitly route tunnel 1 over my VDSL connection and tunnel 2 over my 5G connection.
Using the fwmark option in the wireguard config and create a local policy for that should work as well.

```
  +----------------------+                       +----------------------+
  | Debian 13 (Host A)   |                       | Debian 13 (Host B)   |
  +----------------------+                       +----------------------+
         |                                               |
         |   WireGuard Tunnel 1                          |
         |   Network: 100.127.240.0/30                   |
         |-----------------------------------------------|
         |                                               |
         |   WireGuard Tunnel 2                          |
         |   Network: 100.127.241.0/30                   |
         |-----------------------------------------------|
```

I also set both tunnel addresses through `ip mptcp endpoint add` to make sure MPTCP uses both paths and updated the limits.
The installation of the `mptcpd` package (the demon is called `mptcp` without the d) seems to be required.
Increasing the tcp buffers seems to be neccessary as well.

```
# Not persistent!!!
ip mptcp endpoint add 100.127.240.x/30 dev wg0 subflow signal 
ip mptcp endpoint add 100.127.241.x/30 dev wg1 subflow signal
ip mptcp limits set add_addr_accepted 2 subflows 2
sysctl -w net.core.rmem_max=67108864
sysctl -w net.core.wmem_max=67108864
sysctl -w net.ipv4.tcp_rmem="4096 87380 67108864"
sysctl -w net.ipv4.tcp_wmem="4096 65536 67108864"
```

```
[Debian 13 - at home]
         |
         v
[mptcp socks5 proxy (entry proxy)]
         |
         v
MPTCP session (subflows over two WireGuard tunnels)
         |                     | 
         |-- WireGuard Tunnel 1 (100.127.240.0/30) --|
         |                                           
         |-- WireGuard Tunnel 2 (100.127.241.0/30) --|
         v
[Debian 13 - at the data center]
         |
         v
[mptcp socks5 proxy (exit proxy)]
         |
         v
Internet (via TCP)
```

Since i not only want to use mptcp for outgoing connections, but also for incoming connections,
my plan is to try to setup two nginx servers (dockerized) in combination with redsocks.

## Debian package and systemd services

The GitHub Actions workflow builds an amd64 `.deb`. On a Debian/Ubuntu build
host it can also be created locally:

```sh
make deb
sudo apt install ./dist/mptcp-socks5-relay_*.deb
```

The package version is generated automatically. `versions.txt` contains the
version prefix (for example `1.0.`), and the number of commits since its most
recent change is appended. Changing and committing the prefix produces
`1.0.0`; subsequent commits produce `1.0.1`, `1.0.2`, and so on.

The package uses a systemd template service, so any number of independent relay
processes can run on one host. Installation enables
`mptcp-socks5-relay@default.service`. Its first start intentionally fails until
`/etc/mptcp-socks5-relay/default.conf` is configured.

For a bidirectional setup, create one configuration per direction:

```sh
sudo systemctl disable --now mptcp-socks5-relay@default.service

sudo cp /usr/share/doc/mptcp-socks5-relay/examples/entry.conf \
  /etc/mptcp-socks5-relay/home-to-dc.conf
sudo cp /usr/share/doc/mptcp-socks5-relay/examples/exit.conf \
  /etc/mptcp-socks5-relay/dc-to-home.conf

sudo systemctl enable --now mptcp-socks5-relay@home-to-dc.service
sudo systemctl enable --now mptcp-socks5-relay@dc-to-home.service
```

Each instance name maps directly to its configuration file:
`mptcp-socks5-relay@NAME.service` loads
`/etc/mptcp-socks5-relay/NAME.conf`. Each local listener must use a different
port.

After changing a configuration:

```sh
sudo systemctl restart mptcp-socks5-relay@home-to-dc
sudo systemctl status mptcp-socks5-relay@home-to-dc
journalctl -u mptcp-socks5-relay@home-to-dc
```

### Network policies

Entry and exit instances can optionally reject target IP addresses and CIDR
networks:

```ini
TARGET_BLOCKLIST=/etc/mptcp-socks5-relay/targets.blocklist
TARGET_BLOCKLIST_RESOLVE_DOMAINS=true
```

The list accepts IPv4 and IPv6 hosts or networks, one per line. Empty lines and
text following `#` are ignored:

```text
127.0.0.0/8
10.0.0.0/8
192.168.0.10
::1
fc00::/7
```

When `TARGET_BLOCKLIST_RESOLVE_DOMAINS=true`, domain targets are resolved
locally and only allowed numeric results are used for the connection. When it
is `false`, literal IP targets are still checked, but domain names are passed
through unchanged and cannot be checked against IP networks. If no blocklist
is configured, this option has no effect and no policy-related DNS lookup is
performed.

An exit instance can additionally restrict the clients allowed to connect:

```ini
CLIENT_ALLOWLIST=/etc/mptcp-socks5-relay/exit-clients.allowlist
```

An explicitly configured empty allowlist denies every client. IPv4-mapped IPv6
client addresses are normalized before matching.

### Exit upstream proxy

Exit instances use direct TCP connections by default. They can instead route
every target connection through an HTTP CONNECT or SOCKS5 proxy:

```ini
UPSTREAM_TYPE=http
UPSTREAM_HOST=127.0.0.1
UPSTREAM_PORT=3128
# Optional HTTP Basic or SOCKS5 username/password authentication:
UPSTREAM_USERNAME=relay
UPSTREAM_PASSWORD=change-me
```

Valid values are `direct`, `http`, and `socks5`. An upstream connection or
handshake failure is returned to the SOCKS5 client; there is deliberately no
fallback to a direct Internet connection.

## Development and tests

The project uses CMake, CTest, and GoogleTest with C++17. Production sources
and their internal headers live in `src/`; tests live in `tests/`.

The C++ language standard and the LLVM toolchain version are independent:
the project uses C++17 and pins clang, clang-format, and clang-tidy to the
major version stored in `.llvm-version`. Install that version once inside the
Linux or WSL build environment:

```sh
LLVM_VERSION="$(cat .llvm-version)"
wget -O /tmp/llvm.sh https://apt.llvm.org/llvm.sh
chmod +x /tmp/llvm.sh
sudo /tmp/llvm.sh "$LLVM_VERSION"
sudo apt-get install "clang-format-$LLVM_VERSION" "clang-tidy-$LLVM_VERSION"
```

The Make targets use the versioned executable names and fail instead of
silently selecting a different locally installed LLVM release. CI uses the
same `.llvm-version` value on a pinned Ubuntu 24.04 runner.

```text
.
|-- src/
|   |-- main.cpp
|   `-- ...
|-- tests/
|   |-- CMakeLists.txt
|   |-- socks5_auth_test.cpp
|   |-- socks5_connect_test.cpp
|   `-- support/
|-- CMakeLists.txt
`-- Makefile
```

Build the application or run the complete test suite:

```sh
make
make test
make test-sanitized
make format
make format-check
make lint
```

The first test configuration downloads the pinned GoogleTest dependency.
The sanitized test target additionally checks for memory errors and undefined
behavior with GCC or Clang.

`clang-format` provides deterministic C++ formatting. `clang-tidy`, strict
compiler warnings, and ShellCheck provide static analysis through `make lint`.
CI verifies both formatting and lint results for pushes and pull requests.
