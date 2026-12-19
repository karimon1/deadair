#include "bots/bot.h"

#include <algorithm>
#include <cmath>

namespace da {

const char* botName(int index) {
    static const char* names[] = {"DIAL TONE",   "MR. STANDBY", "NIGHT SHIFT", "GREEN ROOM",  "UNIT 7",
                                  "MS. HOLLOW",  "CABLE BOY",   "TEST CARD",   "SENIOR VP",   "DEPT OF NOISE",
                                  "THE INTERN",  "GERALD",      "STATIC MAN",  "CHANNEL 0",   "UPLINK",
                                  "BOOM OPERATOR"};
    return names[(unsigned)index % (sizeof(names) / sizeof(names[0]))];
}

namespace {
struct SkillParams {
    int reactionMs;
    float turnSpeed;   // degrees per tick
    float aimError;    // degrees
    float fov;         // degrees (half-angle)
    float leadSkill;   // 0..1 projectile leading accuracy
};

SkillParams skillParams(int s) {
    switch (s) {
        case 1: return {650, 4.0f, 9.0f, 55.0f, 0.2f};
        case 2: return {480, 6.0f, 6.0f, 65.0f, 0.45f};
        case 3: return {330, 9.0f, 3.8f, 75.0f, 0.7f};
        case 4: return {220, 13.0f, 2.2f, 85.0f, 0.85f};
        default: return {130, 20.0f, 1.0f, 95.0f, 1.0f};
    }
}

float approachAngle(float cur, float target, float maxStep) {
    float d = angleNormalize180(target - cur);
    d = clampf(d, -maxStep, maxStep);
    return angleNormalize180(cur + d);
}
}  // namespace

Bot::Bot(int playerId, int skill, uint64_t seed) : id_(playerId), skill_(std::clamp(skill, 1, 5)), rng_(seed) {}

int Bot::chooseWeapon(const Player& self, float dist) const {
    if (self.hasWeapon[WP_CUTTER] && self.ammo[WP_CUTTER] > 0 && dist < 260) return WP_CUTTER;
    if (self.hasWeapon[WP_STATIC_RIFLE] && self.ammo[WP_STATIC_RIFLE] > 0 && dist >= 260 && dist < 720) return WP_STATIC_RIFLE;
    if (self.hasWeapon[WP_SNIPER] && self.ammo[WP_SNIPER] > 0 && dist > 550) return WP_SNIPER;
    if (self.hasWeapon[WP_LAUNCHER] && self.ammo[WP_LAUNCHER] > 0 && dist > 140 && dist < 900) return WP_LAUNCHER;
    if (self.ammo[WP_NOISE] > 0) return WP_NOISE;
    if (self.hasWeapon[WP_SNIPER] && self.ammo[WP_SNIPER] > 0) return WP_SNIPER;
    if (self.hasWeapon[WP_LAUNCHER] && self.ammo[WP_LAUNCHER] > 0) return WP_LAUNCHER;
    return WP_NOISE;
}

void Bot::updateTarget(const GameWorld& world, const Player& self) {
    const SkillParams sp = skillParams(skill_);
    Vec3 eye = self.eye();
    Vec3 fwd = anglesToForward(self.yaw, 0);
    int best = -1;
    float bestScore = 1e9f;
    for (int j = 0; j < kMaxPlayers; ++j) {
        const Player& o = world.players()[j];
        if (j == id_ || !o.active || !o.alive) continue;
        Vec3 c = o.pm.origin + Vec3{0, 40, 0};
        Vec3 d = c - eye;
        float dist = length(d);
        if (dist > 3000) continue;
        Vec3 flat = normalize(Vec3{d.x, 0, d.z});
        float ang = std::acos(clampf(dot(flat, fwd), -1, 1)) * kRad2Deg;
        bool inFov = ang < sp.fov || dist < 200 || j == target_.id || o.firedThisTick;
        if (!inFov) continue;
        if (!world.visible(eye, c)) continue;
        float score = dist + ang * 6.0f - (j == target_.id ? 400.0f : 0.0f);
        if (score < bestScore) { bestScore = score; best = j; }
    }
    uint32_t now = world.timeMs();
    if (best >= 0) {
        if (best != target_.id) {
            target_.id = best;
            target_.seenSinceMs = now;
        }
        target_.lastSeenPos = world.players()[best].pm.origin;
        target_.lastSeenMs = now;
    } else if (target_.id >= 0) {
        const Player& o = world.players()[target_.id];
        if (!o.active || !o.alive || now - target_.lastSeenMs > 2500) target_.id = -1;
    }
}

void Bot::chooseGoal(const GameWorld& world, const NavGraph& nav, const Player& self) {
    // Score items by need; fall back to the last known enemy position or a random roam node.
    Vec3 pos = self.pm.origin;
    int bestNode = -1;
    float bestScore = -1e9f;
    const auto& items = world.items();
    for (size_t i = 0; i < items.size(); ++i) {
        const ItemState& it = items[i];
        if (!it.available) continue;
        float want = 0;
        switch (it.type) {
            case IT_HEALTH: want = self.health < 100 ? (110 - self.health) * 1.2f : 0; break;
            case IT_MEGA: want = self.health < 200 ? 140 : 0; break;
            case IT_ARMOR: want = self.armor < 150 ? 110 : 0; break;
            case IT_SHARD: want = self.armor < 100 ? 20 : 0; break;
            case IT_LAUNCHER: want = !self.hasWeapon[WP_LAUNCHER] ? 150 : (self.ammo[WP_LAUNCHER] < 10 ? 40 : 0); break;
            case IT_SNIPER: want = !self.hasWeapon[WP_SNIPER] ? 120 : (self.ammo[WP_SNIPER] < 6 ? 35 : 0); break;
            case IT_AMMO_LAUNCHER: want = self.hasWeapon[WP_LAUNCHER] && self.ammo[WP_LAUNCHER] < 15 ? 45 : 0; break;
            case IT_AMMO_SNIPER: want = self.hasWeapon[WP_SNIPER] && self.ammo[WP_SNIPER] < 10 ? 40 : 0; break;
            case IT_AMMO_NOISE: want = self.ammo[WP_NOISE] < 80 ? 30 : 0; break;
            case IT_STATIC_RIFLE: want = !self.hasWeapon[WP_STATIC_RIFLE] ? 135 : (self.ammo[WP_STATIC_RIFLE] < 45 ? 38 : 0); break;
            case IT_SHORTWAVE_CARBINE: want = !self.hasWeapon[WP_CUTTER] ? 140 : (self.ammo[WP_CUTTER] < 55 ? 40 : 0); break;
            case IT_AMMO_STATIC: want = self.hasWeapon[WP_STATIC_RIFLE] && self.ammo[WP_STATIC_RIFLE] < 100 ? 42 : 0; break;
            case IT_AMMO_SHORTWAVE: want = self.hasWeapon[WP_CUTTER] && self.ammo[WP_CUTTER] < 120 ? 42 : 0; break;
        }
        if (want <= 0) continue;
        float dist = length(it.pos - pos);
        float score = want - dist * 0.08f + rng_.range(0, 20);
        if (score > bestScore) {
            int node = nav.nearestNode(it.pos, 128.0f);
            if (node >= 0) { bestScore = score; bestNode = node; }
        }
    }
    if (target_.id >= 0 && world.timeMs() - target_.lastSeenMs < 2500 && self.health > 50) {
        int n = nav.nearestNode(target_.lastSeenPos, 160.0f);
        if (n >= 0 && bestScore < 60) bestNode = n;
    }
    if (bestNode < 0) bestNode = nav.randomNode(rng_.nextU32());
    int start = nav.nearestNode(pos, 200.0f);
    goalNode_ = bestNode;
    goalSetMs_ = world.timeMs();
    lastProgressMs_ = world.timeMs();
    bestGoalDist_ = 1e9f;
    path_ = nav.findPath(start, bestNode);
    pathIdx_ = 0;
    if (path_.empty()) goalNode_ = -1;
}

Vec3 Bot::followPath(const GameWorld& world, const NavGraph& nav, const Player& self, bool& wantJump) {
    uint32_t now = world.timeMs();
    if (goalNode_ < 0 || pathIdx_ >= path_.size() || now - goalSetMs_ > 15000) chooseGoal(world, nav, self);
    if (path_.empty()) return {};
    const auto& nodes = nav.nodes();
    Vec3 pos = self.pm.origin;
    // advance along the path
    while (pathIdx_ < path_.size()) {
        Vec3 d = nodes[path_[pathIdx_]].pos - pos;
        float h = std::sqrt(d.x * d.x + d.z * d.z);
        if (h < 28.0f && std::fabs(d.y) < 50.0f) ++pathIdx_;
        else break;
    }
    if (pathIdx_ >= path_.size()) {
        goalNode_ = -1;
        return {};
    }
    // stuck detection
    float gd = length(nodes[path_.back()].pos - pos);
    if (gd < bestGoalDist_ - 16.0f) {
        bestGoalDist_ = gd;
        lastProgressMs_ = now;
    } else if (now - lastProgressMs_ > 2000) {
        wantJump = true;
        goalNode_ = -1;  // replan next tick
    }
    int cur = path_[pathIdx_];
    if (pathIdx_ > 0) {
        int prev = path_[pathIdx_ - 1];
        for (const NavLink& l : nodes[prev].links)
            if (l.to == cur && l.type == LinkType::Jump) wantJump = true;
    }
    Vec3 d = nodes[cur].pos - pos;
    d.y = 0;
    return normalize(d);
}

UserCmd Bot::think(const GameWorld& world, const NavGraph& nav) {
    const Player& self = world.players()[id_];
    UserCmd cmd;
    cmd.seq = ++seq_;
    cmd.viewTimeMs = world.timeMs();
    cmd.weapon = self.weapon;
    uint32_t now = world.timeMs();
    const SkillParams sp = skillParams(skill_);

    if (self.spawnCount != lastSpawnCount_) {
        lastSpawnCount_ = self.spawnCount;
        aimYaw_ = self.yaw;
        aimPitch_ = 0;
        goalNode_ = -1;
        target_ = Target{};
    }
    if (!self.alive) {
        // press attack to respawn after the delay
        cmd.yaw = aimYaw_;
        if (self.respawnMs > kRespawnDelayMs + 300 && (now / 100) % 2 == 0) cmd.buttons = BTN_ATTACK;
        return cmd;
    }
    if (nav.empty()) {
        cmd.yaw = aimYaw_;
        return cmd;
    }

    updateTarget(world, self);
    bool wantJump = false;
    Vec3 moveDir = followPath(world, nav, self, wantJump);

    float desiredYaw = aimYaw_, desiredPitch = 0;
    bool engage = false;
    float targetDist = 0;
    if (target_.id >= 0 && now - target_.lastSeenMs < 200) {
        const Player& t = world.players()[target_.id];
        Vec3 eye = self.eye();
        targetDist = length(t.pm.origin - self.pm.origin);
        int w = chooseWeapon(self, targetDist);
        cmd.weapon = (uint8_t)w;
        Vec3 aimPoint = t.pm.origin + Vec3{0, 36, 0};
        if (w == WP_LAUNCHER) {
            // lead the target and aim at the feet for splash
            float tt = length(aimPoint - eye) / kRocketSpeed;
            Vec3 vel = t.pm.velocity;
            if (t.pm.flags & PMF_ON_GROUND) vel.y = 0;
            aimPoint = t.pm.origin + vel * (tt * sp.leadSkill) + Vec3{0, 8, 0};
        }
        Vec3 d = aimPoint - eye;
        desiredYaw = std::atan2(d.z, d.x) * kRad2Deg;
        desiredPitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) * kRad2Deg;
        engage = now - target_.seenSinceMs >= (uint32_t)sp.reactionMs;

        // combat movement: strafe around the target, keep weapon-appropriate distance
        if (now >= nextStrafeFlipMs_) {
            strafeDir_ = rng_.uniform() < 0.5f ? -1 : 1;
            nextStrafeFlipMs_ = now + (uint32_t)rng_.range(400, 1400);
        }
        Vec3 toT = normalize(Vec3{d.x, 0, d.z});
        Vec3 side = Vec3{-toT.z, 0, toT.x} * (float)strafeDir_;
        float pref = w == WP_SNIPER ? 700 : (w == WP_LAUNCHER ? 350 : (w == WP_STATIC_RIFLE ? 470 : 220));
        Vec3 radial = toT * (targetDist > pref + 100 ? 1.0f : (targetDist < pref - 100 ? -1.0f : 0.0f));
        Vec3 combat = normalize(side + radial);
        // blend with path direction so bots still collect items mid-fight
        moveDir = lengthSq(moveDir) > 0 ? normalize(combat * 0.7f + moveDir * 0.3f) : combat;
        if (skill_ >= 3 && now >= nextJumpMs_) {
            wantJump = true;
            nextJumpMs_ = now + (uint32_t)rng_.range(700, 2200) / (uint32_t)(skill_ - 1);
        }
    } else {
        // look where we're going
        if (lengthSq(moveDir) > 0) desiredYaw = std::atan2(moveDir.z, moveDir.x) * kRad2Deg;
        desiredPitch = 0;
        cmd.weapon = (uint8_t)chooseWeapon(self, 400);
        // skilled bots bunny-hop on open routes
        if (skill_ >= 4 && (self.pm.flags & PMF_ON_GROUND) && length(self.pm.velocity) > 250) wantJump = true;
    }

    // aim error wanders slowly; it shrinks with skill
    if (now >= nextAimErrMs_) {
        aimErrYaw_ = rng_.range(-sp.aimError, sp.aimError);
        aimErrPitch_ = rng_.range(-sp.aimError, sp.aimError) * 0.6f;
        nextAimErrMs_ = now + (uint32_t)rng_.range(250, 600);
    }
    aimYaw_ = approachAngle(aimYaw_, desiredYaw + (engage ? aimErrYaw_ : 0), sp.turnSpeed);
    aimPitch_ = clampf(approachAngle(aimPitch_, desiredPitch + (engage ? aimErrPitch_ : 0), sp.turnSpeed), -85, 85);
    cmd.yaw = aimYaw_;
    cmd.pitch = aimPitch_;

    // raise the optic early enough that it has settled before the first shot
    if (target_.id >= 0 && targetDist > 350 && weaponHasOptic(cmd.weapon)) cmd.buttons |= BTN_AIM;

    if (engage) {
        float err = std::fabs(angleNormalize180(desiredYaw - aimYaw_)) + std::fabs(desiredPitch - aimPitch_);
        float tol = cmd.weapon == WP_SNIPER ? 1.5f : (cmd.weapon == WP_LAUNCHER ? 6.0f : ((cmd.weapon == WP_STATIC_RIFLE || cmd.weapon == WP_CUTTER) ? 5.0f : 8.0f));
        if (err < tol + sp.aimError) cmd.buttons |= BTN_ATTACK;
        // don't mortar point blank
        if (cmd.weapon == WP_LAUNCHER && targetDist < 110) cmd.buttons &= ~BTN_ATTACK;
    }

    // convert world move direction into forward/right relative to the view yaw
    if (lengthSq(moveDir) > 0) {
        Vec3 fwd = anglesToForward(cmd.yaw, 0), right = yawToRight(cmd.yaw);
        float f = dot(moveDir, fwd), r = dot(moveDir, right);
        float m = std::max(std::fabs(f), std::fabs(r));
        if (m > 0) { f /= m; r /= m; }
        cmd.forward = (int8_t)std::lround(clampf(f, -1, 1) * 127);
        cmd.right = (int8_t)std::lround(clampf(r, -1, 1) * 127);
    }
    if (wantJump) cmd.buttons |= BTN_JUMP;
    return cmd;
}

}  // namespace da
