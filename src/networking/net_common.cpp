#include "networking/net_common.h"

#include <cstdio>
#include <cstdlib>

#include "core/log.h"

namespace da {
namespace {
int g_netRefs = 0;
}

bool netInit() {
    if (g_netRefs++ > 0) return true;
    if (enet_initialize() != 0) {
        LOGE("enet_initialize failed");
        g_netRefs = 0;
        return false;
    }
    return true;
}

void netShutdown() {
    if (g_netRefs <= 0) return;
    if (--g_netRefs == 0) enet_deinitialize();
}

bool parseHostPort(const std::string& in, std::string& host, uint16_t& port, uint16_t defPort) {
    host.clear();
    port = defPort;
    std::string s = in;
    while (!s.empty() && s.back() == ' ') s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    if (s.empty()) return false;
    size_t colon = s.rfind(':');
    if (colon != std::string::npos) {
        std::string p = s.substr(colon + 1);
        char* end = nullptr;
        long v = strtol(p.c_str(), &end, 10);
        if (p.empty() || *end != 0 || v <= 0 || v > 65535) return false;
        port = (uint16_t)v;
        s = s.substr(0, colon);
    }
    if (s.empty() || s.size() > 253) return false;
    for (char c : s)
        if (!(isalnum((unsigned char)c) || c == '.' || c == '-')) return false;
    host = s;
    return true;
}

std::string addressToString(const ENetAddress& a) {
    char ip[64];
    if (enet_address_get_host_ip(&a, ip, sizeof(ip)) != 0) snprintf(ip, sizeof(ip), "?");
    return std::string(ip) + ":" + std::to_string(a.port);
}

void sendPacket(ENetPeer* peer, int channel, const ByteWriter& w, bool reliable) {
    if (!peer) return;
    ENetPacket* p = enet_packet_create(w.data().data(), w.size(),
                                       reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
    if (enet_peer_send(peer, (enet_uint8)channel, p) != 0) enet_packet_destroy(p);
}

void broadcastPacket(ENetHost* host, int channel, const ByteWriter& w, bool reliable) {
    ENetPacket* p = enet_packet_create(w.data().data(), w.size(),
                                       reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
    enet_host_broadcast(host, (enet_uint8)channel, p);
}

void BandwidthMeter::update(ENetHost* host, double dt) {
    if (!host) return;
    accum += dt;
    if (accum < 1.0) return;
    uint32_t s = host->totalSentData, r = host->totalReceivedData;
    outBps = (float)((s - lastSent) / accum);
    inBps = (float)((r - lastRecv) / accum);
    lastSent = s;
    lastRecv = r;
    accum = 0;
}

}  // namespace da
