#include "spire/net/Transport.hpp"

#include <uv.h>
#include <utility>

namespace spire::net {
std::vector<LocalNetworkInterface> detectLocalNetworkInterfaces() {
    uv_interface_address_t* interfaces = nullptr;
    int count = 0;
    if (uv_interface_addresses(&interfaces, &count) != 0) return {};

    std::vector<LocalNetworkInterface> raw;
    raw.reserve(count);
    for (int i = 0; i < count; ++i) {
        const auto& iface = interfaces[i];
        if (iface.is_internal || iface.address.address4.sin_family != AF_INET) continue;
        char ip[INET_ADDRSTRLEN]{};
        if (uv_ip4_name(&iface.address.address4, ip, sizeof(ip)) == 0)
            raw.push_back({iface.name ? iface.name : "", ip});
    }
    uv_free_interface_addresses(interfaces, count);
    return rankLocalNetworkInterfaces(std::move(raw));
}
} // namespace spire::net
