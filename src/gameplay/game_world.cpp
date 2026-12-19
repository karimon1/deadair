#include "gameplay/game_world.h"

#include <algorithm>
#include <cmath>

#include "core/log.h"
#include "gameplay/hitbox.h"

namespace da {

namespace {
constexpr float kTickMs = 1000.0f / kTickRate;
constexpr int kHistoryMs = 1000;
constexpr int kMaxRewindMs = 300;

Vec3 closestPointOnBox(const Vec3& p, const Vec3& bmin, const Vec3& bmax) {
    return {clampf(p.x, bmin.x, bmax.x), clampf(p.y, bmin.y, bmax.y), clampf(p.z, bmin.z, bmax.z)};
}
}  // namespace

GameWorld::GameWorld(std::shared_ptr<MapData> map, uint64_t seed) : map_(std::move(map)), rng_(seed) {
    for (const MapItem& it : map_->items) items_.push_back({it.type, it.pos, true, 0});
}

void GameWorld::setRules(const MatchRules& r) {
    rules_ = r;
    moveParams_.autoHop = r.autoHop;
}

int GameWorld::playerCount(bool includeBots) const {
    int n = 0;
    for (const Player& p : players_)
        if (p.active && (includeBots || !p.isBot)) ++n;
    return n;
}

int GameWorld::matchTimeLeftMs() const {
    switch (matchState_) {
        case MatchState::Warmup: return std::max(0, kWarmupMs - stateMs_);
        case MatchState::Live: return std::max(0, rules_.timeLimitSec * 1000 - stateMs_);
        case MatchState::Intermission: return std::max(0, kIntermissionMs - stateMs_);
    }
    return 0;
}

int GameWorld::addPlayer(const std::string& name, bool bot, int botSkill) {
    for (int i = 0; i < kMaxPlayers; ++i) {
        Player& p = players_[i];
        if (p.active) continue;
        p = Player{};
        p.active = true;
        p.isBot = bot;
        p.name = name;
        p.botSkill = std::clamp(botSkill, 1, 5);
        spawnPlayer(i);
        scoreDirty_ = true;
        return i;
    }
    return -1;
}

void GameWorld::removePlayer(int id) {
    if (id < 0 || id >= kMaxPlayers) return;
    players_[id].active = false;
    players_[id].alive = false;
    // orphan projectiles keep flying but are credited to nobody
    for (Projectile& pr : projectiles_)
        if (pr.owner == id) pr.owner = 255;
    scoreDirty_ = true;
}

int GameWorld::pickSpawn(int id) {
    const auto& spawns = map_->spawns;
    std::vector<std::pair<float, int>> scored;
    for (int s = 0; s < (int)spawns.size(); ++s) {
        float best = 1e9f;
        bool blocked = false;
        for (int j = 0; j < kMaxPlayers; ++j) {
            const Player& o = players_[j];
            if (j == id || !o.active || !o.alive) continue;
            float d = length(o.pm.origin - spawns[s].pos);
            best = std::min(best, d);
            if (d < 64.0f) blocked = true;
        }
        if (!blocked) scored.push_back({best + rng_.range(0, 400), s});
    }
    if (scored.empty()) return rng_.rangeInt(0, (int)spawns.size() - 1);
    std::sort(scored.begin(), scored.end(), [](auto& a, auto& b) { return a.first > b.first; });
    int pickFrom = std::max(1, (int)scored.size() / 2);
    return scored[rng_.rangeInt(0, pickFrom - 1)].second;
}

void GameWorld::spawnPlayer(int id) {
    Player& p = players_[id];
    const MapSpawn& s = map_->spawns[pickSpawn(id)];
    p.pm = PlayerMove{};
    p.pm.origin = s.pos;
    p.yaw = s.yaw;
    p.pitch = 0;
    p.health = 100;
    p.armor = 0;
    p.alive = true;
    p.weapon = WP_NOISE;
    p.hasWeapon[WP_NOISE] = true;
    for (int w = 1; w < WP_COUNT; ++w) p.hasWeapon[w] = false;
    for (int w = 0; w < WP_COUNT; ++w) p.ammo[w] = weaponDef(w).startAmmo;
    p.weaponReadyMs = 300;
    p.autoSpread = 0;
    p.aimMs = 0;
    p.respawnMs = 0;
    p.spawnProtectMs = kSpawnProtectMs;
    p.lastAttacker = -1;
    p.spawnCount++;
    p.history.clear();
    emit({EventType::Respawn, (uint8_t)id, 0, 0, s.pos, {}});
}

void GameWorld::setState(MatchState s) {
    matchState_ = s;
    stateMs_ = 0;
    lastCountdown_ = -1;
    scoreDirty_ = true;
}

void GameWorld::restartMatch() {
    projectiles_.clear();
    for (ItemState& it : items_) { it.available = true; it.respawnMs = 0; }
    for (int i = 0; i < kMaxPlayers; ++i) {
        if (!players_[i].active) continue;
        players_[i].frags = players_[i].deaths = 0;
        spawnPlayer(i);
    }
    setState(MatchState::Warmup);
}

bool GameWorld::visible(const Vec3& a, const Vec3& b) const {
    return !map_->collision.traceRay(a, b, MASK_SHOT).hit();
}

void GameWorld::runPlayerCmd(int id, const UserCmd& cmdIn) {
    if (id < 0 || id >= kMaxPlayers || !players_[id].active) return;
    Player& p = players_[id];
    UserCmd cmd = cmdIn;
    if (!std::isfinite(cmd.yaw)) cmd.yaw = p.yaw;
    if (!std::isfinite(cmd.pitch)) cmd.pitch = p.pitch;
    cmd.yaw = angleNormalize180(cmd.yaw);
    cmd.pitch = clampf(cmd.pitch, -89.0f, 89.0f);
    cmd.forward = std::max<int8_t>(cmd.forward, -127);
    cmd.right = std::max<int8_t>(cmd.right, -127);
    p.lastCmdSeq = cmd.seq;

    if (matchState_ == MatchState::Intermission) {
        cmd.forward = cmd.right = 0;
        cmd.buttons = 0;
    }
    p.yaw = cmd.yaw;
    p.pitch = cmd.pitch;

    bool attackPressed = (cmd.buttons & BTN_ATTACK) && !(p.lastButtons & BTN_ATTACK);
    p.lastButtons = cmd.buttons;

    if (!p.alive) {
        p.pm.flags |= PMF_DEAD;
        UserCmd idle = cmd;
        idle.forward = idle.right = 0;
        idle.buttons = 0;
        pmove(p.pm, idle, map_->collision, moveParams_);
        if (attackPressed && p.respawnMs >= kRespawnDelayMs && matchState_ != MatchState::Intermission)
            spawnPlayer(id);
        return;
    }

    PmoveEvents ev = pmove(p.pm, cmd, map_->collision, moveParams_);
    if (ev.jumped) emit({EventType::Jump, (uint8_t)id, 0, 0, p.pm.origin, {}});
    if (ev.padLaunched) emit({EventType::JumpPad, (uint8_t)id, 0, 0, p.pm.origin, {}});

    // weapon switching
    // (an empty weapon is not re-selected while firing, or the out-of-ammo fallback below would be
    // undone by the client's still-old selection on the very next command)
    bool emptyWish = cmd.weapon < WP_COUNT && p.ammo[cmd.weapon] <= 0 && (cmd.buttons & BTN_ATTACK);
    if (cmd.weapon < WP_COUNT && cmd.weapon != p.weapon && p.hasWeapon[cmd.weapon] && !emptyWish) {
        p.weapon = cmd.weapon;
        p.aimMs = 0;
        p.weaponReadyMs = std::max(p.weaponReadyMs, 200.0f);
    }
    p.weaponReadyMs = std::max(-kTickMs, p.weaponReadyMs - kTickMs);
    p.autoSpread = std::max(0.0f, p.autoSpread - 0.00015f);
    p.aimMs = (cmd.buttons & BTN_AIM) && weaponHasOptic(p.weapon) ? std::min(kAimTimeMs, p.aimMs + kTickMs) : 0.0f;
    p.firedThisTick = false;
    if ((cmd.buttons & BTN_ATTACK) && p.weaponReadyMs <= 0 && matchState_ != MatchState::Intermission) {
        if (p.ammo[p.weapon] > 0) {
            fireWeapon(id, cmd);
        } else {
            // out of ammo: fall back to best weapon with ammo
            // Preserve the familiar fallback order: starter, precision rifle, mortar, then automatics.
            const int fallback[] = {WP_NOISE, WP_SNIPER, WP_LAUNCHER, WP_STATIC_RIFLE, WP_CUTTER};
            for (int w : fallback) if (p.hasWeapon[w] && p.ammo[w] > 0) { p.weapon = (uint8_t)w; p.aimMs = 0; break; }
            p.weaponReadyMs = 300;
        }
    }
    touchItems(id);
}

void GameWorld::fireWeapon(int id, const UserCmd& cmd) {
    Player& p = players_[id];
    const WeaponDef& def = weaponDef(p.weapon);
    p.ammo[p.weapon]--;
    p.weaponReadyMs += def.refireMs;
    p.firedThisTick = true;
    if (p.spawnProtectMs > 0) p.spawnProtectMs = 0;  // firing ends spawn protection
    Vec3 eye = p.eye();
    Vec3 dir = anglesToForward(p.yaw, p.pitch);
    if (p.weapon == WP_LAUNCHER) {
        Vec3 muzzle = eye + dir * 14.0f + yawToRight(p.yaw) * 6.0f - Vec3{0, 6, 0};
        TraceResult tr = map_->collision.traceRay(eye, muzzle, MASK_SHOT);
        Projectile pr;
        pr.id = nextProjectileId_++;
        if (nextProjectileId_ == 0) nextProjectileId_ = 1;
        pr.owner = (uint8_t)id;
        pr.pos = tr.hit() ? eye : muzzle;
        pr.vel = dir * kRocketSpeed;
        pr.lifeMs = 8000;
        projectiles_.push_back(pr);
        emit({EventType::RocketFire, (uint8_t)id, 0, 0, pr.pos, {}});
    } else {
        float spread = lerpf(def.spread, def.adsSpread, p.aimMs / kAimTimeMs);
        if (p.weapon == WP_STATIC_RIFLE || p.weapon == WP_CUTTER) {
            spread += p.autoSpread;
            p.autoSpread = std::min(0.018f, p.autoSpread + (p.weapon == WP_CUTTER ? 0.0030f : 0.0022f));
        }
        fireHitscan(id, p.weapon, eye, dir, cmd.viewTimeMs, spread);
    }
}

bool GameWorld::rewoundPosition(const Player& p, uint32_t t, Vec3& out, bool& crouched) const {
    out = p.pm.origin;
    crouched = (p.pm.flags & PMF_CROUCHED) != 0;
    if (p.history.empty()) return p.alive;
    if (t >= p.history.back().timeMs) return p.alive;
    for (size_t i = p.history.size(); i-- > 1;) {
        const PosHistory& b = p.history[i];
        const PosHistory& a = p.history[i - 1];
        if (a.timeMs <= t && t <= b.timeMs) {
            float f = b.timeMs == a.timeMs ? 0.0f : (float)(t - a.timeMs) / (float)(b.timeMs - a.timeMs);
            out = lerp(a.origin, b.origin, f);
            crouched = f < 0.5f ? a.crouched : b.crouched;
            return f < 0.5f ? a.alive : b.alive;
        }
    }
    out = p.history.front().origin;
    crouched = p.history.front().crouched;
    return p.history.front().alive;
}

void GameWorld::fireHitscan(int id, int weapon, const Vec3& start, const Vec3& dirIn, uint32_t viewTimeMs,
                            float spread) {
    const WeaponDef& def = weaponDef(weapon);
    Vec3 dir = dirIn;
    if (spread > 0) {
        Vec3 r = normalize(cross(dir, Vec3{0, 1, 0}));
        Vec3 u = cross(r, dir);
        float a = rng_.range(0, 2 * kPi), m = rng_.range(0, spread);
        dir = normalize(dir + r * (std::cos(a) * m) + u * (std::sin(a) * m));
    }
    Vec3 end = start + dir * def.range;
    TraceResult tr = map_->collision.traceRay(start, end, MASK_SHOT);
    float bestT = tr.fraction;
    int victim = -1;
    HitZone zone = HitZone::None;
    // lag compensation: test targets where the shooter saw them
    uint32_t t = viewTimeMs;
    if (t > timeMs_) t = timeMs_;  // a client clock running ahead sees the present, not the past
    if (t + kMaxRewindMs < timeMs_) t = timeMs_ - kMaxRewindMs;
    if (players_[id].isBot) t = timeMs_;
    Vec3 delta = end - start;
    for (int j = 0; j < kMaxPlayers; ++j) {
        const Player& o = players_[j];
        if (j == id || !o.active || !o.alive) continue;
        Vec3 org;
        bool crouched;
        if (!rewoundPosition(o, t, org, crouched)) continue;
        float hitT = 1.0f;
        HitZone z = tracePlayerHit(start, delta, org, crouched, hitT);
        if (z != HitZone::None && hitT < bestT) {
            bestT = hitT;
            victim = j;
            zone = z;
        }
    }
    Vec3 hitPos = start + delta * bestT;
    bool head = zone == HitZone::Head;
    uint8_t what = victim >= 0 ? SHOT_PLAYER : (bestT < 1.0f ? SHOT_WORLD : SHOT_MISS);
    emit({EventType::Shot, (uint8_t)id, what, (int16_t)weapon, start, hitPos, (uint8_t)(head ? EVF_HEADSHOT : 0)});
    if (victim >= 0) {
        int amount = (int)std::lround(def.damage * (head ? def.headMul : 1.0f));
        damage(victim, id, amount, dir, weapon == WP_SNIPER ? 2.0f : 1.0f, weapon, head);
    }
}

void GameWorld::damage(int victim, int attacker, int amount, const Vec3& dir, float knockScale, int weapon, bool head) {
    Player& v = players_[victim];
    if (!v.alive || matchState_ == MatchState::Intermission) return;
    if (v.spawnProtectMs > 0 && attacker != victim) return;
    // knockback uses the undamped amount so self mortar-jumps work
    Vec3 kick = dir * ((float)std::min(amount, 200) * knockScale);
    v.pm.velocity += kick;
    if (attacker == victim) amount = (int)(amount * kSelfDamageScale);
    int save = std::min(v.armor, (int)(amount * kArmorAbsorb));
    v.armor -= save;
    v.health -= amount - save;
    if (attacker >= 0) v.lastAttacker = attacker;
    if (attacker >= 0 && attacker != victim) emit({EventType::Hit, (uint8_t)attacker, (uint8_t)victim, (int16_t)amount, v.pm.origin, {}, (uint8_t)(head ? EVF_HEADSHOT : 0)});
    emit({EventType::Pain, (uint8_t)victim, 0, (int16_t)v.health, v.pm.origin, {}});
    if (v.health <= 0) killPlayer(victim, attacker, weapon, head);
}

void GameWorld::killPlayer(int id, int attacker, int weapon, bool head) {
    Player& v = players_[id];
    if (!v.alive) return;
    v.alive = false;
    v.health = std::min(v.health, 0);
    v.pm.flags |= PMF_DEAD;
    v.respawnMs = 0;
    v.deaths++;
    if (attacker >= 0 && attacker != id && attacker < kMaxPlayers && players_[attacker].active) {
        players_[attacker].frags++;
    } else {
        v.frags--;  // suicide / world
        attacker = attacker == id ? id : 255;
    }
    emit({EventType::Kill, (uint8_t)attacker, (uint8_t)id, (int16_t)weapon, v.pm.origin, {}, (uint8_t)(head ? EVF_HEADSHOT : 0)});
    scoreDirty_ = true;
    if (matchState_ == MatchState::Live && attacker < kMaxPlayers && players_[attacker].frags >= rules_.fragLimit &&
        rules_.fragLimit > 0) {
        emit({EventType::MatchEnd, (uint8_t)attacker, 0, 0, {}, {}});
        setState(MatchState::Intermission);
    }
}

void GameWorld::radiusDamage(const Vec3& pos, int attacker, int ignore, int maxDamage, float radius) {
    for (int j = 0; j < kMaxPlayers; ++j) {
        Player& o = players_[j];
        if (!o.active || !o.alive || j == ignore) continue;
        Vec3 bmin = o.pm.origin + kPlayerMins, bmax = o.pm.origin + playerMaxs(o.pm);
        Vec3 cp = closestPointOnBox(pos, bmin, bmax);
        float dist = length(cp - pos);
        if (dist >= radius) continue;
        Vec3 center = (bmin + bmax) * 0.5f;
        if (!visible(pos, center) && !visible(pos, cp + (pos - cp) * 0.1f)) continue;
        int dmg = (int)(maxDamage * (1.0f - dist / radius));
        if (dmg <= 0) continue;
        Vec3 dir = normalize(center - pos + Vec3{0, 24, 0});
        damage(j, attacker, dmg, dir, kRocketKnockback, WP_LAUNCHER);
    }
}

void GameWorld::touchItems(int id) {
    Player& p = players_[id];
    AABB box{p.pm.origin + kPlayerMins, p.pm.origin + playerMaxs(p.pm)};
    for (ItemState& it : items_) {
        if (!it.available) continue;
        AABB ib{it.pos - Vec3{16, 4, 16}, it.pos + Vec3{16, 36, 16}};
        if (!ib.overlaps(box)) continue;
        bool taken = false;
        switch (it.type) {
            case IT_HEALTH: if (p.health < 100) { p.health = std::min(100, p.health + 25); taken = true; } break;
            case IT_MEGA: if (p.health < 200) { p.health = std::min(200, p.health + 100); taken = true; } break;
            case IT_ARMOR: if (p.armor < 200) { p.armor = std::min(200, p.armor + 50); taken = true; } break;
            case IT_SHARD: if (p.armor < 200) { p.armor = std::min(200, p.armor + 5); taken = true; } break;
            case IT_LAUNCHER:
            case IT_SNIPER:
            case IT_STATIC_RIFLE:
            case IT_SHORTWAVE_CARBINE: {
                int w = it.type == IT_LAUNCHER ? WP_LAUNCHER : (it.type == IT_SNIPER ? WP_SNIPER : (it.type == IT_STATIC_RIFLE ? WP_STATIC_RIFLE : WP_CUTTER));
                if (!p.hasWeapon[w] || p.ammo[w] < weaponDef(w).maxAmmo) {
                    bool had = p.hasWeapon[w];
                    p.hasWeapon[w] = true;
                    p.ammo[w] = std::min(weaponDef(w).maxAmmo, p.ammo[w] + weaponDef(w).pickupAmmo);
                    if (!had && p.isBot) p.weapon = (uint8_t)w;
                    taken = true;
                }
                break;
            }
            case IT_AMMO_LAUNCHER:
            case IT_AMMO_SNIPER:
            case IT_AMMO_NOISE:
            case IT_AMMO_STATIC:
            case IT_AMMO_SHORTWAVE: {
                int w = it.type == IT_AMMO_LAUNCHER ? WP_LAUNCHER : (it.type == IT_AMMO_SNIPER ? WP_SNIPER : (it.type == IT_AMMO_NOISE ? WP_NOISE : (it.type == IT_AMMO_STATIC ? WP_STATIC_RIFLE : WP_CUTTER)));
                if (p.ammo[w] < weaponDef(w).maxAmmo) {
                    p.ammo[w] = std::min(weaponDef(w).maxAmmo, p.ammo[w] + weaponDef(w).pickupAmmo);
                    taken = true;
                }
                break;
            }
        }
        if (taken) {
            it.available = false;
            it.respawnMs = itemDef(it.type).respawnMs;
            emit({EventType::Pickup, (uint8_t)id, (uint8_t)it.type, 0, it.pos, {}});
        }
    }
}

void GameWorld::recordHistory() {
    for (Player& p : players_) {
        if (!p.active) continue;
        p.history.push_back({timeMs_, p.pm.origin, (p.pm.flags & PMF_CROUCHED) != 0, p.alive});
        while (!p.history.empty() && p.history.front().timeMs + kHistoryMs < timeMs_) p.history.pop_front();
    }
}

void GameWorld::tick() {
    ++tick_;
    uint32_t prevTime = timeMs_;
    timeMs_ = (uint32_t)((uint64_t)tick_ * 1000 / (uint64_t)kTickRate);
    int dtMs = (int)(timeMs_ - prevTime);  // 16/17 ms alternating: exact over time
    stateMs_ += dtMs;

    // ---- match flow
    switch (matchState_) {
        case MatchState::Warmup: {
            int secs = (kWarmupMs - stateMs_ + 999) / 1000;
            if (secs != lastCountdown_ && secs > 0) {
                lastCountdown_ = secs;
                emit({EventType::Countdown, (uint8_t)secs, 0, 0, {}, {}});
            }
            if (stateMs_ >= kWarmupMs) {
                for (int i = 0; i < kMaxPlayers; ++i) {
                    if (!players_[i].active) continue;
                    players_[i].frags = players_[i].deaths = 0;
                    spawnPlayer(i);
                }
                projectiles_.clear();
                for (ItemState& it : items_) { it.available = true; it.respawnMs = 0; }
                setState(MatchState::Live);
                emit({EventType::MatchStart, 0, 0, 0, {}, {}});
            }
            break;
        }
        case MatchState::Live:
            if (rules_.timeLimitSec > 0 && stateMs_ >= rules_.timeLimitSec * 1000) {
                int best = -1;
                for (int i = 0; i < kMaxPlayers; ++i)
                    if (players_[i].active && (best < 0 || players_[i].frags > players_[best].frags)) best = i;
                emit({EventType::MatchEnd, (uint8_t)(best < 0 ? 255 : best), 0, 0, {}, {}});
                setState(MatchState::Intermission);
            }
            break;
        case MatchState::Intermission:
            if (stateMs_ >= kIntermissionMs) restartMatch();
            break;
    }

    // ---- players: respawn timers, hazards, decay
    for (int i = 0; i < kMaxPlayers; ++i) {
        Player& p = players_[i];
        if (!p.active) continue;
        if (!p.alive) {
            p.respawnMs += dtMs;
            if (p.respawnMs >= kForceRespawnMs && matchState_ != MatchState::Intermission) spawnPlayer(i);
            continue;
        }
        if (p.spawnProtectMs > 0) p.spawnProtectMs -= dtMs;
        // fell out of the world
        if (p.pm.origin.y < map_->collision.bounds().mins.y - 300.0f) {
            killPlayer(i, -1, WP_NOISE);
            continue;
        }
        // sludge + hurt volumes
        Vec3 bmin = p.pm.origin + kPlayerMins, bmax = p.pm.origin + playerMaxs(p.pm);
        float dps = 0;
        if (map_->collision.boxContents(bmin, bmax + Vec3{0, -40, 0}) & CONTENTS_SLUDGE) dps = 30;
        AABB pb{bmin, bmax};
        for (const MapHurt& h : map_->hurts)
            if (h.box.overlaps(pb)) dps = std::max(dps, h.dps);
        if (dps > 0) {
            p.hurtAccumMs += dtMs;
            if (p.hurtAccumMs >= 500) {
                p.hurtAccumMs = 0;
                int sp = p.spawnProtectMs;
                p.spawnProtectMs = 0;
                damage(i, -1, (int)(dps * 0.5f), Vec3{}, 0.0f, WP_NOISE);
                p.spawnProtectMs = sp;
            }
        } else {
            p.hurtAccumMs = 0;
        }
        // health/armor above 100 decays
        p.decayAccumMs += dtMs;
        if (p.decayAccumMs >= 1000) {
            p.decayAccumMs = 0;
            if (p.health > 100) p.health--;
            if (p.armor > 100) p.armor--;
        }
    }

    // ---- projectiles
    float dt = kTickDt;
    for (size_t i = 0; i < projectiles_.size();) {
        Projectile& pr = projectiles_[i];
        pr.lifeMs -= dtMs;
        Vec3 next = pr.pos + pr.vel * dt;
        TraceResult tr = map_->collision.traceRay(pr.pos, next, MASK_SHOT);
        float bestT = tr.fraction;
        int hitPlayer = -1;
        Vec3 delta = next - pr.pos;
        for (int j = 0; j < kMaxPlayers; ++j) {
            const Player& o = players_[j];
            if (!o.active || !o.alive || j == pr.owner) continue;
            float t = segmentBox(pr.pos, delta, o.pm.origin + kPlayerMins - Vec3{4, 4, 4},
                                 o.pm.origin + playerMaxs(o.pm) + Vec3{4, 4, 4});
            if (t >= 0 && t < bestT) { bestT = t; hitPlayer = j; }
        }
        if (bestT < 1.0f || pr.lifeMs <= 0) {
            Vec3 at = pr.pos + delta * bestT;
            if (tr.hit() && hitPlayer < 0) at = at + tr.normal * 2.0f;
            int owner = pr.owner == 255 ? -1 : pr.owner;
            if (hitPlayer >= 0) damage(hitPlayer, owner, weaponDef(WP_LAUNCHER).damage, normalize(pr.vel), 4.0f, WP_LAUNCHER);
            radiusDamage(at, owner, hitPlayer, kRocketSplashDamage, kRocketSplashRadius);
            emit({EventType::Explosion, (uint8_t)(owner < 0 ? 255 : owner), 0, 0, at, {}});
            projectiles_.erase(projectiles_.begin() + (long)i);
            continue;
        }
        pr.pos = next;
        ++i;
    }

    // ---- items
    for (ItemState& it : items_) {
        if (it.available) continue;
        it.respawnMs -= dtMs;
        if (it.respawnMs <= 0) it.available = true;
    }

    recordHistory();
}

}  // namespace da
