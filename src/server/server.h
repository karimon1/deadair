// DEAD AIR - authoritative game server. Used by the dedicated server executable and, in-process,
// for single player (bound to localhost). The client never simulates authoritative state.
#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <enet/enet.h>

#include "bots/bot.h"
#include "bots/navgraph.h"
#include "core/config.h"
#include "gameplay/game_world.h"
#include "networking/net_common.h"
#include "networking/protocol.h"

namespace da {

struct ServerConfig {
    std::string name = "DEAD AIR BROADCAST NODE";
    std::string bindAddress;  // empty = any
    uint16_t port = kDefaultPort;
    int maxPlayers = 8;
    int bots = 3;
    int botSkill = 3;
    std::string map = "sublevel9";
    int timeLimitSec = 600;
    int fragLimit = 30;
    bool autoHop = true;
    int snapRate = 30;
    bool allowClientRestart = false;
    bool allowPause = false;
    int reconnectGraceSec = 120;
    int maxBadPackets = 20;

    void loadFrom(const Config& c);
};

class Server {
public:
    Server();
    ~Server();
    bool start(const ServerConfig& cfg, std::string& error);
    void stop();
    // Pumps the network and runs as many fixed ticks as `dt` covers.
    void update(double dt);
    bool running() const { return host_ != nullptr; }

    GameWorld* world() { return world_.get(); }
    const ServerConfig& config() const { return cfg_; }
    uint16_t port() const { return cfg_.port; }
    int humanCount() const;
    float bytesInPerSec() const { return meter_.inBps; }
    float bytesOutPerSec() const { return meter_.outBps; }
    std::string statusText() const;
    bool paused() const { return paused_; }
    void setPaused(bool p) { paused_ = p; }

    // Admin helpers (stdin console)
    void kick(int playerId, const std::string& reason);
    void addBot(int skill);
    void removeBot();

    // Raw UDP intercept for server-browser queries.
    int handleIntercept(ENetHost* host);

private:
    struct ClientConn {
        ENetPeer* peer = nullptr;
        int playerId = -1;
        bool welcomed = false;
        uint64_t token = 0;
        std::deque<UserCmd> cmdQueue;
        uint32_t lastQueuedSeq = 0;
        int badPackets = 0;
        int cmdsThisWindow = 0;
        double windowStart = 0;
        std::string address;
    };
    struct SavedScore {
        std::string name;
        int frags, deaths;
        double expireAt;
    };

    void onConnect(ENetPeer* peer);
    void onDisconnect(ENetPeer* peer);
    void onReceive(ENetPeer* peer, const uint8_t* data, size_t len, int channel);
    void handleHello(ClientConn& c, ByteReader& r);
    void handleInput(ClientConn& c, ByteReader& r);
    void strike(ClientConn& c, const char* why);
    void simTick();
    void sendSnapshots();
    void sendScores();
    ClientConn* conn(ENetPeer* peer);
    void ensureBotCount();
    void broadcastChat(const std::string& text);

    ServerConfig cfg_;
    ENetHost* host_ = nullptr;
    std::unique_ptr<GameWorld> world_;
    NavGraph nav_;
    std::vector<std::unique_ptr<Bot>> bots_;
    std::vector<std::unique_ptr<ClientConn>> conns_;
    std::map<uint64_t, SavedScore> saved_;
    BandwidthMeter meter_;
    Rng rng_;
    double clock_ = 0;
    double accum_ = 0;
    double scoreTimer_ = 0;
    int snapCounter_ = 0;
    int botNameCounter_ = 0;
    bool paused_ = false;
    int pausedKeepalive_ = 0;
    bool netInited_ = false;
};

}  // namespace da
