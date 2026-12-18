// DEAD AIR - headless network client for automated multi-process multiplayer testing and
// load testing. Connects to a server, drives a scripted input pattern, and prints what it
// observes so independent processes can be compared.
//
// usage: deadair_headless --host=127.0.0.1 --port=27960 --name=BOT --seconds=6 --pattern=run|idle|circle
//        [--stop-after=3]   stop moving after N seconds (so final positions settle)
//        [--drop-at=2]      simulate a connection loss at N seconds (tests reconnection)
//        [--end-at=EPOCH]   finish at this absolute unix time (lets several processes report together)
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include "client/client_session.h"
#include "core/config.h"
#include "core/fs.h"
#include "core/log.h"

using namespace da;

int main(int argc, char** argv) {
    logSetTag("HL");
    fsInit(argv[0]);
    Config cfg;
    cfg.applyArgs(argc, argv);
    std::string host = cfg.getString("host", "127.0.0.1");
    uint16_t port = (uint16_t)cfg.getInt("port", kDefaultPort);
    std::string name = cfg.getString("name", "HEADLESS");
    double seconds = cfg.getFloat("seconds", 6.0f);
    double stopAfter = cfg.getFloat("stop-after", 1e9f);
    double dropAt = cfg.getFloat("drop-at", -1.0f);
    std::string pattern = cfg.getString("pattern", "idle");
    double endAt = std::atof(cfg.getString("end-at", "0").c_str());
    auto epochNow = [] {
        return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    };

    ClientSession s;
    std::string err;
    if (!s.connect(host, port, name, err)) {
        printf("RESULT FAIL connect %s\n", err.c_str());
        return 2;
    }
    using Clock = std::chrono::steady_clock;
    auto t0 = Clock::now(), last = t0;
    double gameTime = 0;
    bool dropped = false;
    int reconnects = 0;
    ConnState prev = s.state();
    InputSample in;
    while (true) {
        auto now = Clock::now();
        double dt = std::chrono::duration<double>(now - last).count();
        last = now;
        double t = std::chrono::duration<double>(now - t0).count();
        if (s.inGame()) gameTime += dt;
        if (t > seconds + 20) break;
        if (endAt > 0 ? epochNow() >= endAt : gameTime >= seconds) break;

        in = InputSample{};
        if (s.inGame() && gameTime < stopAfter) {
            if (pattern == "run") {
                in.yaw = (float)(std::fmod(gameTime, 4.0) < 2.0 ? 0 : 180);
                in.forward = 1;
                in.buttons = BTN_JUMP;
            } else if (pattern == "circle") {
                in.yaw = (float)(gameTime * 90.0);
                in.forward = 1;
            }
        }
        if (dropAt >= 0 && !dropped && gameTime >= dropAt) {
            s.simulateConnectionLoss();
            dropped = true;
        }
        s.update(dt, in);
        if (prev != ConnState::Connected && s.state() == ConnState::Connected && dropped) ++reconnects;
        prev = s.state();
        if (s.state() == ConnState::Rejected || (s.state() == ConnState::Disconnected && t > 1)) {
            printf("RESULT FAIL state %s\n", s.statusMessage().c_str());
            return 3;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    if (!s.inGame()) {
        printf("RESULT FAIL not in game (%s)\n", s.statusMessage().c_str());
        return 4;
    }
    // Let the final state settle on the wire for a moment with idle input.
    auto settleEnd = Clock::now() + std::chrono::milliseconds(600);
    while (Clock::now() < settleEnd) {
        auto now = Clock::now();
        double dt = std::chrono::duration<double>(now - last).count();
        last = now;
        s.update(dt, InputSample{});
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    const SnapshotMsg& snap = s.lastSnapshot();
    printf("SELF %d %.2f %.2f %.2f\n", s.clientId(), snap.selfPm.origin.x, snap.selfPm.origin.y, snap.selfPm.origin.z);
    for (const RemotePlayerView& r : s.remotePlayers())
        printf("SEEN %d %.2f %.2f %.2f %s\n", r.id, r.origin.x, r.origin.y, r.origin.z, s.playerName(r.id).c_str());
    for (const ScoreEntry& e : s.scores().entries) printf("SCORE %d %s %d %d\n", e.id, e.name.c_str(), e.frags, e.deaths);
    printf("STATS ping=%d in=%.0fB/s out=%.0fB/s snaps/s=%d reconnects=%d\n", s.pingMs(), s.bytesInPerSec(),
           s.bytesOutPerSec(), s.snapshotsPerSec(), reconnects);
    printf("RESULT OK\n");
    s.disconnect();
    return 0;
}
