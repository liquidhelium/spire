#include "spire/net/Transport.hpp"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <utility>

namespace spire::net {
std::vector<LocalNetworkInterface> detectLocalNetworkInterfaces() {
    // Bionic exposes getifaddrs from API 24. Use the system implementation rather
    // than the engine's old libuv build for devices with restricted netlink access.
    ifaddrs* interfaces = nullptr;
    if (getifaddrs(&interfaces) != 0) return {};

    std::vector<LocalNetworkInterface> raw;
    for (auto* iface = interfaces; iface; iface = iface->ifa_next) {
        // Android may omit link flags even when an interface has an assigned IPv4.
        if (!iface->ifa_addr || iface->ifa_addr->sa_family != AF_INET) continue;
        // Cellular addresses are not room addresses. Keep VPNs even over mobile data.
        const std::string_view name = iface->ifa_name;
        if (name.starts_with("rmnet") || name.starts_with("ccmni")) continue;
        const auto* addr = reinterpret_cast<const sockaddr_in*>(iface->ifa_addr);
        char ip[INET_ADDRSTRLEN]{};
        if (inet_ntop(AF_INET, &addr->sin_addr, ip, sizeof(ip)))
            raw.push_back({iface->ifa_name, ip});
    }
    freeifaddrs(interfaces);
    return rankLocalNetworkInterfaces(std::move(raw));
}
} // namespace spire::net
