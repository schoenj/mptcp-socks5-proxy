# Makefile for MPTCP SOCKS5 Proxy

CXX = g++
CXXFLAGS = -std=c++11 -Wall -O2 -pthread
TARGET = mptcp_proxy

# Source files
SOURCES = main.cpp common.cpp socks5.cpp entry_mode.cpp exit_mode.cpp
HEADERS = common.h socks5.h entry_mode.h exit_mode.h

# Object files
OBJECTS = $(SOURCES:.cpp=.o)

.PHONY: all clean install deb help

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(OBJECTS)

# Compile each .cpp file to a .o file
%.o: %.cpp $(HEADERS)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(TARGET) $(OBJECTS)

install: $(TARGET)
	install -m 755 $(TARGET) /usr/local/bin/

deb:
	sh ./packaging/build-deb.sh

help:
	@echo "MPTCP SOCKS5 Proxy Build System"
	@echo ""
	@echo "Targets:"
	@echo "  all      - Build the proxy (default)"
	@echo "  clean    - Remove built files"
	@echo "  install  - Install to /usr/local/bin (requires sudo)"
	@echo "  deb      - Build an amd64 Debian package in dist/"
	@echo "  help     - Show this help message"
	@echo ""
	@echo "Files:"
	@echo "  Sources: $(SOURCES)"
	@echo "  Headers: $(HEADERS)"
	@echo ""
	@echo "Usage:"
	@echo "  Entry mode: ./$(TARGET) entry <localport> <remote-ip> <remote-port>"
	@echo "  Exit mode:  ./$(TARGET) exit <localport>"
