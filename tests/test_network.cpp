// Networking integration tests: a real authoritative Server and independent ClientSessions talk
// over UDP (ENet) on localhost. Verifies handshake, prediction/reconciliation accuracy,
// remote-player synchronization, events, reconnection with score restore, malformed-packet
// defense and server-browser queries.
#include <chrono>
#include <thread>

#include "client/client_session.h"
#include "networking/discovery.h"
#include "server/server.h"
#include "test_framework.h"

using namespace da;

namespace {
using Clock = std::chrono::steady_clock;

struct Harness {
    Server sv;
    std::vector<ClientSession*> clients;
    std::vector<InputSample> inputs;
    Clock::time_point last = Clock::now();

    void pump(double seconds, const std::function<bool()>& until = nullptr) {
        auto end = Clock::now() + std::chrono::duration<double>(seconds);
        while (Clock::now() < end) {
            auto now = Clock::now();
            double dt = std::chrono::duration<double>(now - last).count();
            last = now;
            sv.update(dt);
            for (size_t i = 0; i < clients.size(); ++i) clients[i]->update(dt, inputs[i]);
            if (until && until()) return;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
};

ServerConfig testConfig(uint16_t port) {
    ServerConfig c;
    c.port = port;
    c.bots = 0;
    c.map = "sublevel9";
    c.maxPlayers = 4;
    c.timeLimitSec = 600;
    c.fragLimit = 0;
    c.reconnectGraceSec = 60;
    c.maxBadPackets = 5;
    return c;
}

const RemotePlayerView* findRemote(const std::vector<RemotePlayerView>& v, int id) {
    for (const auto& r : v)
        if (r.id == id) return &r;
    return nullptr;
}
}  // namespace

TEST(net_two_clients_synchronize_gameplay) {
    Harness h;
    std::string err;
    CHECK(h.sv.start(testConfig(37971), err));
    ClientSession a, b;
    CHECK(a.connect("127.0.0.1", 37971, "ALPHA", err));
    CHECK(b.connect("127.0.0.1", 37971, "BRAVO", err));
    h.clients = {&a, &b};
    h.inputs.resize(2);
    h.pump(4.0, [&] { return a.inGame() && b.inGame(); });
    CHECK(a.inGame() && b.inGame());
    CHECK(a.clientId() != b.clientId());
    if (!a.inGame() || !b.inGame()) return;
    h.pump(0.5);

    GameWorld& w = *h.sv.world();
    // A fixed open lane: spawns are random and some face a wall within a few steps.
    w.players()[a.clientId()].pm = PlayerMove{};
    w.players()[a.clientId()].pm.origin = {-420, 0.5f, 250};
    h.inputs[0].yaw = -90;
    h.pump(0.3);
    Vec3 start = w.players()[a.clientId()].pm.origin;
    // ALPHA runs and jumps; BRAVO stands still and watches.
    h.inputs[0].forward = 1.0f;
    h.inputs[0].buttons = BTN_JUMP;
    h.pump(1.2);
    h.inputs[0].forward = 0;
    h.inputs[0].buttons = 0;
    h.pump(1.0);

    Vec3 serverPos = w.players()[a.clientId()].pm.origin;
    float moved = length(serverPos - start);
    fprintf(stderr, "    alpha moved %.1f units on the server\n", moved);
    CHECK(moved > 150.0f);
    // prediction converged on the authoritative state
    float predErr = length(a.localMove().origin - serverPos);
    fprintf(stderr, "    prediction error after settle: %.3f\n", predErr);
    CHECK(predErr < 1.0f);
    // BRAVO sees ALPHA where the server has it
    auto remotes = b.remotePlayers();
    const RemotePlayerView* ra = findRemote(remotes, a.clientId());
    CHECK(ra != nullptr);
    if (ra) {
        float syncErr = length(ra->origin - serverPos);
        fprintf(stderr, "    remote view error: %.3f\n", syncErr);
        CHECK(syncErr < 2.0f);
    }
    // ALPHA sees BRAVO too
    CHECK(findRemote(a.remotePlayers(), b.clientId()) != nullptr);
    // jump events from ALPHA were delivered to BRAVO
    bool sawJump = false;
    for (const GameEvent& e : b.takeEvents())
        if (e.type == EventType::Jump && e.a == a.clientId()) sawJump = true;
    CHECK(sawJump);
    // roster
    CHECK(a.scores().entries.size() == 2 && b.scores().entries.size() == 2);
    CHECK(b.playerName(a.clientId()) == "ALPHA");
    CHECK(a.pingMs() >= 0 && a.bytesInPerSec() > 0);

    // ---- combat synchronization: ALPHA kills BRAVO; both clients learn about it
    w.players()[a.clientId()].hasWeapon[WP_SNIPER] = true;
    w.players()[a.clientId()].ammo[WP_SNIPER] = 10;
    w.players()[b.clientId()].spawnProtectMs = 0;
    w.players()[b.clientId()].health = 1;
    h.pump(6.0, [&] { return w.matchState() == MatchState::Live; });  // warmup end respawns everyone
    CHECK(w.matchState() == MatchState::Live);
    w.players()[a.clientId()].hasWeapon[WP_SNIPER] = true;
    w.players()[a.clientId()].ammo[WP_SNIPER] = 10;
    w.players()[b.clientId()].spawnProtectMs = 0;
    w.players()[b.clientId()].health = 1;
    // place both under the west balcony with a clear line of sight (server-side teleport)
    w.players()[a.clientId()].pm.origin = {-420, 0.5f, 250};
    w.players()[a.clientId()].pm.velocity = {};
    w.players()[b.clientId()].pm.origin = {-420, 0.5f, -250};
    w.players()[b.clientId()].pm.velocity = {};
    w.players()[a.clientId()].history.clear();
    w.players()[b.clientId()].history.clear();
    h.pump(0.3);
    Vec3 pa = w.players()[a.clientId()].eye();
    Vec3 pb = w.players()[b.clientId()].pm.origin + Vec3{0, 30, 0};
    bool los = w.visible(pa, pb);
    if (los) {
        Vec3 d = pb - pa;
        h.inputs[0].yaw = std::atan2(d.z, d.x) * kRad2Deg;
        h.inputs[0].pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) * kRad2Deg;
        h.inputs[0].weapon = WP_SNIPER;
        h.inputs[0].buttons = BTN_AIM;
        h.pump(0.6);
        h.inputs[0].buttons = BTN_ATTACK | BTN_AIM;
        h.pump(0.5, [&] { return !w.players()[b.clientId()].alive; });
        h.inputs[0].buttons = 0;
        h.pump(0.5);
        CHECK(!w.players()[b.clientId()].alive || w.players()[b.clientId()].deaths > 0);
        bool killSeen = false;
        for (const GameEvent& e : a.takeEvents())
            if (e.type == EventType::Kill && e.b == b.clientId()) killSeen = true;
        CHECK(killSeen);
        int fragsSeenByB = -999;
        for (auto& e : b.scores().entries)
            if (e.id == a.clientId()) fragsSeenByB = e.frags;
        CHECK(fragsSeenByB == 1);
    } else {
        fprintf(stderr, "    (no line of sight between spawns; combat sync skipped)\n");
    }
    a.disconnect();
    b.disconnect();
    h.sv.stop();
}

TEST(net_reconnect_restores_score) {
    Harness h;
    std::string err;
    CHECK(h.sv.start(testConfig(37972), err));
    ClientSession a;
    CHECK(a.connect("127.0.0.1", 37972, "PERSISTENT", err));
    h.clients = {&a};
    h.inputs.resize(1);
    h.pump(4.0, [&] { return a.inGame(); });
    CHECK(a.inGame());
    if (!a.inGame()) return;
    h.sv.world()->players()[a.clientId()].frags = 7;
    h.sv.world()->players()[a.clientId()].deaths = 2;
    h.pump(0.2);

    a.simulateConnectionLoss();
    CHECK(a.state() == ConnState::SignalLost);
    h.pump(8.0, [&] { return a.inGame(); });
    CHECK(a.inGame());
    CHECK(a.welcome().restored);
    if (a.inGame()) {
        const Player& p = h.sv.world()->players()[a.clientId()];
        CHECK(p.frags == 7);
        CHECK(p.deaths == 2);
        CHECK(p.name == "PERSISTENT");
        CHECK(h.sv.humanCount() == 1);  // the stale connection was retired
    }
    a.disconnect();
    h.sv.stop();
}

TEST(net_server_shutdown_detected_by_client) {
    Harness h;
    std::string err;
    CHECK(h.sv.start(testConfig(37973), err));
    ClientSession a;
    a.timeoutSec = 1.5f;
    CHECK(a.connect("127.0.0.1", 37973, "WATCHER", err));
    h.clients = {&a};
    h.inputs.resize(1);
    h.pump(4.0, [&] { return a.inGame(); });
    CHECK(a.inGame());
    h.sv.stop();
    h.pump(4.0, [&] { return a.state() == ConnState::SignalLost; });
    CHECK(a.state() == ConnState::SignalLost);
    a.disconnect();
}

TEST(net_malformed_packets_get_client_dropped) {
    Harness h;
    std::string err;
    CHECK(h.sv.start(testConfig(37974), err));
    ClientSession good;
    CHECK(good.connect("127.0.0.1", 37974, "GOOD", err));
    h.clients = {&good};
    h.inputs.resize(1);

    netInit();
    ENetHost* evil = enet_host_create(nullptr, 1, kNumChannels, 0, 0);
    ENetAddress addr;
    enet_address_set_host_ip(&addr, "127.0.0.1");
    addr.port = 37974;
    ENetPeer* peer = enet_host_connect(evil, &addr, kNumChannels, 0);
    bool evilConnected = false, evilDropped = false;
    int sent = 0;
    auto pumpEvil = [&] {
        ENetEvent ev;
        while (enet_host_service(evil, &ev, 0) > 0) {
            if (ev.type == ENET_EVENT_TYPE_CONNECT) evilConnected = true;
            if (ev.type == ENET_EVENT_TYPE_DISCONNECT) evilDropped = true;
            if (ev.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(ev.packet);
        }
        if (evilConnected && !evilDropped && sent < 40) {
            // garbage: input before hello, unknown types, oversized
            uint8_t junk[64];
            for (int i = 0; i < 64; ++i) junk[i] = (uint8_t)(i * 37 + sent);
            junk[0] = sent % 2 ? (uint8_t)MsgType::C_Input : (uint8_t)200;
            ENetPacket* p = enet_packet_create(junk, sizeof(junk), ENET_PACKET_FLAG_RELIABLE);
            enet_peer_send(peer, 0, p);
            ++sent;
        }
        enet_host_flush(evil);
        return evilDropped && good.inGame();
    };
    h.pump(6.0, pumpEvil);
    CHECK(evilConnected);
    CHECK(evilDropped);
    CHECK(good.inGame());            // legitimate player unaffected
    CHECK(h.sv.humanCount() == 1);   // attacker never became a player
    enet_host_destroy(evil);
    netShutdown();
    good.disconnect();
    h.sv.stop();
}

TEST(net_server_browser_query) {
    Harness h;
    std::string err;
    ServerConfig cfg = testConfig(37975);
    cfg.name = "BROWSER TEST NODE";
    cfg.bots = 2;
    CHECK(h.sv.start(cfg, err));
    ServerBrowser br;
    CHECK(br.open());
    br.refresh({"127.0.0.1:37975"}, 37975, 1);
    h.pump(1.5, [&] {
        br.update();
        for (auto& e : br.entries())
            if (e.responded) return true;
        return false;
    });
    bool found = false;
    for (auto& e : br.entries()) {
        if (e.responded && e.info.name == "BROWSER TEST NODE") {
            found = true;
            CHECK(e.info.bots == 2);
            CHECK(e.info.maxPlayers == 4);
            CHECK(e.pingMs >= 0);
        }
    }
    CHECK(found);
    h.sv.stop();
}

TEST(net_duplicate_names_are_made_unique) {
    Harness h;
    std::string err;
    CHECK(h.sv.start(testConfig(37985), err));
    ClientSession a, b;
    h.clients = {&a, &b};
    h.inputs.resize(2);
    CHECK(a.connect("127.0.0.1", 37985, "TWIN", err));
    CHECK(b.connect("127.0.0.1", 37985, "TWIN", err));
    h.pump(3.0, [&] { return a.inGame() && b.inGame() && a.scores().entries.size() >= 2; });
    CHECK(a.inGame() && b.inGame());
    std::string na = a.playerName(a.clientId()), nb = a.playerName(b.clientId());
    CHECK(na != nb);
    CHECK(na == "TWIN" || nb == "TWIN");
    CHECK(na == "TWIN(2)" || nb == "TWIN(2)");
    a.disconnect();
    b.disconnect();
    h.sv.stop();
}

TEST(net_headshot_reported_identically_to_every_client) {
    Harness h;
    std::string err;
    CHECK(h.sv.start(testConfig(37986), err));
    ClientSession a, b;
    CHECK(a.connect("127.0.0.1", 37986, "SHOOTER", err));
    CHECK(b.connect("127.0.0.1", 37986, "TARGET", err));
    h.clients = {&a, &b};
    h.inputs.resize(2);
    h.pump(4.0, [&] { return a.inGame() && b.inGame(); });
    CHECK(a.inGame() && b.inGame());
    if (!a.inGame() || !b.inGame()) return;
    GameWorld& w = *h.sv.world();
    h.pump(6.0, [&] { return w.matchState() == MatchState::Live; });
    Player &pa = w.players()[a.clientId()], &pb = w.players()[b.clientId()];
    pa.hasWeapon[WP_SNIPER] = true;
    pa.ammo[WP_SNIPER] = 5;
    pa.pm = pb.pm = PlayerMove{};
    pa.pm.origin = {-420, 0.5f, 250};
    pb.pm.origin = {-420, 0.5f, -250};
    pa.history.clear();
    pb.history.clear();
    pb.spawnProtectMs = 0;
    CHECK(pb.health == 100 && pb.armor == 0);
    Vec3 d = pb.pm.origin + Vec3{0, 52, 0} - pa.eye();
    h.inputs[0].yaw = std::atan2(d.z, d.x) * kRad2Deg;
    h.inputs[0].pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) * kRad2Deg;
    h.inputs[0].weapon = WP_SNIPER;
    h.inputs[0].buttons = BTN_AIM;
    h.pump(0.6);
    a.takeEvents();
    b.takeEvents();
    h.inputs[0].buttons = BTN_AIM | BTN_ATTACK;
    h.pump(1.0, [&] { return !pb.alive; });
    h.inputs[0].buttons = 0;
    CHECK(!pb.alive);
    h.pump(0.3);
    const int expected = (int)std::lround(weaponDef(WP_SNIPER).damage * weaponDef(WP_SNIPER).headMul);
    for (ClientSession* c : {&a, &b}) {
        int shots = 0, hits = 0, kills = 0;
        for (const GameEvent& e : c->takeEvents()) {
            bool head = e.flags & EVF_HEADSHOT;
            if (e.type == EventType::Shot && e.b == SHOT_PLAYER && head) ++shots;
            if (e.type == EventType::Hit && e.a == a.clientId() && e.b == b.clientId() && head && e.c == expected) ++hits;
            if (e.type == EventType::Kill && e.a == a.clientId() && e.b == b.clientId() && head && e.c == WP_SNIPER) ++kills;
        }
        CHECK(shots == 1);
        CHECK(hits == 1);
        CHECK(kills == 1);
    }
    a.disconnect();
    b.disconnect();
    h.sv.stop();
}

TEST(net_older_protocol_is_rejected) {
    Harness h;
    std::string err;
    CHECK(h.sv.start(testConfig(37987), err));
    netInit();
    ENetHost* old = enet_host_create(nullptr, 1, kNumChannels, 0, 0);
    ENetAddress addr;
    enet_address_set_host_ip(&addr, "127.0.0.1");
    addr.port = 37987;
    enet_host_connect(old, &addr, kNumChannels, 0);
    bool rejected = false, welcomed = false;
    h.pump(4.0, [&] {
        ENetEvent ev;
        while (enet_host_service(old, &ev, 0) > 0) {
            if (ev.type == ENET_EVENT_TYPE_CONNECT) {
                HelloMsg hello;
                hello.protocol = kProtocolVersion - 1;
                hello.name = "OLD";
                ByteWriter w;
                writeHello(w, hello);
                sendPacket(ev.peer, kChannelReliable, w, true);
            } else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
                rejected |= ev.packet->data[0] == (uint8_t)MsgType::S_Reject;
                welcomed |= ev.packet->data[0] == (uint8_t)MsgType::S_Welcome;
                enet_packet_destroy(ev.packet);
            }
        }
        return rejected || welcomed;
    });
    CHECK(rejected);
    CHECK(!welcomed);
    enet_host_destroy(old);
    netShutdown();
    h.sv.stop();
}
