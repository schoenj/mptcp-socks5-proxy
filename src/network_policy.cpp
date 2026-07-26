#include "network_policy.h"

#include <algorithm>
#include <arpa/inet.h>
#include <fstream>
#include <utility>

namespace {

std::string trim(const std::string& value)
{
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

bool parse_prefix(const std::string& text, unsigned int maximum, unsigned int& prefix)
{
    if (text.empty()) {
        prefix = maximum;
        return true;
    }

    unsigned long parsed = 0;
    try {
        std::size_t consumed = 0;
        parsed = std::stoul(text, &consumed);
        if (consumed != text.size() || parsed > maximum) {
            return false;
        }
    } catch (...) {
        return false;
    }

    prefix = static_cast<unsigned int>(parsed);
    return true;
}

bool bytes_match(const std::uint8_t* network, const std::uint8_t* candidate,
                 unsigned int prefix) noexcept
{
    const unsigned int completeBytes = prefix / 8;
    const unsigned int remainingBits = prefix % 8;
    for (unsigned int index = 0; index < completeBytes; ++index) {
        if (network[index] != candidate[index]) {
            return false;
        }
    }

    if (remainingBits == 0) {
        return true;
    }

    const auto mask = static_cast<std::uint8_t>(0xffU << (8U - remainingBits));
    return (network[completeBytes] & mask) == (candidate[completeBytes] & mask);
}

const std::uint8_t* address_bytes(const sockaddr* address, int family) noexcept
{
    if (address == nullptr) {
        return nullptr;
    }
    if (family == AF_INET && address->sa_family == AF_INET) {
        const auto* ipv4 = reinterpret_cast<const sockaddr_in*>(address);
        return reinterpret_cast<const std::uint8_t*>(&ipv4->sin_addr);
    }
    if (family == AF_INET6 && address->sa_family == AF_INET6) {
        const auto* ipv6 = reinterpret_cast<const sockaddr_in6*>(address);
        return reinterpret_cast<const std::uint8_t*>(&ipv6->sin6_addr);
    }
    return nullptr;
}

std::optional<sockaddr_storage> parse_literal(const std::string& text)
{
    sockaddr_storage storage{};
    auto* ipv4 = reinterpret_cast<sockaddr_in*>(&storage);
    if (inet_pton(AF_INET, text.c_str(), &ipv4->sin_addr) == 1) {
        ipv4->sin_family = AF_INET;
        return storage;
    }

    auto* ipv6 = reinterpret_cast<sockaddr_in6*>(&storage);
    if (inet_pton(AF_INET6, text.c_str(), &ipv6->sin6_addr) == 1) {
        ipv6->sin6_family = AF_INET6;
        return storage;
    }
    return std::nullopt;
}

std::optional<sockaddr_in> mapped_ipv4(const sockaddr* address) noexcept
{
    if (address == nullptr || address->sa_family != AF_INET6) {
        return std::nullopt;
    }
    const auto* ipv6 = reinterpret_cast<const sockaddr_in6*>(address);
    if (!IN6_IS_ADDR_V4MAPPED(&ipv6->sin6_addr)) {
        return std::nullopt;
    }

    sockaddr_in result{};
    result.sin_family = AF_INET;
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(&ipv6->sin6_addr);
    std::copy(bytes + 12, bytes + 16, reinterpret_cast<std::uint8_t*>(&result.sin_addr));
    return result;
}

} // namespace

bool IpNetwork::contains(const sockaddr* candidate) const noexcept
{
    if (const auto mapped = mapped_ipv4(candidate); mapped.has_value()) {
        return family == AF_INET &&
               bytes_match(address.data(), reinterpret_cast<const std::uint8_t*>(&mapped->sin_addr),
                           prefixLength);
    }

    const std::uint8_t* candidateBytes = address_bytes(candidate, family);
    return candidateBytes != nullptr && bytes_match(address.data(), candidateBytes, prefixLength);
}

std::optional<NetworkList> NetworkList::load(const std::string& path, std::string& error)
{
    std::ifstream input(path);
    if (!input) {
        error = "cannot open network list: " + path;
        return std::nullopt;
    }

    NetworkList list;
    std::string line;
    unsigned int lineNumber = 0;
    while (std::getline(input, line)) {
        ++lineNumber;
        const auto comment = line.find('#');
        if (comment != std::string::npos) {
            line.erase(comment);
        }
        line = trim(line);
        if (line.empty()) {
            continue;
        }

        const auto network = parse(line);
        if (!network.has_value()) {
            error = path + ":" + std::to_string(lineNumber) + ": invalid IP address or network";
            return std::nullopt;
        }
        list.networks_.push_back(*network);
    }
    return list;
}

std::optional<IpNetwork> NetworkList::parse(const std::string& value)
{
    const auto separator = value.find('/');
    if (separator != std::string::npos && value.find('/', separator + 1) != std::string::npos) {
        return std::nullopt;
    }

    const std::string host = value.substr(0, separator);
    const std::string prefixText =
        separator == std::string::npos ? std::string{} : value.substr(separator + 1);

    IpNetwork network;
    in_addr ipv4{};
    if (inet_pton(AF_INET, host.c_str(), &ipv4) == 1) {
        network.family = AF_INET;
        if (!parse_prefix(prefixText, 32, network.prefixLength)) {
            return std::nullopt;
        }
        std::copy_n(reinterpret_cast<const std::uint8_t*>(&ipv4), 4, network.address.begin());
        return network;
    }

    in6_addr ipv6{};
    if (inet_pton(AF_INET6, host.c_str(), &ipv6) == 1) {
        network.family = AF_INET6;
        if (!parse_prefix(prefixText, 128, network.prefixLength)) {
            return std::nullopt;
        }
        std::copy_n(reinterpret_cast<const std::uint8_t*>(&ipv6), 16, network.address.begin());
        return network;
    }
    return std::nullopt;
}

bool NetworkList::contains(const sockaddr* address) const noexcept
{
    for (const IpNetwork& network : networks_) {
        if (network.contains(address)) {
            return true;
        }
    }
    return false;
}

bool NetworkList::containsLiteral(const std::string& address) const noexcept
{
    const auto parsed = parse_literal(address);
    return parsed.has_value() && contains(reinterpret_cast<const sockaddr*>(&*parsed));
}

bool NetworkList::empty() const noexcept
{
    return networks_.empty();
}

TargetSelection::operator bool() const noexcept
{
    return error == ConnectionError::none && !endpoints.empty();
}

TargetPolicy::TargetPolicy(NetworkList blocklist, bool resolveDomains)
    : blocklist_(std::move(blocklist)), resolveDomains_(resolveDomains)
{}

bool TargetPolicy::enabled() const noexcept
{
    return blocklist_.has_value();
}

bool TargetPolicy::resolvesDomains() const noexcept
{
    return enabled() && resolveDomains_;
}

TargetSelection TargetPolicy::select(const Endpoint& target, const AddressResolver& resolver) const
{
    if (!blocklist_.has_value()) {
        return {{target}, ConnectionError::none};
    }
    const NetworkList& blocklist = blocklist_.value();

    const auto literal = parse_literal(target.host);
    if (literal.has_value()) {
        if (blocklist.contains(reinterpret_cast<const sockaddr*>(&*literal))) {
            return {{}, ConnectionError::notAllowed};
        }
        return {{target}, ConnectionError::none};
    }

    if (!resolveDomains_) {
        return {{target}, ConnectionError::none};
    }

    const ResolveResult resolved = resolver.resolve(target);
    if (!resolved) {
        return {{}, resolved.error};
    }

    std::vector<Endpoint> endpoints;
    for (const ResolvedAddress& address : resolved.addresses) {
        if (blocklist.contains(address.address())) {
            continue;
        }
        const auto host = numeric_host(address.address());
        if (host.has_value()) {
            const Endpoint candidate{*host, target.port};
            bool duplicate = false;
            for (const Endpoint& existing : endpoints) {
                if (existing.host == candidate.host) {
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate) {
                endpoints.push_back(candidate);
            }
        }
    }

    if (endpoints.empty()) {
        return {{}, ConnectionError::notAllowed};
    }
    return {std::move(endpoints), ConnectionError::none};
}

std::optional<std::string> numeric_host(const sockaddr* address) noexcept
{
    if (const auto mapped = mapped_ipv4(address); mapped.has_value()) {
        std::array<char, INET_ADDRSTRLEN> text{};
        if (inet_ntop(AF_INET, &mapped->sin_addr, text.data(), text.size()) != nullptr) {
            return text.data();
        }
        return std::nullopt;
    }

    std::array<char, INET6_ADDRSTRLEN> text{};
    const void* source = nullptr;
    if (address != nullptr && address->sa_family == AF_INET) {
        source = &reinterpret_cast<const sockaddr_in*>(address)->sin_addr;
    } else if (address != nullptr && address->sa_family == AF_INET6) {
        source = &reinterpret_cast<const sockaddr_in6*>(address)->sin6_addr;
    }

    if (source == nullptr ||
        inet_ntop(address->sa_family, source, text.data(), text.size()) == nullptr) {
        return std::nullopt;
    }
    return text.data();
}
