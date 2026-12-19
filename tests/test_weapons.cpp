// Hit zones, damage, accuracy, weapon selection and the character rig.
#include "assets/player_rig.h"
#include "client/weapon_input.h"
#include "gameplay/game_world.h"
#include "gameplay/hitbox.h"
#include "test_framework.h"

using namespace da;

namespace {
// Shooter at the origin looking down +X, target `dist` ahead, match live.
struct Range {
    std::shared_ptr<MapData> map;
    std::unique_ptr<GameWorld> w;
    int a = 0, b = 0;
    explicit Range(float dist = 400) {
        std::string err;
        map = parseMap("box -4096 -32 -4096 4096 0 4096 concrete\nspawn 0 1 0 0\nspawn 500 1 0 180\n", err);
        w = std::make_unique<GameWorld>(map, 5);
        a = w->addPlayer("A", false);
        b = w->addPlayer("B", false);
        while (w->matchState() != MatchState::Live) w->tick();
        shooter().pm = target().pm = PlayerMove{};
        target().pm.origin = {dist, 0, 0};
        shooter().spawnProtectMs = target().spawnProtectMs = 0;
        for (int i = 0; i < WP_COUNT; ++i) { shooter().hasWeapon[i] = true; shooter().ammo[i] = weaponDef(i).maxAmmo; }
        for (int i = 0; i < 30; ++i) w->tick();
        w->takeEvents();
    }
    Player& shooter() { return w->players()[a]; }
    Player& target() { return w->players()[b]; }
    UserCmd cmd(int weapon, Vec3 at, uint8_t buttons) {
        Vec3 d = at - shooter().eye();
        UserCmd c;
        c.weapon = (uint8_t)weapon;
        c.buttons = buttons;
        c.yaw = std::atan2(d.z, d.x) * kRad2Deg;
        c.pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) * kRad2Deg;
        c.viewTimeMs = w->timeMs();
        return c;
    }
    void step(const UserCmd& c, int ticks = 1) {
        for (int i = 0; i < ticks; ++i) {
            UserCmd n = c;
            n.viewTimeMs = w->timeMs();
            w->runPlayerCmd(a, n);
            w->tick();
        }
    }
    // Draws and aims the weapon, then fires exactly one shot; returns all events of that tick.
    std::vector<GameEvent> shoot(int weapon, Vec3 at) {
        step(cmd(weapon, at, BTN_AIM), 30);
        w->takeEvents();
        shooter().weaponReadyMs = 0;
        step(cmd(weapon, at, BTN_AIM | BTN_ATTACK));
        return w->takeEvents();
    }
};
const GameEvent* find(const std::vector<GameEvent>& v, EventType t) {
    for (const GameEvent& e : v) if (e.type == t) return &e;
    return nullptr;
}
}  // namespace

TEST(hitbox_zones) {
    float t = 0;
    const Vec3 ray{1000, 0, 0};
    CHECK(tracePlayerHit({-500, 52, 0}, ray, {}, false, t) == HitZone::Head);
    CHECK_NEAR(t, 0.4935, 1e-4);
    CHECK(tracePlayerHit({-500, 58, 0}, ray, {}, false, t) == HitZone::Head);   // the top of the visible head counts
    CHECK(tracePlayerHit({-500, 30, 0}, ray, {}, false, t) == HitZone::Body);
    CHECK(tracePlayerHit({-500, 3, 0}, ray, {}, false, t) == HitZone::Body);
    CHECK(tracePlayerHit({-500, 52, 11}, ray, {}, false, t) == HitZone::None);  // beside the head, over the shoulder
    CHECK(tracePlayerHit({-500, 61, 0}, ray, {}, false, t) == HitZone::None);   // over the head
    CHECK(tracePlayerHit({-500, 30, 16}, ray, {}, false, t) == HitZone::None);
    // a rising shot at the face clips the edge of the wide body volume but is still a headshot
    CHECK(tracePlayerHit({-100, 12, 0}, Vec3{100, 40, 0} * 2.0f, {}, false, t) == HitZone::Head);
    // straight down onto the head, and up through the feet
    CHECK(tracePlayerHit({0, 200, 0}, {0, -300, 0}, {}, false, t) == HitZone::Head);
    CHECK(tracePlayerHit({0, -100, 0}, {0, 300, 0}, {}, false, t) == HitZone::Body);
    // crouching lowers both zones
    CHECK(tracePlayerHit({-500, 35, 0}, ray, {}, true, t) == HitZone::Head);
    CHECK(tracePlayerHit({-500, 52, 0}, ray, {}, true, t) == HitZone::None);
    CHECK(tracePlayerHit({-500, 20, 0}, ray, {}, true, t) == HitZone::Body);
}

TEST(server_scores_body_and_head_hits) {
    const WeaponDef& d = weaponDef(WP_SNIPER);
    {
        Range r;
        auto ev = r.shoot(WP_SNIPER, {400, 30, 0});
        const GameEvent *shot = find(ev, EventType::Shot), *hit = find(ev, EventType::Hit);
        CHECK(shot && shot->b == SHOT_PLAYER && !(shot->flags & EVF_HEADSHOT));
        CHECK(hit && hit->c == d.damage && !(hit->flags & EVF_HEADSHOT));
        CHECK(r.target().alive && r.target().health == 100 - d.damage);
    }
    {
        Range r;
        r.target().armor = 100;  // even plating does not save a full-health player
        auto ev = r.shoot(WP_SNIPER, {400, 52, 0});
        const GameEvent *hit = find(ev, EventType::Hit), *kill = find(ev, EventType::Kill);
        CHECK(hit && (hit->flags & EVF_HEADSHOT) && hit->c == (int)std::lround(d.damage * d.headMul));
        CHECK(kill && (kill->flags & EVF_HEADSHOT) && kill->c == WP_SNIPER && kill->b == r.b);
        CHECK(!r.target().alive);
    }
    {
        Range r;
        auto ev = r.shoot(WP_SNIPER, {400, 53, 12});
        CHECK(!find(ev, EventType::Hit));
        CHECK(r.target().health == 100);
    }
}

TEST(armor_absorbs_half_without_rounding_up) {
    Range r;
    r.target().armor = 50;
    r.shoot(WP_NOISE, {400, 30, 0});
    const int dmg = weaponDef(WP_NOISE).damage;
    CHECK(r.target().armor == 50 - dmg / 2);
    CHECK(r.target().health == 100 - (dmg - dmg / 2));
}

TEST(automatics_kill_without_emptying_the_magazine) {
    for (int weapon : {WP_NOISE, WP_STATIC_RIFLE, WP_CUTTER}) {
        // theoretical: full health, every bullet a body hit
        int need = (100 + weaponDef(weapon).damage - 1) / weaponDef(weapon).damage;
        CHECK(need <= 8);
        CHECK(need >= 4);  // still a fight, not a one-tap
        // practical: sustained fire from the hip at 250 units, spread and bloom included
        Range r(250);
        r.step(r.cmd(weapon, {250, 30, 0}, 0), 30);
        int before = r.shooter().ammo[weapon], ticks = 0;
        while (r.target().alive && ticks++ < 180) r.step(r.cmd(weapon, {250, 30, 0}, BTN_ATTACK));
        int used = before - r.shooter().ammo[weapon];
        fprintf(stderr, "    %s: %d rounds, %.2f s\n", weaponDef(weapon).name, used, ticks / kTickRate);
        CHECK(!r.target().alive);
        CHECK(used <= 14);
    }
}

TEST(aimed_shots_follow_the_sent_view_angles) {
    for (int weapon : {WP_NOISE, WP_SNIPER}) {
        float worstAimed = 0, worstHip = 0;
        for (int mode = 0; mode < 2; ++mode) {
            Range r;
            r.target().pm.origin = {0, 0, 2000};
            uint8_t aim = mode ? BTN_AIM : 0;
            UserCmd c;
            c.weapon = (uint8_t)weapon;
            c.yaw = 37;
            c.pitch = 21;
            c.buttons = aim;
            r.step(c, 30);
            for (int i = 0; i < 15; ++i) {
                r.w->takeEvents();
                r.shooter().weaponReadyMs = 0;
                c.buttons = aim | BTN_ATTACK;
                r.step(c);
                auto ev = r.w->takeEvents();
                const GameEvent* s = find(ev, EventType::Shot);
                CHECK(s != nullptr);
                if (!s) continue;
                CHECK(length(s->p0 - r.shooter().eye()) < 0.01f);  // from the eye, where the camera is
                float off = length(normalize(s->p1 - s->p0) - anglesToForward(37, 21));
                (mode ? worstAimed : worstHip) = std::max(mode ? worstAimed : worstHip, off);
            }
        }
        fprintf(stderr, "    %s: hip %.4f rad, aimed %.4f rad\n", weaponDef(weapon).name, worstHip, worstAimed);
        CHECK(worstAimed <= weaponDef(weapon).adsSpread + 1e-4f);
        CHECK(worstHip > worstAimed * 2);
    }
}

TEST(lag_compensation_clamps_future_view_times) {
    Range r;
    // the target was at z=0 until now and has just moved well clear
    r.step(r.cmd(WP_SNIPER, {400, 30, 0}, BTN_AIM), 30);
    for (int i = 0; i < 6; ++i) { r.target().pm.origin = {400, 0, 200}; r.step(r.cmd(WP_SNIPER, {400, 30, 0}, BTN_AIM)); }
    UserCmd c = r.cmd(WP_SNIPER, {400, 30, 0}, BTN_AIM | BTN_ATTACK);
    c.viewTimeMs = r.w->timeMs() + 5000;  // a fast clock must not buy a 300 ms rewind
    r.shooter().weaponReadyMs = 0;
    r.w->runPlayerCmd(r.a, c);
    CHECK(r.target().health == 100);
    c.viewTimeMs = r.w->timeMs() - 200;  // an honest delay still is compensated
    r.shooter().weaponReadyMs = 0;
    r.w->runPlayerCmd(r.a, c);
    CHECK(r.target().health < 100);
}

TEST(empty_weapon_falls_back_while_firing) {
    Range r;
    r.target().pm.origin = {0, 0, 2000};
    UserCmd c = r.cmd(WP_SNIPER, {400, 30, 0}, 0);
    r.step(c, 20);
    r.shooter().ammo[WP_SNIPER] = 0;
    c.buttons = BTN_ATTACK;  // the client still asks for the empty weapon
    r.step(c, 60);
    CHECK(r.shooter().weapon == WP_NOISE);
    CHECK(r.shooter().ammo[WP_NOISE] < weaponDef(WP_NOISE).maxAmmo);
    c.buttons = 0;
    r.step(c, 20);
    CHECK(r.shooter().weapon == WP_SNIPER);  // selecting it on purpose stays possible
}

TEST(weapon_cycling_skips_missing_and_wraps) {
    const unsigned mask = (1 << WP_NOISE) | (1 << WP_SNIPER) | (1 << WP_CUTTER);
    CHECK(cycleWeapon(WP_NOISE, mask, 1) == WP_SNIPER);
    CHECK(cycleWeapon(WP_SNIPER, mask, 1) == WP_CUTTER);
    CHECK(cycleWeapon(WP_CUTTER, mask, 1) == WP_NOISE);
    CHECK(cycleWeapon(WP_NOISE, mask, -1) == WP_CUTTER);
    CHECK(cycleWeapon(WP_CUTTER, mask, -1) == WP_SNIPER);
    CHECK(cycleWeapon(WP_NOISE, 1 << WP_NOISE, 1) == WP_NOISE);
    CHECK(cycleWeapon(WP_NOISE, 1 << WP_NOISE, -1) == WP_NOISE);
}

TEST(wheel_changes_weapon_exactly_once) {
    const int keys[WP_COUNT] = {30, 31, 32, 33, 34};
    const unsigned all = (1 << WP_COUNT) - 1;
    CHECK(wheelWeapon(false, keys, 20, false, WP_NOISE, all) == WP_LAUNCHER);
    CHECK(wheelWeapon(true, keys, 20, false, WP_NOISE, all) == WP_CUTTER);
    // bound to a slot: that weapon, without an extra step; a missing weapon changes nothing
    const int slot[WP_COUNT] = {30, 31, kBindWheelUp, 33, 34};
    CHECK(wheelWeapon(true, slot, 20, false, WP_NOISE, all) == WP_SNIPER);
    CHECK(wheelWeapon(true, slot, 20, false, WP_NOISE, 1 << WP_NOISE) == WP_NOISE);
    CHECK(wheelWeapon(false, slot, 20, false, WP_NOISE, all) == WP_LAUNCHER);
    // NEXT WEAPON on either direction goes forward there and backward on the other
    CHECK(wheelWeapon(true, keys, kBindWheelUp, false, WP_NOISE, all) == WP_LAUNCHER);
    CHECK(wheelWeapon(false, keys, kBindWheelUp, false, WP_NOISE, all) == WP_CUTTER);
    CHECK(wheelWeapon(false, keys, kBindWheelDown, false, WP_NOISE, all) == WP_LAUNCHER);
    CHECK(wheelWeapon(true, keys, 20, true, WP_SNIPER, all) == WP_SNIPER);  // wheel used for e.g. jump
}

TEST(mouse_2_is_the_right_button) {
    const int sdlLeft = 1, sdlMiddle = 2, sdlRight = 3;
    CHECK(mouseNumber(sdlLeft) == 1);
    CHECK(mouseNumber(sdlRight) == 2);
    CHECK(mouseNumber(sdlMiddle) == 3);
    for (int b = 1; b <= 5; ++b) CHECK(mouseNumber(mouseNumber(b)) == b);
}

TEST(wheel_notches_accumulate) {
    WheelNotches n;
    CHECK(n.add(1) == 1);
    CHECK(n.add(-2) == -2);
    int sum = 0;
    for (int i = 0; i < 8; ++i) sum += n.add(0.25f);
    CHECK(sum == 2);
    n.add(0.75f);
    CHECK(n.add(-0.5f) == 0);  // reversing discards the partial notch
    CHECK(n.add(-0.5f) == -1);
}

TEST(rig_speed_is_frame_rate_independent) {
    RigAnim slow, fast;
    Vec3 v{250, 0, 60};
    for (int i = 0; i < 30 * 2; ++i) slow.update(1 / 30.0f, v, 10, true, false);
    for (int i = 0; i < 144 * 2; ++i) fast.update(1 / 144.0f, v, 10, true, false);
    CHECK_NEAR(slow.phase, fast.phase, 0.01);
    CHECK_NEAR(slow.fwd, fast.fwd, 0.001);
    CHECK_NEAR(slow.side, fast.side, 0.001);
    for (int i = 0; i < 3; ++i) slow.update(1 / 30.0f, {}, 10, true, true);
    for (int i = 0; i < 15; ++i) fast.update(1 / 150.0f, {}, 10, true, true);
    CHECK_NEAR(slow.crouch, fast.crouch, 0.001);
}

TEST(rig_bends_knees_idles_and_stays_inside_the_hitboxes) {
    auto kneeAngle = [](const RigPose& p, int i) {
        Vec3 thigh{p.thigh[i].at(1, 0), p.thigh[i].at(1, 1), p.thigh[i].at(1, 2)};
        Vec3 shin{p.shin[i].at(1, 0), p.shin[i].at(1, 1), p.shin[i].at(1, 2)};
        return std::acos(clampf(dot(thigh, shin), -1, 1)) * kRad2Deg;
    };
    RigAnim run;
    float lo[2] = {180, 180}, hi[2] = {0, 0}, apart = 0;
    for (int i = 0; i < 120; ++i) {
        run.update(1 / 60.0f, {320, 0, 0}, 0, true, false);
        RigPose p = poseRig(run, 0, i / 60.0f, 0.3f);
        float k[2] = {kneeAngle(p, 0), kneeAngle(p, 1)};
        for (int l = 0; l < 2; ++l) { lo[l] = std::min(lo[l], k[l]); hi[l] = std::max(hi[l], k[l]); }
        apart = std::max(apart, std::fabs(k[0] - k[1]));
    }
    CHECK(hi[0] - lo[0] > 25 && hi[1] - lo[1] > 25);  // each knee works through a real range...
    CHECK(apart > 20);                                // ...and the legs alternate

    // standing still: visible but small movement, feet planted
    RigAnim still;
    RigPose first = poseRig(still, 0, 0, 0.3f);
    float sway = 0, slide = 0;
    const Vec3 ankle{0, -rig::kShin, 0}, crown{0, 58, 0};
    for (int i = 0; i < 600; ++i) {
        RigPose p = poseRig(still, 0, i / 60.0f, 0.3f);
        sway = std::max(sway, length(p.head.transformPoint(crown) - first.head.transformPoint(crown)));
        slide = std::max(slide, length(p.shin[0].transformPoint(ankle) - first.shin[0].transformPoint(ankle)));
    }
    CHECK(sway > 0.2f && sway < 3.0f);
    CHECK(slide < 0.3f);

    // the visible head lies in the head volume in every stance and view pitch
    for (int crouched = 0; crouched < 2; ++crouched)
        for (float speed : {0.0f, 320.0f})
            for (float pitch : {-60.0f, 0.0f, 60.0f}) {
                RigAnim a;
                for (int i = 0; i < 90; ++i) a.update(1 / 60.0f, {speed * (crouched ? 0.37f : 1.0f), 0, 0}, 0, true, crouched);
                Vec3 c = poseRig(a, pitch, 1.0f, 0.3f).head.transformPoint({0, 52.5f, 0});
                AABB head = playerHitboxes({}, crouched).head;
                CHECK(head.contains(c));
            }
}
