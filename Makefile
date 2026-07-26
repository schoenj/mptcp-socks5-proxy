# Convenience wrapper around CMake.

BUILD_DIR ?= build/release
LLVM_VERSION := $(strip $(shell cat .llvm-version))
CLANGXX := clang++-$(LLVM_VERSION)
CLANG_FORMAT := clang-format-$(LLVM_VERSION)
FORMAT_SOURCES := $(wildcard src/*.cpp src/*.h tests/*.cpp tests/*.h tests/support/*.h)
SHELL_SOURCES := packaging/build-deb.sh \
	packaging/mptcp-socks5-relay-start \
	packaging/debian/postinst \
	packaging/debian/postrm \
	packaging/debian/prerm \
	tools/format.sh

.PHONY: all clean test test-sanitized format format-check lint install deb help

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

format:
	CLANG_FORMAT=$(CLANG_FORMAT) sh tools/format.sh $(FORMAT_SOURCES)

format-check:
	$(CLANG_FORMAT) --dry-run --Werror $(FORMAT_SOURCES)

lint:
	cmake -S . -B build/lint -DCMAKE_CXX_COMPILER=$(CLANGXX) -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DENABLE_CLANG_TIDY=ON -DENABLE_WARNINGS_AS_ERRORS=ON
	cmake --build build/lint --parallel
	shellcheck $(SHELL_SOURCES)

install: all
	install -m 755 $(BUILD_DIR)/mptcp_proxy /usr/local/bin/

deb:
	sh ./packaging/build-deb.sh

help:
	@echo "MPTCP SOCKS5 Relay Build System"
	@echo "LLVM toolchain: $(LLVM_VERSION)"
	@echo ""
	@echo "Targets:"
	@echo "  all      - Build the release binary (default)"
	@echo "  clean    - Remove the build directory"
	@echo "  test     - Build and run all tests"
	@echo "  test-sanitized - Run tests with address/undefined sanitizers"
	@echo "  format   - Format C++ sources with clang-format"
	@echo "  format-check - Verify formatting without changing files"
	@echo "  lint     - Run clang-tidy, strict compiler warnings, and ShellCheck"
	@echo "  install  - Install to /usr/local/bin (requires sudo)"
	@echo "  deb      - Build an amd64 Debian package in dist/"
	@echo "  help     - Show this help message"
	@echo "Usage:"
	@echo "  Entry mode: ./$(BUILD_DIR)/mptcp_proxy entry <localport> <remote-ip> <remote-port>"
	@echo "  Exit mode:  ./$(BUILD_DIR)/mptcp_proxy exit <localport>"
