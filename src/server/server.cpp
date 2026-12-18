#include "server/server.h"

#include <algorithm>
#include <cstdio>
#include <random>
#include <unordered_map>

#include "core/log.h"

namespace da {

namespace {
std::unordered_map<ENetHost*, Server*> g_interceptMap;

int ENET_CALLBACK interceptThunk(ENetHost* host, ENetEvent* /*event*/) {
    auto it = g_interceptMap.find(host);
    return it == g_interceptMap.end() ? 0 : it->second->handleIntercept(host);
}

uint64_t randomToken() {
    std::random_device rd;
    uint64_t t = ((uint64_t)rd() << 32) ^ rd();
    return t ? t : 1;
}
}  // namespace

void ServerConfig::loadFrom(const Config& c) {
    name = c.getString("sv_name", name);
    bindAddress = c.getString("sv_bind", bindAddress);
    port = (uint16_t)std::clamp(c.getInt("sv_port", port), 1, 65535);
    maxPlayers = std::clamp(c.getInt("sv_maxplayers", maxPlayers), 1, kMaxPlayers);
    bots = std::clamp(c.getInt("sv_bots", bots), 0, kMaxPlayers - 1);
    botSkill = std::clamp(c.getInt("sv_botskill", botSkill), 1, 5);
    map = c.getString("sv_map", map);
    timeLimitSec = std::clamp(c.getInt("sv_timelimit", timeLimitSec), 0, 7200);
    fragLimit = std::clamp(c.getInt("sv_fraglimit", fragLimit), 0, 999);
    autoHop = c.getBool("sv_autohop", autoHop);
    snapRate = std::clamp(c.getInt("sv_snaprate", snapRate), 10, 60);
    allowClientRestart = c.getBool("sv_allow_restart", allowClientRestart);
    reconnectGraceSec = std::clamp(c.getInt("sv_reconnect_grace", reconnectGraceSec), 0, 3600);
}

Server::Server() : rng_(randomToken()) {}
Server::~Server() { stop(); }

bool Server::start(const ServerConfig& cfg, std::string& error) {
    stop();
    cfg_ = cfg;
    if (!netInit()) {
        error = "network init failed";
        return false;
    }
    netInited_ = true;
    auto map = loadMap(cfg_.map, error);
    if (!map) return false;

    ENetAddress addr;
    addr.host = ENET_HOST_ANY;
    addr.port = cfg_.port;
    if (!cfg_.bindAddress.empty() && enet_address_set_host(&addr, cfg_.bindAddress.c_str()) != 0) {
        error = "invalid bind address " + cfg_.bindAddress;
        return false;
    }
    host_ = enet_host_create(&addr, (size_t)kMaxPlayers + 4, kNumChannels, 0, 0);
    if (!host_) {
        error = "could not bind UDP port " + std::to_string(cfg_.port) + " (already in use?)";
        return false;
    }
    g_interceptMap[host_] = this;
    host_->intercept = interceptThunk;

    world_ = std::make_unique<GameWorld>(map, randomToken());
    MatchRules rules;
    rules.timeLimitSec = cfg_.timeLimitSec;
    rules.fragLimit = cfg_.fragLimit;
    rules.autoHop = cfg_.autoHop;
    world_->setRules(rules);
    nav_.build(*map, world_->moveParams());
    bots_.clear();
    ensureBotCount();
    world_->restartMatch();
    LOGI("server '%s' listening on UDP %u, map %s, max %d players, %d bots", cfg_.name.c_str(), cfg_.port,
         cfg_.map.c_str(), cfg_.maxPlayers, cfg_.bots);
    return true;
}

void Server::stop() {
    if (host_) {
        for (auto& c : conns_)
            if (c->peer) enet_peer_disconnect_now(c->peer, 0);
        enet_host_flush(host_);
        g_interceptMap.erase(host_);
        enet_host_destroy(host_);
        host_ = nullptr;
    }
    conns_.clear();
    bots_.clear();
    world_.reset();
    if (netInited_) {
        netShutdown();
        netInited_ = false;
    }
}

int Server::humanCount() const {
    int n = 0;
    for (auto& c : conns_)
        if (c->playerId >= 0) ++n;
    return n;
}

Server::ClientConn* Server::conn(ENetPeer* peer) {
    for (auto& c : conns_)
        if (c->peer == peer) return c.get();
    return nullptr;
}

int Server::handleIntercept(ENetHost* host) {
    uint32_t nonce;
    if (!readQuery(host->receivedData, host->receivedDataLength, nonce)) return 0;  // not ours: ENet handles it
    ServerInfo info;
    info.port = cfg_.port;
    info.name = cfg_.name;
    info.map = world_ ? world_->map().name : cfg_.map;
    info.players = (uint8_t)(world_ ? world_->playerCount(true) : 0);
    info.maxPlayers = (uint8_t)cfg_.maxPlayers;
    info.bots = (uint8_t)bots_.size();
    info.matchState = world_ ? (uint8_t)world_->matchState() : 0;
    ByteWriter w;
    writeInfo(w, nonce, info);
    ENetBuffer buf;
    buf.data = (void*)w.data().data();
    buf.dataLength = w.size();
    enet_socket_send(host->socket, &host->receivedAddress, &buf, 1);
    return 1;
}

void Server::update(double dt) {
    if (!host_) return;
    clock_ += dt;
    ENetEvent ev;
    int guard = 0;
    while (enet_host_service(host_, &ev, 0) > 0 && guard++ < 4096) {
        switch (ev.type) {
            case ENET_EVENT_TYPE_CONNECT: onConnect(ev.peer); break;
            case ENET_EVENT_TYPE_DISCONNECT: onDisconnect(ev.peer); break;
            case ENET_EVENT_TYPE_RECEIVE:
                onReceive(ev.peer, ev.packet->data, ev.packet->dataLength, ev.channelID);
                enet_packet_destroy(ev.packet);
                break;
            default: break;
        }
    }
    accum_ += dt;
    int ticks = 0;
    while (accum_ >= kTickDt && ticks < 8) {
        accum_ -= kTickDt;
        if (!paused_) simTick();
        else if (++pausedKeepalive_ >= (int)kTickRate / 4) {
            pausedKeepalive_ = 0;
            sendSnapshots();  // keep clients' link alive while the simulation is frozen
        }
        ++ticks;
    }
    if (accum_ > 0.25) accum_ = 0;  // way behind: drop time rather than spiral
    meter_.update(host_, dt);
    enet_host_flush(host_);

    // expire saved reconnect scores
    for (auto it = saved_.begin(); it != saved_.end();) {
        if (it->second.expireAt < clock_) it = saved_.erase(it);
        else ++it;
    }
}

void Server::onConnect(ENetPeer* peer) {
    if ((int)conns_.size() >= kMaxPlayers + 2) {
        enet_peer_disconnect_now(peer, 0);
        return;
    }
    enet_peer_timeout(peer, 32, 4000, 8000);
    auto c = std::make_unique<ClientConn>();
    c->peer = peer;
    c->windowStart = clock_;
    c->address = addressToString(peer->address);
    LOGI("connection from %s", c->address.c_str());
    conns_.push_back(std::move(c));
}

void Server::onDisconnect(ENetPeer* peer) {
    auto it = std::find_if(conns_.begin(), conns_.end(), [&](auto& c) { return c->peer == peer; });
    if (it == conns_.end()) return;
    ClientConn& c = **it;
    if (c.playerId >= 0 && world_) {
        Player& p = world_->players()[c.playerId];
        LOGI("player %d '%s' disconnected (%s)", c.playerId, p.name.c_str(), c.address.c_str());
        if (c.token && cfg_.reconnectGraceSec > 0)
            saved_[c.token] = {p.name, p.frags, p.deaths, clock_ + cfg_.reconnectGraceSec};
        broadcastChat(p.name + " LOST SIGNAL");
        world_->removePlayer(c.playerId);
    }
    conns_.erase(it);
    ensureBotCount();
}

void Server::strike(ClientConn& c, const char* why) {
    ++c.badPackets;
    LOGW("bad packet from %s: %s (%d)", c.address.c_str(), why, c.badPackets);
    if (c.badPackets >= cfg_.maxBadPackets) {
        LOGW("dropping %s: too many invalid messages", c.address.c_str());
        enet_peer_disconnect(c.peer, 1);
    }
}

void Server::onReceive(ENetPeer* peer, const uint8_t* data, size_t len, int /*channel*/) {
    ClientConn* c = conn(peer);
    if (!c) return;
    if (len == 0 || len > kMaxClientPacket) {
        strike(*c, "bad size");
        return;
    }
    ByteReader r(data, len);
    MsgType type = (MsgType)r.u8();
    if (!c->welcomed && type != MsgType::C_Hello) {
        strike(*c, "message before hello");
        return;
    }
    switch (type) {
        case MsgType::C_Hello: handleHello(*c, r); break;
        case MsgType::C_Input: handleInput(*c, r); break;
        case MsgType::C_Chat: {
            std::string s = r.str(120);
            if (r.fail() || !r.atEnd()) { strike(*c, "bad chat"); break; }
            s = sanitizeChat(s);
            if (!s.empty() && c->playerId >= 0) {
                ByteWriter w;
                writeChat(w, (uint8_t)c->playerId, s, true);
                broadcastPacket(host_, kChannelReliable, w, true);
            }
            break;
        }
        case MsgType::C_Command: {
            auto cmd = readCommand(r);
            if (!cmd) { strike(*c, "bad command"); break; }
            if (*cmd == ClientCommand::Suicide && c->playerId >= 0) world_->killPlayer(c->playerId, c->playerId, WP_NOISE);
            else if (*cmd == ClientCommand::Restart && cfg_.allowClientRestart) {
                LOGI("match restart requested by client");
                world_->restartMatch();
            } else if ((*cmd == ClientCommand::Pause || *cmd == ClientCommand::Unpause) && cfg_.allowPause) {
                paused_ = *cmd == ClientCommand::Pause;
            }
            break;
        }
        default: strike(*c, "unknown message type"); break;
    }
}

void Server::handleHello(ClientConn& c, ByteReader& r) {
    if (c.welcomed) {
        strike(c, "duplicate hello");
        return;
    }
    auto hello = readHello(r);
    auto reject = [&](const std::string& why) {
        ByteWriter w;
        writeReject(w, why);
        sendPacket(c.peer, kChannelReliable, w, true);
        enet_peer_disconnect_later(c.peer, 2);
        LOGI("rejected %s: %s", c.address.c_str(), why.c_str());
    };
    if (!hello) {
        reject("MALFORMED HANDSHAKE");
        return;
    }
    if (hello->protocol != kProtocolVersion) {
        reject("PROTOCOL MISMATCH: SERVER " + std::to_string(kProtocolVersion) + " CLIENT " +
               std::to_string(hello->protocol));
        return;
    }
    // A quick reconnect may arrive before the old connection timed out: retire the stale one.
    bool restored = false;
    SavedScore restore{};
    if (hello->reconnectToken) {
        for (auto& other : conns_) {
            if (other.get() != &c && other->token == hello->reconnectToken && other->playerId >= 0) {
                Player& op = world_->players()[other->playerId];
                saved_[other->token] = {op.name, op.frags, op.deaths, clock_ + cfg_.reconnectGraceSec};
                world_->removePlayer(other->playerId);
                other->playerId = -1;
                enet_peer_disconnect_now(other->peer, 0);
                other->peer = nullptr;
            }
        }
        conns_.erase(std::remove_if(conns_.begin(), conns_.end(), [](auto& x) { return x->peer == nullptr; }),
                     conns_.end());
        auto it = saved_.find(hello->reconnectToken);
        if (it != saved_.end()) {
            restored = true;
            restore = it->second;
            saved_.erase(it);
        }
    }
    if (humanCount() >= cfg_.maxPlayers) {
        reject("SERVER FULL");
        return;
    }
    // make room by retiring a bot if needed
    if (world_->playerCount(true) >= cfg_.maxPlayers && !bots_.empty()) removeBot();
    std::string name = sanitizeName(hello->name);
    if (name.empty()) name = "VIEWER";
    // duplicate names get a numeric suffix so the kill feed and roster stay unambiguous
    auto taken = [&](const std::string& n) {
        for (const Player& p : world_->players())
            if (p.active && p.name == n) return true;
        return false;
    };
    if (taken(name)) {
        std::string base = name.substr(0, kMaxNameLen - 3);
        for (int i = 2; i < 100; ++i) {
            std::string cand = base + "(" + std::to_string(i) + ")";
            if (!taken(cand)) {
                name = cand;
                break;
            }
        }
    }
    int id = world_->addPlayer(name, false);
    if (id < 0) {
        reject("SERVER FULL");
        return;
    }
    c.playerId = id;
    c.welcomed = true;
    c.token = restored ? hello->reconnectToken : randomToken();
    if (restored) {
        world_->players()[id].frags = restore.frags;
        world_->players()[id].deaths = restore.deaths;
    }
    WelcomeMsg wm;
    wm.clientId = (uint8_t)id;
    wm.token = c.token;
    wm.serverName = cfg_.name;
    wm.mapFile = world_->map().file;
    wm.timeLimitSec = (uint16_t)cfg_.timeLimitSec;
    wm.fragLimit = (uint16_t)cfg_.fragLimit;
    wm.autoHop = cfg_.autoHop;
    wm.allowRestart = cfg_.allowClientRestart;
    wm.restored = restored;
    wm.serverTimeMs = world_->timeMs();
    ByteWriter w;
    writeWelcome(w, wm);
    sendPacket(c.peer, kChannelReliable, w, true);
    LOGI("player %d '%s' joined from %s%s", id, name.c_str(), c.address.c_str(), restored ? " (score restored)" : "");
    broadcastChat(name + (restored ? " RE-ESTABLISHED SIGNAL" : " ENTERED THE BROADCAST"));
    ensureBotCount();
    sendScores();
}

void Server::handleInput(ClientConn& c, ByteReader& r) {
    auto cmds = readInput(r);
    if (!cmds) {
        strike(c, "malformed input");
        return;
    }
    if (clock_ - c.windowStart >= 1.0) {
        c.windowStart = clock_;
        c.cmdsThisWindow = 0;
    }
    for (const UserCmd& cmd : *cmds) {
        if (cmd.seq <= c.lastQueuedSeq) continue;  // redundant copy
        if (++c.cmdsThisWindow > 150) {            // speed-hack / flood protection
            if (c.cmdsThisWindow == 151) strike(c, "command flood");
            continue;
        }
        c.lastQueuedSeq = cmd.seq;
        c.cmdQueue.push_back(cmd);
    }
    while (c.cmdQueue.size() > 30) c.cmdQueue.pop_front();
}

void Server::simTick() {
    for (auto& c : conns_) {
        if (c->playerId < 0) continue;
        size_t q = c->cmdQueue.size();
        int n = q > 8 ? 3 : (q > 3 ? 2 : 1);  // gently drain a backlog
        for (int k = 0; k < n && !c->cmdQueue.empty(); ++k) {
            world_->runPlayerCmd(c->playerId, c->cmdQueue.front());
            c->cmdQueue.pop_front();
        }
        world_->players()[c->playerId].ping = (int)c->peer->roundTripTime;
    }
    for (auto& b : bots_) {
        UserCmd cmd = b->think(*world_, nav_);
        world_->runPlayerCmd(b->playerId(), cmd);
    }
    world_->tick();

    auto events = world_->takeEvents();
    for (size_t i = 0; i < events.size(); i += 48) {
        std::vector<GameEvent> chunk(events.begin() + (long)i, events.begin() + (long)std::min(events.size(), i + 48));
        ByteWriter w;
        writeEvents(w, chunk);
        broadcastPacket(host_, kChannelReliable, w, true);
    }
    int snapInterval = std::max(1, (int)kTickRate / cfg_.snapRate);
    if (++snapCounter_ >= snapInterval) {
        snapCounter_ = 0;
        sendSnapshots();
    }
    scoreTimer_ += kTickDt;
    if (world_->takeScoreDirty() || scoreTimer_ >= 2.0) {
        scoreTimer_ = 0;
        sendScores();
    }
}

void Server::sendSnapshots() {
    SnapshotMsg base;
    base.tick = world_->tickCount();
    base.serverTimeMs = world_->timeMs();
    base.matchState = world_->matchState();
    base.timeLeftMs = world_->matchTimeLeftMs();
    for (int i = 0; i < kMaxPlayers; ++i) {
        const Player& p = world_->players()[i];
        if (!p.active) continue;
        NetPlayer np;
        np.id = (uint8_t)i;
        np.flags = (p.alive ? NPF_ALIVE : 0) | ((p.pm.flags & PMF_CROUCHED) ? NPF_CROUCH : 0) |
                   ((p.pm.flags & PMF_ON_GROUND) ? NPF_GROUND : 0) | (p.firedThisTick ? NPF_FIRING : 0) |
                   (p.spawnProtectMs > 0 ? NPF_PROTECTED : 0) | (p.isBot ? NPF_BOT : 0);
        np.weapon = p.weapon;
        np.spawnCount = p.spawnCount;
        np.origin = p.pm.origin;
        np.velocity = p.pm.velocity;
        np.yaw = p.yaw;
        np.pitch = p.pitch;
        base.players.push_back(np);
    }
    for (const Projectile& pr : world_->projectiles()) base.projectiles.push_back({pr.id, pr.owner, pr.pos, pr.vel});
    const auto& items = world_->items();
    for (size_t i = 0; i < items.size() && i < 64; ++i)
        if (items[i].available) base.itemMask |= (1ull << i);

    for (auto& c : conns_) {
        if (c->playerId < 0) continue;
        const Player& p = world_->players()[c->playerId];
        SnapshotMsg m = base;
        m.ackCmdSeq = p.lastCmdSeq;
        m.selfPm = p.pm;
        m.selfYaw = p.yaw;
        m.health = (int16_t)p.health;
        m.armor = (int16_t)p.armor;
        m.weapon = p.weapon;
        m.weaponMask = 0;
        for (int w = 0; w < WP_COUNT; ++w) {
            if (p.hasWeapon[w]) m.weaponMask |= (uint8_t)(1 << w);
            m.ammo[w] = (uint16_t)std::max(0, p.ammo[w]);
        }
        m.selfAlive = p.alive;
        m.selfSpawnCount = p.spawnCount;
        m.respawnMs = (uint16_t)std::min(p.respawnMs, 60000);
        ByteWriter w;
        writeSnapshot(w, m);
        sendPacket(c->peer, kChannelUnreliable, w, false);
    }
}

void Server::sendScores() {
    ScoresMsg m;
    for (int i = 0; i < kMaxPlayers; ++i) {
        const Player& p = world_->players()[i];
        if (!p.active) continue;
        m.entries.push_back({(uint8_t)i, p.name, (int16_t)p.frags, (int16_t)p.deaths, (uint16_t)std::min(p.ping, 9999), p.isBot});
    }
    ByteWriter w;
    writeScores(w, m);
    broadcastPacket(host_, kChannelReliable, w, true);
}

void Server::broadcastChat(const std::string& text) {
    if (!host_) return;
    ByteWriter w;
    writeChat(w, 255, sanitizeChat(text), true);
    broadcastPacket(host_, kChannelReliable, w, true);
}

void Server::ensureBotCount() {
    if (!world_) return;
    int desired = std::max(0, std::min(cfg_.bots, cfg_.maxPlayers - humanCount()));
    while ((int)bots_.size() > desired) removeBot();
    while ((int)bots_.size() < desired) {
        size_t before = bots_.size();
        addBot(cfg_.botSkill);
        if (bots_.size() == before) break;
    }
}

void Server::addBot(int skill) {
    int id = world_->addPlayer(botName(botNameCounter_++), true, skill);
    if (id < 0) return;
    bots_.push_back(std::make_unique<Bot>(id, skill, randomToken()));
    LOGI("bot '%s' (skill %d %s) joined as %d", world_->players()[id].name.c_str(), skill, botSkillName(skill), id);
}

void Server::removeBot() {
    if (bots_.empty()) return;
    int id = bots_.back()->playerId();
    world_->removePlayer(id);
    bots_.pop_back();
}

void Server::kick(int playerId, const std::string& reason) {
    for (auto& c : conns_) {
        if (c->playerId != playerId) continue;
        ByteWriter w;
        writeReject(w, reason);
        sendPacket(c->peer, kChannelReliable, w, true);
        enet_peer_disconnect_later(c->peer, 3);
    }
}

std::string Server::statusText() const {
    if (!world_) return "server not running";
    char buf[256];
    std::string s;
    snprintf(buf, sizeof(buf), "map %s | state %d | time left %ds | in %.1f KB/s out %.1f KB/s\n",
             world_->map().file.c_str(), (int)world_->matchState(), world_->matchTimeLeftMs() / 1000,
             meter_.inBps / 1024.0f, meter_.outBps / 1024.0f);
    s += buf;
    for (int i = 0; i < kMaxPlayers; ++i) {
        const Player& p = world_->players()[i];
        if (!p.active) continue;
        snprintf(buf, sizeof(buf), "  #%-2d %-16s frags %3d deaths %3d ping %4d %s\n", i, p.name.c_str(), p.frags,
                 p.deaths, p.ping, p.isBot ? "[BOT]" : "");
        s += buf;
    }
    return s;
}

}  // namespace da
