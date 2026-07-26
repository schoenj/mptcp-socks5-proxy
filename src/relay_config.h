#ifndef RELAY_CONFIG_H
#define RELAY_CONFIG_H

#include "network_policy.h"
#include "upstream.h"

#include <optional>
#include <string>

struct RelayConfig
{
    TargetPolicy targetPolicy;
    std::optional<NetworkList> clientAllowlist;
    UpstreamConfig upstream;
};

struct RelayConfigResult
{
    RelayConfig config;
    std::string error;

    explicit operator bool() const noexcept;
};

RelayConfigResult load_relay_config(const std::string& mode);

#endif
