// DEAD AIR - player movement physics, shared by client prediction, the server and bots.
// Fixed-timestep, deterministic for identical inputs. Quake-lineage movement: ground friction and
// acceleration, strafe-jumping through air acceleration, CPM-style air control, auto bunny-hop,
// step climbing, ramp sliding and jump pads.
#pragma once

#include <cstdint>

#include "core/math.h"
#include "physics/collision.h"

namespace da {

constexpr float kTickRate = 60.0f;
constexpr float kTickDt = 1.0f / kTickRate;

enum Buttons : uint8_t {
    BTN_JUMP = 1 << 0,
    BTN_ATTACK = 1 << 1,
    BTN_CROUCH = 1 << 2,
    BTN_USE = 1 << 3,
    BTN_AIM = 1 << 4,  // optic raised (weapon accuracy only; no effect on movement)
};

// One tick of player input.
struct UserCmd {
    uint32_t seq = 0;          // client command sequence number
    float yaw = 0, pitch = 0;  // degrees
    int8_t forward = 0;        // -127..127
    int8_t right = 0;          // -127..127
    uint8_t buttons = 0;
    uint8_t weapon = 0;        // requested weapon slot
    uint32_t viewTimeMs = 0;   // client's interpolated server time (lag compensation)
};

enum PmFlags : uint8_t {
    PMF_ON_GROUND = 1 << 0,
    PMF_JUMP_HELD = 1 << 1,
    PMF_CROUCHED = 1 << 2,
    PMF_DEAD = 1 << 3,
    PMF_PAD_LAUNCH = 1 << 4,  // launched by a jump pad this airborne phase
};

struct PlayerMove {
    Vec3 origin;    // feet position
    Vec3 velocity;
    uint8_t flags = 0;
    uint8_t padCooldown = 0;  // ticks
};

struct MoveParams {
    float gravity = 800.0f;
    float maxSpeed = 320.0f;
    float crouchSpeed = 120.0f;
    float groundAccel = 12.0f;
    float friction = 6.0f;
    float stopSpeed = 100.0f;
    float airAccel = 1.2f;
    float airStopAccel = 2.5f;
    float strafeAccel = 70.0f;     // CPM-style strafe-only acceleration
    float strafeWishCap = 30.0f;
    float airControl = 150.0f;
    float jumpVelocity = 270.0f;
    float stepHeight = 18.0f;
    bool autoHop = true;           // holding jump re-jumps on landing
};

// Player hull (feet origin).
constexpr Vec3 kPlayerMins{-15, 0, -15};
constexpr Vec3 kPlayerMaxs{15, 56, 15};
constexpr Vec3 kPlayerCrouchMaxs{15, 38, 15};
constexpr float kEyeHeight = 48.0f;
constexpr float kCrouchEyeHeight = 30.0f;

struct PmoveEvents {
    bool jumped = false;
    bool landed = false;
    float landSpeed = 0;
    bool padLaunched = false;
    bool stepped = false;
};

// Advances the player one tick.
PmoveEvents pmove(PlayerMove& pm, const UserCmd& cmd, const CollisionWorld& world, const MoveParams& params);

inline Vec3 playerMaxs(const PlayerMove& pm) { return (pm.flags & PMF_CROUCHED) ? kPlayerCrouchMaxs : kPlayerMaxs; }
inline float playerEyeHeight(const PlayerMove& pm) {
    return (pm.flags & PMF_CROUCHED) ? kCrouchEyeHeight : kEyeHeight;
}

}  // namespace da
