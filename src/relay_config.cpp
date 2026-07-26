#include "relay_config.h"

#include <charconv>
#include <cstdlib>
#include <system_error>
#include <utility>

namespace {

std::string environment(const char* name)
{
    const char* value = std::getenv(name);
    return value == nullptr ? std::string{} : value;
}

std::optional<bool> parse_boolean(const std::string& value)
{
    if (value.empty() || value == "true" || value == "yes" || value == "1") {
        return true;
    }
    if (value == "false" || value == "no" || value == "0") {
        return false;
    }
    return std::nullopt;
}

std::optional<int> parse_port(const std::string& value)
{
    int port = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), port);
    if (error == std::errc{} && end == value.data() + value.size() && port >= 1 && port <= 65535) {
        return port;
    }
    return std::nullopt;
}

} // namespace

RelayConfigResult::operator bool() const noexcept
{
    return error.empty();
}

RelayConfigResult load_relay_config(const std::string& mode)
{
    RelayConfig config;
    std::string error;

    const std::string blocklistPath = environment("TARGET_BLOCKLIST");
    if (!blocklistPath.empty()) {
        auto blocklist = NetworkList::load(blocklistPath, error);
        if (!blocklist.has_value()) {
            return {{}, error};
        }

        const std::string resolveValue = environment("TARGET_BLOCKLIST_RESOLVE_DOMAINS");
        const auto resolveDomains = parse_boolean(resolveValue);
        if (!resolveDomains.has_value()) {
            return {{}, "TARGET_BLOCKLIST_RESOLVE_DOMAINS must be true or false"};
        }
        config.targetPolicy = TargetPolicy(std::move(*blocklist), *resolveDomains);
    }

    const std::string allowlistPath = environment("CLIENT_ALLOWLIST");
    if (!allowlistPath.empty()) {
        if (mode != "exit") {
            return {{}, "CLIENT_ALLOWLIST is only valid in exit mode"};
        }
        auto allowlist = NetworkList::load(allowlistPath, error);
        if (!allowlist.has_value()) {
            return {{}, error};
        }
        config.clientAllowlist = std::move(*allowlist);
    }

    const std::string upstreamType = environment("UPSTREAM_TYPE");
    if (upstreamType.empty() || upstreamType == "direct") {
        config.upstream.type = UpstreamType::direct;
    } else if (upstreamType == "http") {
        config.upstream.type = UpstreamType::http;
    } else if (upstreamType == "socks5") {
        config.upstream.type = UpstreamType::socks5;
    } else {
        return {{}, "UPSTREAM_TYPE must be direct, http, or socks5"};
    }

    if (config.upstream.type != UpstreamType::direct) {
        if (mode != "exit") {
            return {{}, "UPSTREAM_TYPE is only valid in exit mode"};
        }
        config.upstream.endpoint.host = environment("UPSTREAM_HOST");
        const auto port = parse_port(environment("UPSTREAM_PORT"));
        if (config.upstream.endpoint.host.empty() || !port.has_value()) {
            return {{}, "UPSTREAM_HOST and a valid UPSTREAM_PORT are required"};
        }
        config.upstream.endpoint.port = *port;
        config.upstream.credentials.username = environment("UPSTREAM_USERNAME");
        config.upstream.credentials.password = environment("UPSTREAM_PASSWORD");
        if (config.upstream.credentials.username.empty() !=
            config.upstream.credentials.password.empty()) {
            return {{}, "UPSTREAM_USERNAME and UPSTREAM_PASSWORD must be set together"};
        }
        if (config.upstream.credentials.username.size() > 255 ||
            config.upstream.credentials.password.size() > 255) {
            return {{}, "upstream credentials must not exceed 255 bytes"};
        }
    }

    return {std::move(config), {}};
}
