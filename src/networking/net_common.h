// DEAD AIR - ENet helpers shared by client and server.
#pragma once

#include <cstdint>
#include <string>

#include <enet/enet.h>

#include "networking/net_buffer.h"

namespace da {

bool netInit();      // idempotent, reference counted
void netShutdown();

// "host", "host:port", "[ipv6]:port" not supported (ENet 1.3 is IPv4).
bool parseHostPort(const std::string& in, std::string& host, uint16_t& port, uint16_t defPort);
std::string addressToString(const ENetAddress& a);

void sendPacket(ENetPeer* peer, int channel, const ByteWriter& w, bool reliable);
void broadcastPacket(ENetHost* host, int channel, const ByteWriter& w, bool reliable);

// Measures bytes/second in each direction from ENet's host counters.
struct BandwidthMeter {
    uint32_t lastSent = 0, lastRecv = 0;
    double accum = 0;
    float inBps = 0, outBps = 0;
    void update(ENetHost* host, double dt);
};

}  // namespace da
