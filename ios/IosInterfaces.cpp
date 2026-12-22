#include "spire/net/Transport.hpp"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <string_view>
#include <utility>

namespace spire::net {
std::vector<LocalNetworkInterface> detectLocalNetworkInterfaces() {
    ifaddrs* interfaces = nullptr;
    if (getifaddrs(&interfaces) != 0) return {};

    std::vector<LocalNetworkInterface> raw;
    for (auto* iface = interfaces; iface; iface = iface->ifa_next) {
        if (!iface->ifa_addr || iface->ifa_addr->sa_family != AF_INET) continue;
        if ((iface->ifa_flags & IFF_UP) == 0) continue;
        if ((iface->ifa_flags & IFF_LOOPBACK) != 0) continue;

        const std::string_view name = iface->ifa_name ? iface->ifa_name : "";
        if (name.empty()) continue;
        if (name.starts_with("pdp_ip") || name.starts_with("awdl") || name.starts_with("llw") ||
            name.starts_with("anpi") || name.starts_with("ipsec") || name.starts_with("ap")) {
            continue;
        }

        const auto* addr = reinterpret_cast<const sockaddr_in*>(iface->ifa_addr);
        char ip[INET_ADDRSTRLEN]{};
        if (inet_ntop(AF_INET, &addr->sin_addr, ip, sizeof(ip))) {
            raw.push_back({std::string(name), ip});
        }
    }
    freeifaddrs(interfaces);
    return rankLocalNetworkInterfaces(std::move(raw));
}
} // namespace spire::net
