#ifndef ENTRY_MODE_H
#define ENTRY_MODE_H

#include <string>

void handle_entry_client(int client_fd, const std::string& remote_host, int remote_port);

#endif
