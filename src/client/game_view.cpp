#include "client/game_view.h"

#include <algorithm>
#include <cmath>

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
        case WP_RIFLE: return {0.35f, 0.9f, 1.0f};
        case WP_STATIC_RIFLE: return {1.0f, 0.58f, 0.2f};
        case WP_CUTTER: return {1.0f, 0.38f, 0.12f};
        default: return {0.6f, 1.0f, 0.4f};
    }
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

Vec3 GameView::gunPos(float yaw, float pitch) const {
    Vec3 f = anglesToForward(yaw, pitch);
    Vec3 right = yawToRight(yaw);
    return eyePos_ + f * 16.0f + right * 6.0f - Vec3{0, 6, 0};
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
            static const SoundId snd[] = {SND_FIRE_NOISE, SND_FIRE_MORTAR, SND_FIRE_RIFLE, SND_FIRE_STATIC, SND_FIRE_SHORTWAVE};
            uint32_t seed = (uint32_t)(pm.origin.x * 17 + pm.origin.z * 31) ^ (uint32_t)(e.weapon * 7919 + kick_ * 10000.0f);
            a_->play2D(snd[std::clamp(e.weapon, 0, WP_COUNT - 1)], 0.8f, 0.96f + hash01(seed) * 0.08f);
            float force = e.weapon == WP_CUTTER ? 0.9f : (e.weapon == WP_STATIC_RIFLE ? 0.72f : (e.weapon == WP_NOISE ? 0.18f : 0.55f));
            kick_ = std::min(1.8f, kick_ + force);
            recoilVelocity_ += force * (e.weapon == WP_CUTTER ? 19.0f : 15.0f);
            muzzleFlash_ = 1.0f;
            muzzlePhase_ = hash01(seed + 81u) * 360.0f;
            {
                Vec3 f = anglesToForward(localYaw_, localPitch_);
                Vec3 pos = eyePos_ + f * 44.0f + yawToRight(localYaw_) * 8.5f - Vec3{0, 9.5f, 0};
                Vec3 color = weaponColor(e.weapon);
                r_->particles.muzzle(pos, f, color);
                Particle smoke;
                smoke.pos = pos; smoke.vel = f * 20.0f + Vec3{0, 22, 0};
                smoke.color = {0.42f, 0.39f, 0.3f, 0.42f}; smoke.colorEnd = {0.22f, 0.23f, 0.2f, 0.0f};
                smoke.size = 3.0f; smoke.sizeEnd = 13.0f; smoke.life = smoke.maxLife = 0.24f;
                smoke.gravity = -5.0f; smoke.additive = false; r_->particles.emit(smoke);
                Particle casing;
                casing.pos = pos - yawToRight(localYaw_) * 2.0f;
                casing.vel = yawToRight(localYaw_) * 75.0f + Vec3{0, 55.0f, 0} + f * -18.0f;
                casing.color = {0.82f, 0.56f, 0.2f, 1}; casing.colorEnd = {0.45f, 0.3f, 0.13f, 0};
                casing.size = 1.5f; casing.sizeEnd = 0.4f; casing.life = casing.maxLife = 0.48f;
                casing.gravity = -210.0f; casing.drag = 0.8f; casing.shape = PShape::Pixel; casing.additive = false;
                r_->particles.emit(casing);
                lights_.push_back({{pos, 150.0f, color * 1.5f}, 0.055f, 0.055f});
            }
            if (e.weapon == WP_RIFLE) glitchFx_ = std::max(glitchFx_, 0.25f);
            break;
        }
    }
}

void GameView::handleEvent(const GameEvent& e, ClientSession& s, float time) {
    int me = s.clientId();
    auto name = [&](int id) { return s.playerName(id); };
    switch (e.type) {
        case EventType::ShotNoise: {
            int weapon = std::clamp((int)e.c, 0, WP_COUNT - 1);
            const bool heavy = weapon == WP_STATIC_RIFLE || weapon == WP_CUTTER;
            Vec3 tracerColor = heavy ? Vec3{1.0f, 0.66f, 0.3f} : Vec3{0.6f, 1.0f, 0.4f};
            Vec3 start = e.a == me ? gunPos(s.lastSnapshot().selfYaw, 0) : e.p0;
            if (e.a == me) start = eyePos_ + normalize(e.p1 - eyePos_) * 18.0f + Vec3{0, -5, 0};
            r_->particles.beam(start, e.p1, Vec4(tracerColor, heavy ? 0.65f : 0.5f), heavy ? 1.5f : 1.2f, 0.08f, false);
            r_->particles.impact(e.p1, normalize(e.p0 - e.p1), e.b ? Vec3{1.0f, 0.3f, 0.2f} : Vec3{0.8f, 0.9f, 0.6f}, heavy ? 7 : 4);
            if (e.a != me) {
                SoundId fire = weapon == WP_STATIC_RIFLE ? SND_FIRE_STATIC : (weapon == WP_CUTTER ? SND_FIRE_SHORTWAVE : SND_FIRE_NOISE);
                Vec3 dir = normalize(e.p1 - e.p0);
                Vec3 right = yawToRight(0);
                for (const RemotePlayerView& remote : s.remotePlayers()) if (remote.id == e.a) { right = yawToRight(remote.yaw); break; }
                Vec3 muzzle = e.p0 + dir * 44.0f + right * 8.5f + Vec3{0, -9.5f, 0};
                a_->play(fire, muzzle, 0.7f, 0.96f + hash01((uint32_t)(time * 1000) + e.a) * 0.08f);
                r_->particles.muzzle(muzzle, dir, weaponColor(weapon));
                Particle smoke; smoke.pos = muzzle; smoke.vel = dir * 18.0f + Vec3{0, 16, 0};
                smoke.color = {0.4f, 0.37f, 0.3f, 0.4f}; smoke.colorEnd = {0.2f, 0.2f, 0.18f, 0};
                smoke.size = 3; smoke.sizeEnd = 12; smoke.life = smoke.maxLife = 0.22f; smoke.additive = false;
                r_->particles.emit(smoke);
                lights_.push_back({{muzzle, 125.0f, weaponColor(weapon) * 1.5f}, 0.045f, 0.045f});
            }
            a_->play(SND_IMPACT, e.p1, 0.25f);
            break;
        }
        case EventType::ShotRifle: {
            Vec3 start = e.a == me ? eyePos_ + normalize(e.p1 - eyePos_) * 18.0f + Vec3{0, -5, 0} : e.p0;
            r_->particles.beam(start, e.p1, {0.4f, 0.95f, 1.0f, 0.9f}, 5.0f, 0.6f, true);
            r_->particles.beam(start, e.p1, {1.0f, 1.0f, 1.0f, 0.8f}, 1.5f, 0.25f, false);
            r_->particles.impact(e.p1, normalize(e.p0 - e.p1), {0.4f, 0.9f, 1.0f}, 14);
            if (e.a != me) {
                a_->play(SND_FIRE_RIFLE, e.p0, 1.0f);
                r_->particles.muzzle(e.p0, normalize(e.p1 - e.p0), weaponColor(WP_RIFLE));
            }
            lights_.push_back({{e.p1, 160.0f, {0.3f, 0.8f, 1.0f}}, 0.3f, 0.3f});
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
            k.age = 0;
            k.involvesMe = killer == me || victim == me;
            killFeed.push_back(k);
            while (killFeed.size() > 5) killFeed.pop_front();
            if (victim < kMaxPlayers) r_->particles.deathGlitch(e.p0 + Vec3{0, 28, 0}, playerColor(victim));
            a_->play(SND_DEATH, e.p0, 0.9f);
            if (killer == me && victim != me) {
                a_->play2D(SND_KILL, 0.8f);
                centerMsg("TERMINATED", name(victim), 1.6f, kCenterGreen);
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
                case IT_LAUNCHER: case IT_RIFLE: case IT_STATIC_RIFLE: case IT_SHORTWAVE_CARBINE:
                case IT_AMMO_LAUNCHER: case IT_AMMO_RIFLE: case IT_AMMO_NOISE: case IT_AMMO_STATIC: case IT_AMMO_SHORTWAVE:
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
                hitMarker_ = 1.0f;
                a_->play2D(SND_HIT, 0.55f, 1.0f + std::min(1.0f, e.c / 100.0f) * -0.3f);
            }
            if (e.b < kMaxPlayers) r_->particles.blood(e.p0 + Vec3{0, 30, 0}, Vec3{0, 1, 0});
            break;
        case EventType::Respawn:
            r_->particles.respawn(e.p0);
            if (e.a == me) {
                a_->play2D(SND_RESPAWN, 0.8f);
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
    ads_ += ((ads ? 1.0f : 0.0f) - ads_) * (1.0f - std::exp(-dt * 16.0f));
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
    if (weaponLower_ >= 0.99f || weaponLower_ <= 0.0f) lastWeaponShown_ = shown;

    auto decay = [&](float& v, float rate) { v = std::max(0.0f, v - dt * rate); };
    decay(landDip_, 40.0f);
    decay(kick_, 5.0f);
    decay(muzzleFlash_, 50.0f);
    recoilVelocity_ += -aimPitch_ * 55.0f * dt;
    recoilVelocity_ *= std::exp(-10.0f * dt);
    aimPitch_ = clampf(aimPitch_ + recoilVelocity_ * dt, -8.0f, 8.0f);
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
        f.animPhase += dt * sp / 18.0f;
        bool ground = p.flags & NPF_GROUND;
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
    (void)rollSmooth_;
    (void)damageDir_;
}

void GameView::buildScene(SceneView& v, ClientSession& s, float yaw, float pitch, float time, float aspect) {
    PlayerMove pm = s.localMoveInterpolated();
    bool alive = s.localAlive();
    v.time = time;
    Camera& cam = v.cam;
    float bob = std::sin(bobPhase_) * bobAmount_;
    float bobUp = std::fabs(std::cos(bobPhase_)) * bobAmount_ * 1.5f * cfg_->getFloat("cl_bob", 1.0f);
    cam.pos = eyePos_ + Vec3{0, bobUp - landDip_, 0};
    float sh = shake_ * shake_;
    cam.yaw = yaw + (hash01((uint32_t)(time * 60)) - 0.5f) * sh * 3.0f;
    cam.pitch = pitch + (hash01((uint32_t)(time * 60) + 99u) - 0.5f) * sh * 3.0f;
    // slight roll into strafes, more when dead
    Vec3 right = yawToRight(yaw);
    float side = dot(pm.velocity, right);
    float rollTarget = alive ? clampf(side / 320.0f, -1.0f, 1.0f) * 1.5f * cfg_->getFloat("cl_roll", 1.0f) : 35.0f;
    rollSmooth_ += (rollTarget - rollSmooth_) * 0.15f;
    cam.roll = rollSmooth_;
    float fov = clampf(cfg_->getFloat("cl_fov", 100.0f), 60.0f, 130.0f);
    if (lastWeaponShown_ == WP_NOISE) fov += (68.0f - fov) * ads_;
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
            rp.animPhase = f.animPhase;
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
    v.vm.show = alive && cfg_->getBool("cl_drawgun", true);
    v.vm.weapon = lastWeaponShown_;
    v.vm.offset = {bob * 1.2f, -std::fabs(bob) * 0.8f, 0};
    v.vm.kick = kick_;
    v.vm.lower = weaponLower_;
    v.vm.flash = muzzleFlash_;
    v.vm.flashPhase = muzzlePhase_;
    v.vm.ads = lastWeaponShown_ == WP_NOISE ? ads_ : 0.0f;
}

void GameView::fillHud(HudData& h, ClientSession& s, bool singlePlayer) {
    const SnapshotMsg& sn = s.lastSnapshot();
    h.health = sn.health;
    h.armor = sn.armor;
    h.weapon = sn.weapon;
    h.weaponMask = sn.weaponMask;
    for (int w = 0; w < WP_COUNT; ++w) h.ammo[w] = sn.ammo[w];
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
