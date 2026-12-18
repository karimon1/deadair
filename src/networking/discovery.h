// DEAD AIR - server browser backend: LAN broadcast discovery plus direct queries to
// favorite / internet addresses. Servers answer on their game port (ENet intercept).
#pragma once

#include <string>
#include <vector>

#include <enet/enet.h>

#include "networking/protocol.h"

namespace da {

struct BrowserEntry {
    std::string host;  // ip as text
    uint16_t port = 0;
    ServerInfo info;
    int pingMs = -1;
    bool responded = false;
    bool favorite = false;
    std::string address() const { return host + ":" + std::to_string(port); }
};

class ServerBrowser {
public:
    ~ServerBrowser();
    bool open();
    void close();
    // Sends queries: LAN broadcast on basePort..basePort+range-1, localhost, and each favorite.
    void refresh(const std::vector<std::string>& favorites, uint16_t basePort, int range = 4);
    void update();  // non-blocking receive
    const std::vector<BrowserEntry>& entries() const { return entries_; }
    bool isOpen() const { return sock_ != ENET_SOCKET_NULL; }
    double sinceRefresh() const;

private:
    void sendQuery(const ENetAddress& addr);
    ENetSocket sock_ = ENET_SOCKET_NULL;
    uint32_t nonce_ = 0;
    uint32_t sentAtMs_ = 0;
    std::vector<BrowserEntry> entries_;
    bool netInited_ = false;
};

}  // namespace da
