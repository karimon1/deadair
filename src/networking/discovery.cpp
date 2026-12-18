#include "networking/discovery.h"

#include <random>

#include "core/log.h"
#include "networking/net_common.h"

namespace da {

ServerBrowser::~ServerBrowser() { close(); }

bool ServerBrowser::open() {
    if (sock_ != ENET_SOCKET_NULL) return true;
    if (!netInit()) return false;
    netInited_ = true;
    sock_ = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    if (sock_ == ENET_SOCKET_NULL) return false;
    enet_socket_set_option(sock_, ENET_SOCKOPT_NONBLOCK, 1);
    enet_socket_set_option(sock_, ENET_SOCKOPT_BROADCAST, 1);
    ENetAddress any;
    any.host = ENET_HOST_ANY;
    any.port = 0;
    enet_socket_bind(sock_, &any);
    return true;
}

void ServerBrowser::close() {
    if (sock_ != ENET_SOCKET_NULL) enet_socket_destroy(sock_);
    sock_ = ENET_SOCKET_NULL;
    if (netInited_) {
        netShutdown();
        netInited_ = false;
    }
}

double ServerBrowser::sinceRefresh() const { return (enet_time_get() - sentAtMs_) / 1000.0; }

void ServerBrowser::sendQuery(const ENetAddress& addr) {
    ByteWriter w;
    writeQuery(w, nonce_);
    ENetBuffer b;
    b.data = (void*)w.data().data();
    b.dataLength = w.size();
    enet_socket_send(sock_, &addr, &b, 1);
}

void ServerBrowser::refresh(const std::vector<std::string>& favorites, uint16_t basePort, int range) {
    if (!open()) return;
    std::random_device rd;
    nonce_ = rd();
    sentAtMs_ = enet_time_get();
    // keep favorites listed even if they don't answer
    entries_.clear();
    for (int i = 0; i < range; ++i) {
        ENetAddress a;
        a.host = ENET_HOST_BROADCAST;
        a.port = (uint16_t)(basePort + i);
        sendQuery(a);
        enet_address_set_host_ip(&a, "127.0.0.1");
        sendQuery(a);
    }
    for (const std::string& f : favorites) {
        std::string host;
        uint16_t port;
        if (!parseHostPort(f, host, port, basePort)) continue;
        ENetAddress a;
        if (enet_address_set_host(&a, host.c_str()) != 0) continue;  // DNS for internet hosts
        a.port = port;
        sendQuery(a);
        BrowserEntry e;
        char ip[64];
        enet_address_get_host_ip(&a, ip, sizeof(ip));
        e.host = ip;
        e.port = port;
        e.favorite = true;
        e.info.name = f;
        entries_.push_back(e);
    }
}

void ServerBrowser::update() {
    if (sock_ == ENET_SOCKET_NULL) return;
    for (int guard = 0; guard < 64; ++guard) {
        uint8_t data[1024];
        ENetBuffer b;
        b.data = data;
        b.dataLength = sizeof(data);
        ENetAddress from;
        int n = enet_socket_receive(sock_, &from, &b, 1);
        if (n <= 0) break;
        uint32_t nonce;
        ServerInfo info;
        if (!readInfo(data, (size_t)n, nonce, info) || nonce != nonce_) continue;
        char ip[64];
        enet_address_get_host_ip(&from, ip, sizeof(ip));
        BrowserEntry* e = nullptr;
        for (auto& x : entries_)
            if (x.host == ip && x.port == info.port) e = &x;
        if (!e) {
            entries_.push_back({});
            e = &entries_.back();
            e->host = ip;
            e->port = info.port;
        }
        e->info = info;
        e->responded = true;
        e->pingMs = (int)(enet_time_get() - sentAtMs_);
    }
}

}  // namespace da
