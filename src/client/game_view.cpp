#include "client/game_view.h"

#include <algorithm>
#include <cmath>

#include "core/log.h"
#include "core/rng.h"

namespace da {

namespace {
constexpr float kEyeStand = 48.0f, kEyeCrouch = 30.0f;
const Vec4 kCenterWhite{0.95f, 0.95f, 0.9f, 1};
const Vec4 kCenterRed{1.0f, 0.25f, 0.2f, 1};
const Vec4 kCenterGreen{0.5f, 1.0f, 0.5f, 1};
const Vec4 kCenterAmber{1.0f, 0.8f, 0.3f, 1};

Vec3 weaponColor(int w) {
    switch (w) {
        case WP_LAUNCHER: return {1.0f, 0.55f, 0.15f};
        case WP_SNIPER: return {1.0f, 0.85f, 0.6f};
        case WP_STATIC_RIFLE: return {1.0f, 0.58f, 0.2f};
        case WP_CUTTER: return {1.0f, 0.38f, 0.12f};
        default: return {1.0f, 0.75f, 0.4f};
    }
}
// How each weapon feels to fire. Presentation only; damage and accuracy live in WeaponDef.
struct WeaponFeel {
    SoundId sound;
    float kick;      // viewmodel shove
    float climb;     // aim climb impulse, degrees/s
    float light;     // muzzle light radius
    float tracer;    // tracer width
    int sparks;      // surface impact
    bool casing;
};
const WeaponFeel& feel(int w) {
    static const WeaponFeel f[WP_COUNT] = {
        {SND_FIRE_NOISE, 0.35f, 4.5f, 130, 1.1f, 5, true},
        {SND_FIRE_MORTAR, 1.1f, 12.0f, 220, 0, 0, false},
        {SND_FIRE_SNIPER, 1.8f, 34.0f, 260, 2.4f, 14, false},
        {SND_FIRE_STATIC, 0.75f, 10.5f, 190, 1.6f, 8, true},
        {SND_FIRE_SHORTWAVE, 0.5f, 8.0f, 150, 1.2f, 5, true},
    };
    return f[std::clamp(w, 0, WP_COUNT - 1)];
}
float hlen(const Vec3& v) { return std::sqrt(v.x * v.x + v.z * v.z); }
}  // namespace

void GameView::init(Renderer* r, Audio* a, Config* cfg) {
    r_ = r;
    a_ = a;
    cfg_ = cfg;
}

void GameView::reset() {
    killFeed.clear();
    chatLog.clear();
    center = {};
    pfx_ = {};
    lights_.clear();
    for (auto& [id, h] : rocketLoops_) a_->stopLoop(h);
    rocketLoops_.clear();
    damageFx_ = flashFx_ = glitchFx_ = shake_ = deathFx_ = hitMarker_ = 0;
    aimPitch_ = recoilVelocity_ = kick_ = muzzleFlash_ = 0;
    lastHealth_ = 100;
    wasAlive_ = true;
    pickupAge_ = 99;
    ads_ = 0;
    zoom_ = 1;
    sinceShot_ = nameAge_ = 99;
}

void GameView::stopAmbience() {
    for (int h : ambienceLoops_) a_->stopLoop(h);
    ambienceLoops_.clear();
    for (auto& [id, h] : rocketLoops_) a_->stopLoop(h);
    rocketLoops_.clear();
    if (staticLoop_ >= 0) a_->stopLoop(staticLoop_);
    staticLoop_ = -1;
}

void GameView::onMapLoaded(const MapData& map) {
    stopAmbience();
    // ballast hum at every unstable fixture, a facility drone everywhere, static on standby
    int n = 0;
    for (const MapLight& l : map.lights) {
        if (n >= 24) break;
        float g = l.style == LightStyle::Buzz ? 0.5f : (l.style == LightStyle::Flicker ? 0.35f : 0.18f);
        int h = a_->startLoop(SND_LOOP_HUM, l.pos, g, false, AudioBus::Ambience, 48.0f);
        if (h >= 0) ambienceLoops_.push_back(h);
        ++n;
    }
    int d = a_->startLoop(SND_LOOP_DRONE, {}, 0.35f, true, AudioBus::Ambience);
    if (d >= 0) ambienceLoops_.push_back(d);
    staticLoop_ = a_->startLoop(SND_LOOP_STATIC, {}, 0.0f, true, AudioBus::Ambience);
}

void GameView::centerMsg(const std::string& t, const std::string& sub, float dur, Vec4 color) {
    center.text = t;
    center.sub = sub;
    center.age = 0;
    center.duration = dur;
    center.color = color;
}

void GameView::addChat(const std::string& line) {
    chatLog.push_back({line, 0.0f});
    while (chatLog.size() > 6) chatLog.pop_front();
}

Vec3 GameView::muzzlePos(int weapon) const {
    Vec3 f = anglesToForward(localYaw_, localPitch_);
    Vec3 up = cross(yawToRight(localYaw_), f);
    float reach = 19.0f + kMuzzle[std::clamp(weapon, 0, WP_COUNT - 1)].x * 0.85f;
    return eyePos_ + f * reach + yawToRight(localYaw_) * (7.0f * (1.0f - ads_)) + up * (-6.2f + 1.2f * ads_);
}

void GameView::handleLocal(const LocalEvent& e, ClientSession& s) {
    PlayerMove pm = s.localMoveInterpolated();
    switch (e.type) {
        case LocalEvent::Jump: a_->play2D(SND_JUMP, 0.7f, 0.95f + hash01((uint32_t)(pm.origin.x * 7)) * 0.1f); break;
        case LocalEvent::Land:
            if (e.value > 300) {
                a_->play2D(SND_LAND, std::min(1.0f, e.value / 700.0f));
                landDip_ = std::min(10.0f, e.value / 60.0f);
            } else {
                a_->play2D((SoundId)(SND_STEP1 + (int)(hash01((uint32_t)(pm.origin.z * 3)) * 4) % 4), 0.5f);
            }
            break;
        case LocalEvent::Pad:
            a_->play2D(SND_PAD, 0.9f);
            r_->particles.padLaunch(pm.origin);
            break;
        case LocalEvent::Step: break;
        case LocalEvent::Fire: {
            const WeaponFeel& wf = feel(e.weapon);
            uint32_t seed = (uint32_t)(pm.origin.x * 17 + pm.origin.z * 31) ^ (uint32_t)(e.weapon * 7919 + kick_ * 10000.0f);
            a_->play2D(wf.sound, 0.85f, 0.97f + hash01(seed) * 0.06f);
            kick_ = std::min(1.8f, kick_ + wf.kick);
            recoilVelocity_ += wf.climb * (1.0f - 0.35f * ads_);
            muzzleFlash_ = 1.0f;
            muzzlePhase_ = hash01(seed + 81u) * 360.0f;
            sinceShot_ = 0;
            Vec3 f = anglesToForward(localYaw_, localPitch_), right = yawToRight(localYaw_);
            Vec3 pos = muzzlePos(e.weapon);
            Vec3 color = weaponColor(e.weapon);
            // smoke and sparks would hide the target behind an optic
            if (ads_ < 0.5f) {
                r_->particles.muzzle(pos, f, color);
                Particle smoke;
                smoke.pos = pos; smoke.vel = f * 20.0f + Vec3{0, 22, 0};
                smoke.color = {0.42f, 0.39f, 0.3f, 0.42f}; smoke.colorEnd = {0.22f, 0.23f, 0.2f, 0.0f};
                smoke.size = 3.0f; smoke.sizeEnd = 13.0f; smoke.life = smoke.maxLife = 0.24f;
                smoke.gravity = -5.0f; smoke.additive = false; r_->particles.emit(smoke);
            }
            if (wf.casing) {
                Particle casing;
                casing.pos = eyePos_ + f * 28.0f + right * (8.0f - 5.0f * ads_) - Vec3{0, 5.0f, 0};
                casing.vel = right * (65.0f + hash01(seed + 5u) * 30.0f) + Vec3{0, 60.0f, 0} + f * -14.0f + pm.velocity;
                casing.color = {0.82f, 0.56f, 0.2f, 1}; casing.colorEnd = {0.45f, 0.3f, 0.13f, 0};
                casing.size = 0.32f; casing.sizeEnd = 0.28f; casing.life = casing.maxLife = 0.55f;
                casing.gravity = 420.0f; casing.shape = PShape::Pixel; casing.additive = false;
                r_->particles.emit(casing);
            }
            lights_.push_back({{pos, wf.light, color * 1.6f}, 0.06f, 0.06f});
            if (e.weapon == WP_SNIPER) shake_ = std::max(shake_, 0.5f);
            break;
        }
    }
}

void GameView::handleEvent(const GameEvent& e, ClientSession& s, float time) {
    int me = s.clientId();
    auto name = [&](int id) { return s.playerName(id); };
    switch (e.type) {
        case EventType::Shot: {
            int weapon = std::clamp((int)e.c, 0, WP_COUNT - 1);
            const WeaponFeel& wf = feel(weapon);
            Vec3 dir = normalize(e.p1 - e.p0);
            Vec3 muzzle = muzzlePos(weapon);
            if (e.a != me) {
                Vec3 right = yawToRight(std::atan2(dir.z, dir.x) * kRad2Deg);
                muzzle = e.p0 + dir * 34.0f + right * 5.0f + Vec3{0, -6.0f, 0};
            }
            if (dot(e.p1 - muzzle, dir) > 8.0f)
                r_->particles.tracer(muzzle, e.p1, Vec4(weaponColor(weapon), weapon == WP_SNIPER ? 0.85f : 0.55f), wf.tracer,
                                     weapon == WP_SNIPER ? 0.16f : 0.07f);
            if (e.b == SHOT_WORLD) {
                Vec3 normal = -dir;
                if (auto map = s.map()) {  // the event carries no surface normal; look it up locally
                    TraceResult tr = map->collision.traceRay(e.p1 - dir * 8.0f, e.p1 + dir * 8.0f, MASK_SHOT);
                    if (tr.hit()) normal = tr.normal;
                }
                r_->particles.bulletImpact(e.p1, normal, wf.sparks);
                a_->play(SND_IMPACT, e.p1, weapon == WP_SNIPER ? 0.6f : 0.35f, 0.85f + hash01((uint32_t)(e.p1.x * 7 + e.p1.z * 13)) * 0.35f);
            } else if (e.b == SHOT_PLAYER) {
                r_->particles.impact(e.p1, -dir, (e.flags & EVF_HEADSHOT) ? Vec3{1.0f, 0.9f, 0.4f} : Vec3{1.0f, 0.3f, 0.2f}, wf.sparks);
                a_->play(SND_FLESH, e.p1, 0.5f);
            }
            if (e.a != me) {
                a_->play(wf.sound, muzzle, weapon == WP_SNIPER ? 1.0f : 0.75f, 0.97f + hash01((uint32_t)(time * 1000) + e.a) * 0.06f);
                r_->particles.muzzle(muzzle, dir, weaponColor(weapon));
                lights_.push_back({{muzzle, wf.light * 0.8f, weaponColor(weapon) * 1.5f}, 0.05f, 0.05f});
            }
            break;
        }
        case EventType::RocketFire:
            if (e.a != me) a_->play(SND_FIRE_MORTAR, e.p0, 0.9f);
            lights_.push_back({{e.p0, 140.0f, {1.0f, 0.6f, 0.2f}}, 0.1f, 0.1f});
            break;
        case EventType::Explosion: {
            r_->particles.explosion(e.p0);
            a_->play(SND_EXPLOSION, e.p0, 1.0f, 0.9f + hash01((uint32_t)(e.p0.x * 13 + e.p0.z)) * 0.2f);
            lights_.push_back({{e.p0, 380.0f, {1.6f, 0.9f, 0.4f}}, 0.45f, 0.45f});
            float d = length(e.p0 - eyePos_);
            if (d < 500) {
                shake_ = std::max(shake_, (1.0f - d / 500.0f) * 1.2f);
                flashFx_ = std::max(flashFx_, (1.0f - d / 500.0f) * 0.35f);
                glitchFx_ = std::max(glitchFx_, (1.0f - d / 500.0f) * 0.6f);
            }
            break;
        }
        case EventType::Kill: {
            int killer = e.a == 255 ? -1 : e.a, victim = e.b;
            KillFeedEntry k;
            k.killer = (killer < 0 || killer == victim) ? "" : name(killer);
            k.victim = name(victim);
            k.weapon = e.c;
            k.headshot = e.flags & EVF_HEADSHOT;
            k.age = 0;
            k.involvesMe = killer == me || victim == me;
            killFeed.push_back(k);
            while (killFeed.size() > 5) killFeed.pop_front();
            if (victim < kMaxPlayers) r_->particles.deathGlitch(e.p0 + Vec3{0, 28, 0}, playerColor(victim));
            a_->play(SND_DEATH, e.p0, 0.9f);
            if (killer == me && victim != me) {
                a_->play2D(SND_KILL, 0.8f);
                centerMsg(k.headshot ? "HEADSHOT" : "TERMINATED", name(victim), 1.6f, kCenterGreen);
            } else if (victim == me) {
                deathFx_ = 1.0f;
                glitchFx_ = 1.0f;
                if (killer >= 0 && killer != me) centerMsg("CANCELLED", "BY " + name(killer), 2.5f, kCenterRed);
                else centerMsg("SELF-CANCELLED", "THE PROGRAM CONTINUES WITHOUT YOU", 2.5f, kCenterRed);
            }
            break;
        }
        case EventType::Pickup: {
            Vec3 col{0.5f, 1.0f, 0.5f};
            SoundId snd = SND_PICKUP_HEALTH;
            switch (e.b) {
                case IT_ARMOR: case IT_SHARD: snd = SND_PICKUP_ARMOR; col = {1.0f, 0.8f, 0.3f}; break;
                case IT_LAUNCHER: case IT_SNIPER: case IT_STATIC_RIFLE: case IT_SHORTWAVE_CARBINE:
                case IT_AMMO_LAUNCHER: case IT_AMMO_SNIPER: case IT_AMMO_NOISE: case IT_AMMO_STATIC: case IT_AMMO_SHORTWAVE:
                    snd = SND_PICKUP_WEAPON;
                    col = {0.4f, 0.9f, 1.0f};
                    break;
                case IT_MEGA: col = {1.0f, 0.4f, 1.0f}; break;
                default: break;
            }
            r_->particles.pickup(e.p0 + Vec3{0, 12, 0}, col);
            if (e.a == me) {
                a_->play2D(snd, 0.8f);
                pickupText_ = itemDef(e.b).label;
                pickupAge_ = 0;
                flashFx_ = std::max(flashFx_, e.b == IT_MEGA ? 0.4f : 0.12f);
            } else {
                a_->play(snd, e.p0, 0.6f);
            }
            break;
        }
        case EventType::Hit:
            if (e.b < kMaxPlayers) pfx_[e.b].hitFlash = 1.0f;
            if (e.a == me && e.b != me) {
                bool head = e.flags & EVF_HEADSHOT;
                // a body hit right after a headshot must not mask it
                hitMarkerHead_ = head || (hitMarkerHead_ && hitMarker_ > 0.6f);
                hitMarker_ = 1.0f;
                if (head) a_->play2D(SND_HEADSHOT, 0.75f);
                else a_->play2D(SND_HIT, 0.6f, 1.05f - std::min(1.0f, e.c / 100.0f) * 0.3f);
            }
            if (e.b < kMaxPlayers) r_->particles.blood(e.p0 + Vec3{0, (e.flags & EVF_HEADSHOT) ? 52.0f : 32.0f, 0}, Vec3{0, 1, 0});
            break;
        case EventType::Respawn:
            r_->particles.respawn(e.p0);
            if (e.a == me) {
                a_->play2D(SND_RESPAWN, 0.8f);
                nameAge_ = 0;
                glitchFx_ = std::max(glitchFx_, 0.8f);
                deathFx_ = 0;
            } else {
                a_->play(SND_RESPAWN, e.p0, 0.7f);
            }
            if (e.a < kMaxPlayers) pfx_[e.a].deadSince = -1;
            break;
        case EventType::JumpPad:
            if (e.a != me) {
                a_->play(SND_PAD, e.p0, 0.8f);
                r_->particles.padLaunch(e.p0);
            }
            break;
        case EventType::Jump:
            if (e.a != me) a_->play(SND_JUMP, e.p0, 0.5f);
            break;
        case EventType::Pain:
            if (e.a == me) {
                a_->play2D(SND_PAIN, 0.7f);
            } else {
                a_->play(SND_PAIN, e.p0, 0.6f);
            }
            break;
        case EventType::MatchStart:
            LOGD("match live");
            a_->play2D(SND_MATCH_START, 0.9f, 1.0f, AudioBus::Ui);
            centerMsg("ON AIR", "THE PROGRAM HAS BEGUN. ALL FRAGS ARE NOW RECORDED.", 3.0f, kCenterRed);
            glitchFx_ = 1.0f;
            break;
        case EventType::MatchEnd: {
            a_->play2D(SND_MATCH_END, 0.9f, 1.0f, AudioBus::Ui);
            std::string winner = e.a < kMaxPlayers ? name(e.a) : "NOBODY";
            centerMsg("OFF AIR", "WINNER: " + winner, 5.0f, e.a == me ? kCenterGreen : kCenterAmber);
            break;
        }
        case EventType::Countdown:
            a_->play2D(SND_COUNTDOWN, 0.7f, e.a <= 1 ? 1.5f : 1.0f, AudioBus::Ui);
            centerMsg(std::to_string(e.a), "PROGRAM BEGINS", 0.9f, kCenterWhite);
            break;
    }
    (void)time;
}

void GameView::update(float dt, float time, ClientSession& s, float yaw, float pitch, int wishWeapon, bool ads) {
    localYaw_ = yaw;
    localPitch_ = pitch;
    PlayerMove pm = s.localMoveInterpolated();
    bool alive = s.localAlive();
    bool crouched = pm.flags & PMF_CROUCHED;
    float targetEye = alive ? (crouched ? kEyeCrouch : kEyeStand) : 10.0f;
    eyeHeight_ += (targetEye - eyeHeight_) * std::min(1.0f, dt * (alive ? 14.0f : 6.0f));
    eyePos_ = pm.origin + Vec3{0, eyeHeight_, 0};

    for (const LocalEvent& e : s.takeLocalEvents()) handleLocal(e, s);
    for (const GameEvent& e : s.takeEvents()) handleEvent(e, s, time);
    for (const ChatLine& c : s.takeChat()) {
        addChat(c.from == 255 ? "*** " + c.text : s.playerName(c.from) + ": " + c.text);
        a_->play2D(SND_UI_MOVE, 0.6f, 0.7f, AudioBus::Ui);
    }

    // own damage
    int hp = s.lastSnapshot().health;
    if (alive && hp < lastHealth_) damageFx_ = std::min(1.0f, damageFx_ + (lastHealth_ - hp) / 40.0f);
    lastHealth_ = hp;
    if (alive && !wasAlive_) deathFx_ = 0;
    wasAlive_ = alive;

    // footsteps (own): distance based on the ground
    float speed = hlen(pm.velocity);
    if (alive && (pm.flags & PMF_ON_GROUND) && speed > 120) {
        stepAccum_ += speed * dt;
        if (stepAccum_ > 110.0f) {
            stepAccum_ = 0;
            a_->play2D((SoundId)(SND_STEP1 + (int)(hash01((uint32_t)(time * 1000)) * 4) % 4), crouched ? 0.15f : 0.35f);
        }
    }
    // view bob
    float bobTarget = (alive && (pm.flags & PMF_ON_GROUND)) ? std::min(1.0f, speed / 320.0f) : 0.0f;
    bobAmount_ += (bobTarget - bobAmount_) * std::min(1.0f, dt * 8.0f);
    bobPhase_ += dt * (6.0f + speed / 60.0f);
    // weapon switch dip
    int shown = s.lastSnapshot().weapon;
    if (wishWeapon != shown || shown != lastWeaponShown_) weaponLower_ = std::min(1.0f, weaponLower_ + dt * 8.0f);
    else weaponLower_ = std::max(0.0f, weaponLower_ - dt * 5.0f);
    if (weaponLower_ >= 0.99f || weaponLower_ <= 0.0f) {
        if (lastWeaponShown_ != shown) {
            nameAge_ = 0;
            LOGD("holding %s", weaponDef(shown).name);
        }
        lastWeaponShown_ = shown;
    }
    nameAge_ += dt;
    sinceShot_ += dt;
    // optic: exponential approach, so the raise takes the same time at any frame rate
    bool aimed = ads && alive && weaponHasOptic(lastWeaponShown_) && shown == lastWeaponShown_ && wishWeapon == shown;
    float adsTarget = aimed ? 1.0f : 0.0f;
    float adsBefore = ads_;
    ads_ += (adsTarget - ads_) * (1.0f - std::exp(-dt * 16.0f));
    if (std::fabs(adsTarget - ads_) < 0.003f) ads_ = adsTarget;
    if (ads_ != adsBefore && ads_ == adsTarget) LOGD("optic %s: %s", aimed ? "up" : "down", weaponDef(lastWeaponShown_).name);
    zoom_ = std::pow(weaponDef(lastWeaponShown_).adsZoom, ads_);

    auto decay = [&](float& v, float rate) { v = std::max(0.0f, v - dt * rate); };
    decay(landDip_, 40.0f);
    decay(kick_, 5.0f);
    decay(muzzleFlash_, 24.0f);
    for (float left = dt; left > 0; left -= 0.004f) {  // fixed substeps: same climb at 30 and 144 FPS
        float h = std::min(left, 0.004f);
        recoilVelocity_ += -aimPitch_ * 55.0f * h;
        recoilVelocity_ *= std::exp(-10.0f * h);
        aimPitch_ = clampf(aimPitch_ + recoilVelocity_ * h, -8.0f, 8.0f);
    }
    // camera roll into strafes, more when dead
    float side = dot(pm.velocity, yawToRight(yaw));
    float rollTarget = alive ? clampf(side / 320.0f, -1.0f, 1.0f) * 1.5f * cfg_->getFloat("cl_roll", 1.0f) : 35.0f;
    rollSmooth_ += (rollTarget - rollSmooth_) * (1.0f - std::exp(-dt * 10.0f));
    decay(damageFx_, 1.6f);
    decay(flashFx_, 2.5f);
    decay(glitchFx_, 2.5f);
    decay(shake_, 3.0f);
    decay(hitMarker_, 4.0f);
    center.age += dt;
    pickupAge_ += dt;
    for (auto& k : killFeed) k.age += dt;
    while (!killFeed.empty() && killFeed.front().age > 6.0f) killFeed.pop_front();
    for (auto& c : chatLog) c.second += dt;

    // remote players: walk cycles, death times, hit flashes, footsteps
    for (auto& f : pfx_) decay(f.hitFlash, 5.0f);
    for (const RemotePlayerView& p : s.remotePlayers()) {
        if (p.id >= kMaxPlayers) continue;
        PlayerFx& f = pfx_[p.id];
        bool palive = p.flags & NPF_ALIVE;
        if (!palive && f.wasAlive) f.deadSince = time;
        if (palive) f.deadSince = -1;
        f.wasAlive = palive;
        float sp = hlen(p.velocity);
        bool ground = p.flags & NPF_GROUND;
        if (palive) f.anim.update(dt, p.velocity, p.yaw, ground, p.flags & NPF_CROUCH);
        if (palive && ground && sp > 150) {
            f.stepAccum += sp * dt;
            if (f.stepAccum > 120.0f) {
                f.stepAccum = 0;
                a_->play((SoundId)(SND_STEP1 + p.id % 4), p.origin, 0.4f);
            }
        }
        if (palive && ground && !f.wasOnGround) a_->play(SND_LAND, p.origin, 0.4f);
        f.wasOnGround = ground;
    }

    // rockets: trails + looping whine
    std::vector<ProjectileView> rockets = s.projectiles();
    for (auto it = rocketLoops_.begin(); it != rocketLoops_.end();) {
        bool live = std::any_of(rockets.begin(), rockets.end(), [&](const ProjectileView& r) { return r.id == it->first; });
        if (!live) {
            a_->stopLoop(it->second);
            it = rocketLoops_.erase(it);
        } else {
            ++it;
        }
    }
    for (const ProjectileView& r : rockets) {
        r_->particles.rocketTrail(r.pos);
        auto it = rocketLoops_.find(r.id);
        if (it == rocketLoops_.end()) {
            if (rocketLoops_.size() < 6) rocketLoops_[r.id] = a_->startLoop(SND_LOOP_ROCKET, r.pos, 0.7f, false, AudioBus::Sfx, 120.0f);
        } else {
            a_->setLoop(it->second, r.pos, 0.7f);
        }
    }

    for (auto& l : lights_) l.life -= dt;
    lights_.erase(std::remove_if(lights_.begin(), lights_.end(), [](const TempLight& l) { return l.life <= 0; }), lights_.end());

    // signal static when the link is down or we're dead
    float lost = s.state() == ConnState::SignalLost ? 1.0f : 0.0f;
    if (staticLoop_ >= 0) a_->setLoop(staticLoop_, {}, std::max(lost * 0.6f, alive ? 0.0f : 0.08f));

    r_->particles.update(dt);
    a_->setListener(eyePos_, anglesToForward(yaw, pitch), pm.velocity);
    (void)damageDir_;
}

void GameView::buildScene(SceneView& v, ClientSession& s, float yaw, float pitch, float time, float aspect) {
    bool alive = s.localAlive();
    v.time = time;
    Camera& cam = v.cam;
    float bob = std::sin(bobPhase_) * bobAmount_;
    float bobUp = std::fabs(std::cos(bobPhase_)) * bobAmount_ * 1.5f * cfg_->getFloat("cl_bob", 1.0f);
    // The server fires from the eye along the sent yaw/pitch. Aiming removes every camera offset, so
    // the screen center is that exact line.
    float hip = 1.0f - ads_;
    cam.pos = eyePos_ + Vec3{0, (bobUp - landDip_) * hip, 0};
    float sh = shake_ * shake_ * hip;
    cam.yaw = yaw + (hash01((uint32_t)(time * 60)) - 0.5f) * sh * 3.0f;
    cam.pitch = pitch + (hash01((uint32_t)(time * 60) + 99u) - 0.5f) * sh * 3.0f;
    cam.roll = rollSmooth_ * (alive ? hip : 1.0f);
    float fov = clampf(cfg_->getFloat("cl_fov", 100.0f), 60.0f, 130.0f);
    fov = 2.0f * std::atan(std::tan(fov * kDeg2Rad * 0.5f) / zoom_) * kRad2Deg;
    cam.fovY = Camera::vfovFromHfov43(fov);
    cam.aspect = aspect;
    (void)bob;

    // remote players
    v.players.clear();
    for (const RemotePlayerView& p : s.remotePlayers()) {
        RenderPlayer rp;
        rp.id = p.id;
        rp.origin = p.origin;
        rp.velocity = p.velocity;
        rp.yaw = p.yaw;
        rp.pitch = p.pitch;
        rp.alive = p.flags & NPF_ALIVE;
        rp.crouched = p.flags & NPF_CROUCH;
        rp.onGround = p.flags & NPF_GROUND;
        rp.weapon = p.weapon;
        rp.color = playerColor(p.id);
        rp.protectedFlicker = p.flags & NPF_PROTECTED;
        if (p.id < kMaxPlayers) {
            const PlayerFx& f = pfx_[p.id];
            rp.hitFlash = f.hitFlash;
            rp.anim = f.anim;
            rp.deadTime = f.deadSince < 0 ? 0 : time - f.deadSince;
        }
        v.players.push_back(rp);
    }
    // items
    v.items.clear();
    if (const auto map = s.map()) {
        uint64_t mask = s.itemMask();
        for (size_t i = 0; i < map->items.size() && i < 64; ++i)
            if (mask & (1ull << i)) v.items.push_back({map->items[i].type, map->items[i].pos, (float)i * 1.7f});
    }
    // projectiles
    v.rockets.clear();
    v.dyn.clear();
    for (const ProjectileView& r : s.projectiles()) {
        v.rockets.push_back({r.pos, r.vel});
        v.dyn.push_back({r.pos, 200.0f, {1.0f, 0.55f, 0.2f}});
    }
    for (const TempLight& l : lights_) {
        DynamicLight d = l.l;
        d.color = d.color * (l.life / l.maxLife);
        v.dyn.push_back(d);
    }
    if (muzzleFlash_ > 0) v.dyn.push_back({eyePos_ + anglesToForward(yaw, pitch) * 30.0f, 180.0f, weaponColor(s.lastSnapshot().weapon) * muzzleFlash_});
    std::sort(v.dyn.begin(), v.dyn.end(), [&](const DynamicLight& a, const DynamicLight& b) {
        return length(a.pos - eyePos_) < length(b.pos - eyePos_);
    });
    if (v.dyn.size() > 8) v.dyn.resize(8);

    // first-person weapon
    bool scoped = lastWeaponShown_ == WP_SNIPER && ads_ > 0.8f;  // the HUD scope replaces the gun
    v.vm.show = alive && !scoped && cfg_->getBool("cl_drawgun", true);
    v.vm.weapon = lastWeaponShown_;
    v.vm.offset = {bob * 1.2f, -std::fabs(bob) * 0.8f, 0};  // faded out by the renderer while aiming
    v.vm.kick = kick_;
    v.vm.lower = weaponLower_;
    v.vm.flash = muzzleFlash_;
    v.vm.flashPhase = muzzlePhase_;
    v.vm.ads = ads_;
    float b = clampf((sinceShot_ - 0.3f) / 0.6f, 0.0f, 1.0f);
    v.vm.bolt = std::sin(b * kPi);
}

void GameView::fillHud(HudData& h, ClientSession& s, bool singlePlayer) {
    const SnapshotMsg& sn = s.lastSnapshot();
    h.health = sn.health;
    h.armor = sn.armor;
    h.weapon = sn.weapon;
    h.ammo = sn.ammo[sn.weapon];
    h.weaponNameAge = nameAge_;
    h.redDot = lastWeaponShown_ == WP_NOISE ? ads_ : 0.0f;
    h.scope = lastWeaponShown_ == WP_SNIPER ? ads_ : 0.0f;
    h.hitMarkerHead = hitMarkerHead_;
    h.alive = sn.selfAlive != 0;
    h.respawnIn = sn.respawnMs / 1000.0f;
    h.matchState = sn.matchState;
    h.timeLeftMs = s.timeLeftMs();
    h.fragLimit = s.welcome().fragLimit;
    h.myId = s.clientId();
    h.scores = &s.scores();
    h.mapName = s.map() ? s.map()->name : "";
    h.serverName = s.welcome().serverName;
    h.ping = s.pingMs();
    h.inBps = s.bytesInPerSec();
    h.outBps = s.bytesOutPerSec();
    h.loss = s.packetLoss();
    h.snapsPerSec = s.snapshotsPerSec();
    h.predError = s.predictionErrorUnits();
    h.singlePlayer = singlePlayer;
    h.hitMarker = hitMarker_;
    h.speed = hlen(s.localMoveInterpolated().velocity);
    h.killFeed = &killFeed;
    h.chat = &chatLog;
    h.center = &center;
    h.pickupText = pickupText_;
    h.pickupAge = pickupAge_;
}

PostFrameFx GameView::frameFx(const ClientSession& s) const {
    PostFrameFx fx;
    fx.damage = damageFx_;
    fx.flash = flashFx_;
    fx.glitch = std::min(1.0f, glitchFx_);
    fx.signalLoss = s.state() == ConnState::SignalLost ? 0.85f : (s.localAlive() ? 0.0f : 0.12f);
    return fx;
}

}  // namespace da
