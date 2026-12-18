// DEAD AIR - network protocol: message types and their (de)serialization.
// Transport: ENet over UDP. Channel 0 = reliable ordered (control, events, scores, chat).
// Channel 1 = unreliable sequenced (input commands upstream, snapshots downstream).
// See NETWORKING.md for the full description.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "gameplay/game_types.h"
#include "gameplay/game_world.h"
#include "networking/net_buffer.h"
#include "physics/pmove.h"

namespace da {

constexpr uint32_t kHelloMagic = 0x52494144;  // "DAIR"
constexpr int kChannelReliable = 0;
constexpr int kChannelUnreliable = 1;
constexpr int kNumChannels = 2;
constexpr size_t kMaxClientPacket = 2048;      // larger client packets are rejected
constexpr int kMaxCmdsPerPacket = 8;

enum class MsgType : uint8_t {
    // client -> server
    C_Hello = 1,
    C_Input = 2,
    C_Chat = 3,
    C_Command = 4,
    // server -> client
    S_Welcome = 64,
    S_Reject = 65,
    S_Snapshot = 66,
    S_Events = 67,
    S_Scores = 68,
    S_Chat = 69,
};

enum class ClientCommand : uint8_t { Restart = 1, Suicide = 2, Pause = 3, Unpause = 4 };

// ---------------------------------------------------------------- messages
struct HelloMsg {
    uint16_t protocol = kProtocolVersion;
    std::string name;
    uint64_t reconnectToken = 0;
};

struct WelcomeMsg {
    uint8_t clientId = 0;
    uint64_t token = 0;
    std::string serverName;
    std::string mapFile;
    uint16_t timeLimitSec = 0;
    uint16_t fragLimit = 0;
    bool autoHop = true;
    bool allowRestart = false;
    bool restored = false;  // reconnect restored previous score
    uint32_t serverTimeMs = 0;
};

enum NetPlayerFlags : uint8_t {
    NPF_ALIVE = 1 << 0,
    NPF_CROUCH = 1 << 1,
    NPF_GROUND = 1 << 2,
    NPF_FIRING = 1 << 3,
    NPF_PROTECTED = 1 << 4,
    NPF_BOT = 1 << 5,
};

struct NetPlayer {
    uint8_t id = 0;
    uint8_t flags = 0;
    uint8_t weapon = 0;
    uint8_t spawnCount = 0;
    Vec3 origin;
    Vec3 velocity;
    float yaw = 0, pitch = 0;
};

struct NetProjectile {
    uint16_t id = 0;
    uint8_t owner = 0;
    Vec3 pos, vel;
};

struct SnapshotMsg {
    uint32_t tick = 0;
    uint32_t serverTimeMs = 0;
    uint32_t ackCmdSeq = 0;
    MatchState matchState = MatchState::Warmup;
    int32_t timeLeftMs = 0;
    // receiving client's own full state (for prediction / reconciliation)
    PlayerMove selfPm;
    float selfYaw = 0;
    int16_t health = 0, armor = 0;
    uint8_t weapon = 0;
    uint8_t weaponMask = 0;
    uint16_t ammo[WP_COUNT] = {0, 0, 0};
    uint8_t selfAlive = 0;
    uint8_t selfSpawnCount = 0;
    uint16_t respawnMs = 0;
    std::vector<NetPlayer> players;   // all active players including self
    std::vector<NetProjectile> projectiles;
    uint64_t itemMask = 0;            // bit i = item i available
};

struct ScoreEntry {
    uint8_t id = 0;
    std::string name;
    int16_t frags = 0, deaths = 0;
    uint16_t ping = 0;
    bool bot = false;
};

struct ScoresMsg {
    std::vector<ScoreEntry> entries;
};

// ---------------------------------------------------------------- encode
void writeHello(ByteWriter& w, const HelloMsg& m);
void writeWelcome(ByteWriter& w, const WelcomeMsg& m);
void writeReject(ByteWriter& w, const std::string& reason);
void writeInput(ByteWriter& w, const std::vector<UserCmd>& cmds);
void writeSnapshot(ByteWriter& w, const SnapshotMsg& m);
void writeEvents(ByteWriter& w, const std::vector<GameEvent>& ev);
void writeScores(ByteWriter& w, const ScoresMsg& m);
void writeChat(ByteWriter& w, uint8_t from, const std::string& text, bool fromServer);
void writeCommand(ByteWriter& w, ClientCommand c);

// ---------------------------------------------------------------- decode
// All readers assume the leading MsgType byte was already consumed. Each returns nullopt on
// malformed input (truncated, out-of-range values, non-finite floats, trailing garbage).
std::optional<HelloMsg> readHello(ByteReader& r);
std::optional<WelcomeMsg> readWelcome(ByteReader& r);
std::optional<std::string> readReject(ByteReader& r);
std::optional<std::vector<UserCmd>> readInput(ByteReader& r);
std::optional<SnapshotMsg> readSnapshot(ByteReader& r);
std::optional<std::vector<GameEvent>> readEvents(ByteReader& r);
std::optional<ScoresMsg> readScores(ByteReader& r);
std::optional<std::pair<uint8_t, std::string>> readChat(ByteReader& r);
std::optional<ClientCommand> readCommand(ByteReader& r);

// Player names: printable ASCII, trimmed, 1..kMaxNameLen chars.
std::string sanitizeName(const std::string& in);
std::string sanitizeChat(const std::string& in);

// ---------------------------------------------------------------- server info query
// Raw UDP datagrams handled on the game port (ENet intercept) - used by the server browser.
constexpr uint32_t kQueryMagic = 0x31514144;  // "DAQ1"
constexpr uint32_t kInfoMagic = 0x31524144;   // "DAR1"

struct ServerInfo {
    uint16_t protocol = kProtocolVersion;
    uint16_t port = 0;
    std::string name;
    std::string map;
    uint8_t players = 0;
    uint8_t maxPlayers = 0;
    uint8_t bots = 0;
    uint8_t matchState = 0;
};

void writeQuery(ByteWriter& w, uint32_t nonce);
bool readQuery(const uint8_t* d, size_t n, uint32_t& nonce);
void writeInfo(ByteWriter& w, uint32_t nonce, const ServerInfo& info);
bool readInfo(const uint8_t* d, size_t n, uint32_t& nonce, ServerInfo& info);

}  // namespace da
