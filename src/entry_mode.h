#ifndef ENTRY_MODE_H
#define ENTRY_MODE_H

#include "network_policy.h"

#include <string>

void handle_entry_client(int client_fd, const std::string& remote_host, int remote_port,
                         const TargetPolicy& targetPolicy);

#endif
