#include "networking/protocol.h"

#include <cctype>

namespace da {

namespace {
constexpr float kVelScale = 8.0f;  // velocity quantization (1/8 unit/s)
constexpr int kMaxEventsPerMsg = 64;
constexpr int kMaxProjectiles = 128;

void writeType(ByteWriter& w, MsgType t) { w.u8((uint8_t)t); }
}  // namespace

std::string sanitizeName(const std::string& in) {
    std::string out;
    for (char c : in) {
        if (c >= 32 && c < 127 && c != '"' && c != '\\') out += c;
        if (out.size() >= (size_t)kMaxNameLen) break;
    }
    size_t a = out.find_first_not_of(' ');
    if (a == std::string::npos) return "SUBJECT";
    out = out.substr(a);
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out.empty() ? "SUBJECT" : out;
}

std::string sanitizeChat(const std::string& in) {
    std::string out;
    for (char c : in) {
        if (c >= 32 && c < 127) out += c;
        if (out.size() >= 120) break;
    }
    return out;
}

// ---------------------------------------------------------------- hello / welcome / reject
void writeHello(ByteWriter& w, const HelloMsg& m) {
    writeType(w, MsgType::C_Hello);
    w.u32(kHelloMagic);
    w.u16(m.protocol);
    w.str(m.name, kMaxNameLen);
    w.u64(m.reconnectToken);
}

std::optional<HelloMsg> readHello(ByteReader& r) {
    HelloMsg m;
    if (r.u32() != kHelloMagic) return std::nullopt;
    m.protocol = r.u16();
    m.name = r.str(64);
    m.reconnectToken = r.u64();
    if (r.fail() || !r.atEnd()) return std::nullopt;
    return m;
}

void writeWelcome(ByteWriter& w, const WelcomeMsg& m) {
    writeType(w, MsgType::S_Welcome);
    w.u8(m.clientId);
    w.u64(m.token);
    w.str(m.serverName, 48);
    w.str(m.mapFile, 64);
    w.u16(m.timeLimitSec);
    w.u16(m.fragLimit);
    w.u8((m.autoHop ? 1 : 0) | (m.allowRestart ? 2 : 0) | (m.restored ? 4 : 0));
    w.u32(m.serverTimeMs);
}

std::optional<WelcomeMsg> readWelcome(ByteReader& r) {
    WelcomeMsg m;
    m.clientId = r.u8();
    m.token = r.u64();
    m.serverName = r.str(48);
    m.mapFile = r.str(64);
    m.timeLimitSec = r.u16();
    m.fragLimit = r.u16();
    uint8_t f = r.u8();
    m.autoHop = f & 1;
    m.allowRestart = f & 2;
    m.restored = f & 4;
    m.serverTimeMs = r.u32();
    if (r.fail() || !r.atEnd() || m.clientId >= kMaxPlayers) return std::nullopt;
    return m;
}

void writeReject(ByteWriter& w, const std::string& reason) {
    writeType(w, MsgType::S_Reject);
    w.str(reason, 200);
}

std::optional<std::string> readReject(ByteReader& r) {
    std::string s = r.str(200);
    if (r.fail()) return std::nullopt;
    return s;
}

// ---------------------------------------------------------------- input
void writeInput(ByteWriter& w, const std::vector<UserCmd>& cmds) {
    writeType(w, MsgType::C_Input);
    size_t n = std::min<size_t>(cmds.size(), kMaxCmdsPerPacket);
    w.u8((uint8_t)n);
    // newest last
    for (size_t i = cmds.size() - n; i < cmds.size(); ++i) {
        const UserCmd& c = cmds[i];
        w.u32(c.seq);
        w.f32(c.yaw);
        w.f32(c.pitch);
        w.i8(c.forward);
        w.i8(c.right);
        w.u8(c.buttons);
        w.u8(c.weapon);
        w.u32(c.viewTimeMs);
    }
}

std::optional<std::vector<UserCmd>> readInput(ByteReader& r) {
    int n = r.u8();
    if (n < 1 || n > kMaxCmdsPerPacket) return std::nullopt;
    std::vector<UserCmd> cmds((size_t)n);
    for (auto& c : cmds) {
        c.seq = r.u32();
        c.yaw = r.f32();
        c.pitch = r.f32();
        c.forward = r.i8();
        c.right = r.i8();
        c.buttons = r.u8();
        c.weapon = r.u8();
        c.viewTimeMs = r.u32();
        if (r.fail()) return std::nullopt;
        if (std::fabs(c.yaw) > 100000.0f || std::fabs(c.pitch) > 1000.0f) return std::nullopt;
        if (c.weapon >= WP_COUNT) return std::nullopt;
        c.buttons &= (BTN_JUMP | BTN_ATTACK | BTN_CROUCH | BTN_USE | BTN_AIM);
    }
    if (!r.atEnd()) return std::nullopt;
    for (size_t i = 1; i < cmds.size(); ++i)
        if (cmds[i].seq <= cmds[i - 1].seq) return std::nullopt;  // must be strictly increasing
    return cmds;
}

// ---------------------------------------------------------------- snapshot
void writeSnapshot(ByteWriter& w, const SnapshotMsg& m) {
    writeType(w, MsgType::S_Snapshot);
    w.u32(m.tick);
    w.u32(m.serverTimeMs);
    w.u32(m.ackCmdSeq);
    w.u8((uint8_t)m.matchState);
    w.i32(m.timeLeftMs);
    // self
    w.vec3(m.selfPm.origin);
    w.vec3(m.selfPm.velocity);
    w.u8(m.selfPm.flags);
    w.u8(m.selfPm.padCooldown);
    w.f32(m.selfYaw);
    w.i16(m.health);
    w.i16(m.armor);
    w.u8(m.weapon);
    w.u8(m.weaponMask);
    for (int i = 0; i < WP_COUNT; ++i) w.u16(m.ammo[i]);
    w.u8(m.selfAlive);
    w.u8(m.selfSpawnCount);
    w.u16(m.respawnMs);
    // players
    w.u8((uint8_t)m.players.size());
    for (const NetPlayer& p : m.players) {
        w.u8(p.id);
        w.u8(p.flags);
        w.u8(p.weapon);
        w.u8(p.spawnCount);
        w.vec3(p.origin);
        w.vec3q(p.velocity, kVelScale);
        w.angle16(p.yaw);
        w.i16((int16_t)std::lround(clampf(p.pitch, -90, 90) * 100.0f));
    }
    size_t np = std::min<size_t>(m.projectiles.size(), kMaxProjectiles);
    w.u8((uint8_t)np);
    for (size_t i = 0; i < np; ++i) {
        const NetProjectile& p = m.projectiles[i];
        w.u16(p.id);
        w.u8(p.owner);
        w.vec3(p.pos);
        w.vec3q(p.vel, kVelScale);
    }
    w.u64(m.itemMask);
}

std::optional<SnapshotMsg> readSnapshot(ByteReader& r) {
    SnapshotMsg m;
    m.tick = r.u32();
    m.serverTimeMs = r.u32();
    m.ackCmdSeq = r.u32();
    uint8_t ms = r.u8();
    if (ms > 2) return std::nullopt;
    m.matchState = (MatchState)ms;
    m.timeLeftMs = r.i32();
    m.selfPm.origin = r.vec3();
    m.selfPm.velocity = r.vec3();
    m.selfPm.flags = r.u8();
    m.selfPm.padCooldown = r.u8();
    m.selfYaw = r.f32();
    m.health = r.i16();
    m.armor = r.i16();
    m.weapon = r.u8();
    m.weaponMask = r.u8();
    for (int i = 0; i < WP_COUNT; ++i) m.ammo[i] = r.u16();
    m.selfAlive = r.u8();
    m.selfSpawnCount = r.u8();
    m.respawnMs = r.u16();
    if (m.weapon >= WP_COUNT) return std::nullopt;
    int n = r.u8();
    if (n > kMaxPlayers) return std::nullopt;
    m.players.resize((size_t)n);
    for (NetPlayer& p : m.players) {
        p.id = r.u8();
        p.flags = r.u8();
        p.weapon = r.u8();
        p.spawnCount = r.u8();
        p.origin = r.vec3();
        p.velocity = r.vec3q(kVelScale);
        p.yaw = r.angle16();
        p.pitch = r.i16() / 100.0f;
        if (p.id >= kMaxPlayers || p.weapon >= WP_COUNT) return std::nullopt;
    }
    int np = r.u8();
    if (np > kMaxProjectiles) return std::nullopt;
    m.projectiles.resize((size_t)np);
    for (NetProjectile& p : m.projectiles) {
        p.id = r.u16();
        p.owner = r.u8();
        p.pos = r.vec3();
        p.vel = r.vec3q(kVelScale);
    }
    m.itemMask = r.u64();
    if (r.fail() || !r.atEnd()) return std::nullopt;
    return m;
}

// ---------------------------------------------------------------- events
void writeEvents(ByteWriter& w, const std::vector<GameEvent>& ev) {
    writeType(w, MsgType::S_Events);
    size_t n = std::min<size_t>(ev.size(), kMaxEventsPerMsg);
    w.u8((uint8_t)n);
    for (size_t i = 0; i < n; ++i) {
        const GameEvent& e = ev[i];
        w.u8((uint8_t)e.type);
        w.u8(e.a);
        w.u8(e.b);
        w.i16(e.c);
        w.vec3(e.p0);
        w.u8(e.flags);
        if (e.type == EventType::Shot) w.vec3(e.p1);
    }
}

std::optional<std::vector<GameEvent>> readEvents(ByteReader& r) {
    int n = r.u8();
    if (n > kMaxEventsPerMsg) return std::nullopt;
    std::vector<GameEvent> ev((size_t)n);
    for (GameEvent& e : ev) {
        uint8_t t = r.u8();
        if (t > (uint8_t)EventType::Countdown) return std::nullopt;
        e.type = (EventType)t;
        e.a = r.u8();
        e.b = r.u8();
        e.c = r.i16();
        e.p0 = r.vec3();
        e.flags = r.u8();
        if (e.flags & ~EVF_HEADSHOT) return std::nullopt;
        if (e.type == EventType::Shot) e.p1 = r.vec3();
        if (r.fail()) return std::nullopt;
    }
    if (!r.atEnd()) return std::nullopt;
    return ev;
}

// ---------------------------------------------------------------- scores / chat / command
void writeScores(ByteWriter& w, const ScoresMsg& m) {
    writeType(w, MsgType::S_Scores);
    w.u8((uint8_t)m.entries.size());
    for (const ScoreEntry& e : m.entries) {
        w.u8(e.id);
        w.str(e.name, kMaxNameLen);
        w.i16(e.frags);
        w.i16(e.deaths);
        w.u16(e.ping);
        w.u8(e.bot ? 1 : 0);
    }
}

std::optional<ScoresMsg> readScores(ByteReader& r) {
    ScoresMsg m;
    int n = r.u8();
    if (n > kMaxPlayers) return std::nullopt;
    m.entries.resize((size_t)n);
    for (ScoreEntry& e : m.entries) {
        e.id = r.u8();
        e.name = r.str(kMaxNameLen);
        e.frags = r.i16();
        e.deaths = r.i16();
        e.ping = r.u16();
        e.bot = r.u8() != 0;
        if (e.id >= kMaxPlayers) return std::nullopt;
    }
    if (r.fail() || !r.atEnd()) return std::nullopt;
    return m;
}

void writeChat(ByteWriter& w, uint8_t from, const std::string& text, bool fromServer) {
    writeType(w, fromServer ? MsgType::S_Chat : MsgType::C_Chat);
    if (fromServer) w.u8(from);
    w.str(text, 120);
}

std::optional<std::pair<uint8_t, std::string>> readChat(ByteReader& r) {
    // Server-side reader of C_Chat (no sender byte) is handled by passing from=255 convention:
    // callers decode S_Chat with this function, C_Chat via readReject-like string read.
    uint8_t from = r.u8();
    std::string s = r.str(120);
    if (r.fail() || !r.atEnd()) return std::nullopt;
    return std::make_pair(from, s);
}

void writeCommand(ByteWriter& w, ClientCommand c) {
    writeType(w, MsgType::C_Command);
    w.u8((uint8_t)c);
}

std::optional<ClientCommand> readCommand(ByteReader& r) {
    uint8_t c = r.u8();
    if (r.fail() || !r.atEnd() || c < 1 || c > 4) return std::nullopt;
    return (ClientCommand)c;
}

// ---------------------------------------------------------------- query
void writeQuery(ByteWriter& w, uint32_t nonce) {
    w.u32(kQueryMagic);
    w.u32(nonce);
}

bool readQuery(const uint8_t* d, size_t n, uint32_t& nonce) {
    ByteReader r(d, n);
    if (r.u32() != kQueryMagic) return false;
    nonce = r.u32();
    return r.ok() && r.atEnd();
}

void writeInfo(ByteWriter& w, uint32_t nonce, const ServerInfo& info) {
    w.u32(kInfoMagic);
    w.u32(nonce);
    w.u16(info.protocol);
    w.u16(info.port);
    w.str(info.name, 48);
    w.str(info.map, 64);
    w.u8(info.players);
    w.u8(info.maxPlayers);
    w.u8(info.bots);
    w.u8(info.matchState);
}

bool readInfo(const uint8_t* d, size_t n, uint32_t& nonce, ServerInfo& info) {
    ByteReader r(d, n);
    if (r.u32() != kInfoMagic) return false;
    nonce = r.u32();
    info.protocol = r.u16();
    info.port = r.u16();
    info.name = sanitizeChat(r.str(48));
    info.map = sanitizeChat(r.str(64));
    info.players = r.u8();
    info.maxPlayers = r.u8();
    info.bots = r.u8();
    info.matchState = r.u8();
    return r.ok() && r.atEnd();
}

}  // namespace da
