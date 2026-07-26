# Convenience wrapper around CMake.

BUILD_DIR ?= build/release

.PHONY: all clean test test-sanitized install deb help

all:
	cmake -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
	cmake --build $(BUILD_DIR) --parallel

clean:
	cmake -E remove_directory build

test:
	cmake -S . -B build/test -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
	cmake --build build/test --parallel
	ctest --test-dir build/test --output-on-failure

test-sanitized:
	cmake -S . -B build/sanitized -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DENABLE_SANITIZERS=ON
	cmake --build build/sanitized --parallel
	ctest --test-dir build/sanitized --output-on-failure

install: all
	install -m 755 $(BUILD_DIR)/mptcp_proxy /usr/local/bin/

deb:
	sh ./packaging/build-deb.sh

help:
	@echo "MPTCP SOCKS5 Relay Build System"
	@echo ""
	@echo "Targets:"
	@echo "  all      - Build the release binary (default)"
	@echo "  clean    - Remove the build directory"
	@echo "  test     - Build and run all tests"
	@echo "  test-sanitized - Run tests with address/undefined sanitizers"
	@echo "  install  - Install to /usr/local/bin (requires sudo)"
	@echo "  deb      - Build an amd64 Debian package in dist/"
	@echo "  help     - Show this help message"
	@echo "Usage:"
	@echo "  Entry mode: ./$(BUILD_DIR)/mptcp_proxy entry <localport> <remote-ip> <remote-port>"
	@echo "  Exit mode:  ./$(BUILD_DIR)/mptcp_proxy exit <localport>"
