// Protocol serialization and malformed-input rejection tests.
#include <cstring>
#include <chrono>
#include <filesystem>

#include "core/rng.h"
#include "networking/protocol.h"
#include "test_framework.h"

using namespace da;

namespace {
template <typename F>
auto decode(const ByteWriter& w, F f) {
    ByteReader r(w.data().data(), w.size());
    r.u8();  // type
    return f(r);
}

SnapshotMsg sampleSnapshot() {
    SnapshotMsg s;
    s.tick = 1234;
    s.serverTimeMs = 20567;
    s.ackCmdSeq = 999;
    s.matchState = MatchState::Live;
    s.timeLeftMs = 123456;
    s.selfPm.origin = {1.5f, 2.25f, -3.125f};
    s.selfPm.velocity = {320.0f, -12.5f, 0.0f};
    s.selfPm.flags = PMF_ON_GROUND | PMF_JUMP_HELD;
    s.selfYaw = 45.0f;
    s.health = 87;
    s.armor = 50;
    s.weapon = WP_SNIPER;
    s.weaponMask = 7;
    s.ammo[0] = 100; s.ammo[1] = 5; s.ammo[2] = 9;
    s.ammo[WP_STATIC_RIFLE] = 73; s.ammo[WP_CUTTER] = 91;
    s.selfAlive = 1;
    s.selfSpawnCount = 3;
    for (int i = 0; i < 5; ++i) {
        NetPlayer p;
        p.id = (uint8_t)i;
        p.flags = NPF_ALIVE | NPF_GROUND;
        p.weapon = (uint8_t)(i % 3);
        p.origin = {i * 10.0f, 0.0f, -i * 5.0f};
        p.velocity = {100.0f, 0.0f, -50.0f};
        p.yaw = i * 30.0f;
        p.pitch = -10.0f;
        s.players.push_back(p);
    }
    s.projectiles.push_back({7, 2, {1, 2, 3}, {900, 0, 0}});
    s.itemMask = 0xF0F0ull;
    return s;
}
}  // namespace

TEST(snapshot_roundtrip) {
    SnapshotMsg s = sampleSnapshot();
    ByteWriter w;
    writeSnapshot(w, s);
    auto d = decode(w, readSnapshot);
    CHECK(d.has_value());
    if (!d) return;
    CHECK(d->tick == s.tick && d->serverTimeMs == s.serverTimeMs && d->ackCmdSeq == s.ackCmdSeq);
    CHECK(d->selfPm.origin == s.selfPm.origin);
    CHECK(d->selfPm.velocity == s.selfPm.velocity);
    CHECK(d->players.size() == 5);
    CHECK_NEAR(d->players[3].yaw, 90.0, 0.01);
    CHECK_NEAR(d->players[2].velocity.z, -50.0, 0.2);
    CHECK(d->projectiles.size() == 1 && d->projectiles[0].id == 7);
    CHECK(d->itemMask == s.itemMask);
    CHECK(d->ammo[2] == 9 && d->ammo[WP_STATIC_RIFLE] == 73 && d->ammo[WP_CUTTER] == 91);
}

TEST(snapshot_truncations_rejected) {
    ByteWriter w;
    writeSnapshot(w, sampleSnapshot());
    for (size_t len = 1; len < w.size(); ++len) {
        ByteReader r(w.data().data(), len);
        r.u8();
        CHECK(!readSnapshot(r).has_value());
    }
}

TEST(snapshot_trailing_garbage_rejected) {
    ByteWriter w;
    writeSnapshot(w, sampleSnapshot());
    w.u8(0xAB);
    CHECK(!decode(w, readSnapshot).has_value());
}

TEST(input_roundtrip_and_validation) {
    std::vector<UserCmd> cmds;
    for (uint32_t i = 1; i <= 4; ++i) {
        UserCmd c;
        c.seq = 100 + i;
        c.yaw = 10.0f * i;
        c.pitch = -5.0f;
        c.forward = 127;
        c.right = -127;
        c.buttons = BTN_JUMP | BTN_ATTACK | BTN_AIM;
        c.weapon = WP_LAUNCHER;
        c.viewTimeMs = 5000 + i;
        cmds.push_back(c);
    }
    ByteWriter w;
    writeInput(w, cmds);
    auto d = decode(w, readInput);
    CHECK(d.has_value() && d->size() == 4);
    if (d) {
        CHECK((*d)[3].seq == 104);
        CHECK((*d)[0].right == -127);
        CHECK((*d)[2].weapon == WP_LAUNCHER);
        CHECK((*d)[2].buttons == (BTN_JUMP | BTN_ATTACK | BTN_AIM));
    }
    // non-increasing sequence numbers
    cmds[2].seq = cmds[1].seq;
    ByteWriter w2;
    writeInput(w2, cmds);
    CHECK(!decode(w2, readInput).has_value());
    // invalid weapon
    cmds[2].seq = 103;
    cmds[0].weapon = 9;
    ByteWriter w3;
    writeInput(w3, cmds);
    CHECK(!decode(w3, readInput).has_value());
}

TEST(nan_floats_rejected) {
    ByteWriter w;
    w.u8((uint8_t)MsgType::C_Input);
    w.u8(1);
    w.u32(1);
    w.f32(std::nanf(""));
    w.f32(0);
    w.i8(0); w.i8(0); w.u8(0); w.u8(0); w.u32(0);
    CHECK(!decode(w, readInput).has_value());
}

TEST(too_many_cmds_rejected) {
    ByteWriter w;
    w.u8((uint8_t)MsgType::C_Input);
    w.u8(200);
    CHECK(!decode(w, readInput).has_value());
}

TEST(hello_welcome_roundtrip) {
    HelloMsg h;
    h.name = "TESTER";
    h.reconnectToken = 0x1122334455667788ull;
    ByteWriter w;
    writeHello(w, h);
    auto d = decode(w, readHello);
    CHECK(d && d->name == "TESTER" && d->reconnectToken == h.reconnectToken && d->protocol == kProtocolVersion);

    WelcomeMsg wm;
    wm.clientId = 3;
    wm.token = 42;
    wm.serverName = "NODE";
    wm.mapFile = "sublevel9";
    wm.autoHop = true;
    wm.restored = true;
    ByteWriter w2;
    writeWelcome(w2, wm);
    auto d2 = decode(w2, readWelcome);
    CHECK(d2 && d2->clientId == 3 && d2->token == 42 && d2->mapFile == "sublevel9" && d2->restored);

    // bad magic
    ByteWriter w3;
    w3.u8((uint8_t)MsgType::C_Hello);
    w3.u32(0xDEADBEEF);
    CHECK(!decode(w3, readHello).has_value());
}

TEST(events_and_scores_roundtrip) {
    std::vector<GameEvent> ev = {{EventType::Shot, 1, 2, (int16_t)WP_STATIC_RIFLE, {1, 2, 3}, {4, 5, 6}},
                                 {EventType::Kill, 1, 2, (int16_t)WP_SNIPER, {0, 0, 0}, {}, EVF_HEADSHOT}};
    ByteWriter w;
    writeEvents(w, ev);
    auto d = decode(w, readEvents);
    CHECK(d && d->size() == 2 && (*d)[0].p1 == Vec3(4, 5, 6) && (*d)[0].c == WP_STATIC_RIFLE && (*d)[1].type == EventType::Kill);
    CHECK(d && (*d)[0].flags == 0 && (*d)[1].flags == EVF_HEADSHOT);
    ev[0].flags = 0x40;  // unknown flag bits are malformed
    ByteWriter bad;
    writeEvents(bad, ev);
    CHECK(!decode(bad, readEvents).has_value());

    ScoresMsg s;
    s.entries.push_back({2, "A", 5, 1, 33, false});
    s.entries.push_back({9, "BOT", -1, 3, 0, true});
    ByteWriter w2;
    writeScores(w2, s);
    auto d2 = decode(w2, readScores);
    CHECK(d2 && d2->entries.size() == 2 && d2->entries[1].frags == -1 && d2->entries[1].bot);
}

TEST(fuzz_decoders_never_crash) {
    Rng rng(77);
    int accepted = 0;
    for (int i = 0; i < 20000; ++i) {
        size_t n = (size_t)rng.rangeInt(0, 300);
        std::vector<uint8_t> buf(n);
        for (auto& b : buf) b = (uint8_t)rng.nextU32();
        ByteReader r1(buf.data(), n);
        accepted += readSnapshot(r1).has_value();
        ByteReader r2(buf.data(), n);
        accepted += readInput(r2).has_value();
        ByteReader r3(buf.data(), n);
        accepted += readEvents(r3).has_value();
        ByteReader r4(buf.data(), n);
        accepted += readScores(r4).has_value();
        ByteReader r5(buf.data(), n);
        accepted += readHello(r5).has_value();
        uint32_t nonce;
        ServerInfo info;
        accepted += readInfo(buf.data(), n, nonce, info);
    }
    CHECK(accepted < 400);  // random bytes should almost never parse
}

TEST(name_sanitization) {
    CHECK(sanitizeName("  hello  ") == "hello");
    CHECK(sanitizeName("") == "SUBJECT");
    CHECK(sanitizeName("\x01\x02\x7f") == "SUBJECT");
    CHECK(sanitizeName("abcdefghijklmnopqrstuvwxyz").size() == (size_t)kMaxNameLen);
    CHECK(sanitizeName("a\"b\\c") == "abc");
}

TEST(query_info_roundtrip) {
    ByteWriter q;
    writeQuery(q, 0xABCD);
    uint32_t nonce = 0;
    CHECK(readQuery(q.data().data(), q.size(), nonce) && nonce == 0xABCD);
    ServerInfo info;
    info.name = "LAN NODE";
    info.map = "SUBLEVEL";
    info.port = 27960;
    info.players = 3;
    info.maxPlayers = 8;
    ByteWriter w;
    writeInfo(w, 99, info);
    ServerInfo out;
    CHECK(readInfo(w.data().data(), w.size(), nonce, out) && nonce == 99 && out.name == "LAN NODE" && out.players == 3);
}

// ---------------------------------------------------------------- config parsing
#include "core/config.h"
#include "core/fs.h"

TEST(config_inline_comments_and_quotes) {
    da::Config c;
    c.parseText("sv_bind =              # empty = all interfaces\n"
                "sv_name = \"ROOM #9\"   ; quoted hash kept\n"
                "sv_port = 27961 # udp\n"
                "cl_name = A#B\n"
                "[audio]\nmaster = 0.5\n");
    CHECK(c.getString("sv_bind", "x") == "");
    CHECK(c.getString("sv_name") == "ROOM #9");
    CHECK(c.getInt("sv_port") == 27961);
    CHECK(c.getString("cl_name") == "A#B");
    CHECK_NEAR(c.getFloat("audio.master"), 0.5f, 1e-6f);
}

TEST(config_binding_comment_char_roundtrip) {
    auto path = std::filesystem::temp_directory_path() /
                ("deadair-bind-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".cfg");
    da::Config before;
    before.set("bind_semicolon", ";");
    CHECK(before.saveFile(path.string()));
    da::Config after;
    CHECK(after.loadFile(path.string()));
    CHECK(after.getString("bind_semicolon") == ";");
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

TEST(shipped_example_configs_parse) {
    da::Config s;
    CHECK(s.loadFile(da::fsDataPath("config/server.cfg")));
    CHECK(s.getInt("sv_port") == 27960);
    CHECK(s.getString("sv_bind", "x") == "");
    CHECK(s.getString("sv_map") == "sublevel9");
    da::Config c;
    CHECK(c.loadFile(da::fsDataPath("config/client.cfg")));
    CHECK(c.getString("r_resolution") == "1280x720");
    CHECK(c.getString("bind_crouch") == "Left Ctrl");
    CHECK_NEAR(c.getFloat("r_scale"), 0.5f, 1e-6f);
}
