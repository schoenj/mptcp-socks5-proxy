#ifndef EXIT_MODE_H
#define EXIT_MODE_H

#include "network_policy.h"
#include "upstream.h"

void handle_exit_client(int client_fd, const TargetPolicy& targetPolicy,
                        const UpstreamConfig& upstream);

#endif
