// Collision and movement physics tests.
#include "gameplay/map.h"
#include "physics/pmove.h"
#include "test_framework.h"

using namespace da;

namespace {
std::shared_ptr<MapData> testMap() {
    std::string err;
    auto m = parseMap(
        "box -2048 -32 -2048 2048 0 2048 concrete\n"     // big floor
        "box 200 0 -200 232 200 200 concrete\n"           // wall at x=200..232
        "box -100 0 -400 100 16 -300 concrete\n"          // 16 unit step
        "wedge -600 0 -100 -300 128 100 -x concrete\n"    // ramp rising toward -x
        "pad -50 0 400 50 16 500 0 700 0\n"
        "spawn 0 1 0 0\n",
        err);
    if (!m) fprintf(stderr, "map error: %s\n", err.c_str());
    return m;
}

void settle(PlayerMove& pm, const CollisionWorld& w, int ticks = 60) {
    UserCmd c;
    MoveParams p;
    for (int i = 0; i < ticks; ++i) pmove(pm, c, w, p);
}
}  // namespace

TEST(trace_ray_hits_wall) {
    auto m = testMap();
    CHECK(m != nullptr);
    TraceResult tr = m->collision.traceRay({0, 50, 0}, {400, 50, 0}, MASK_SHOT);
    CHECK(tr.hit());
    CHECK_NEAR(tr.endpos.x, 200.0, 0.2);
    CHECK_NEAR(tr.normal.x, -1.0, 1e-4);
}

TEST(trace_box_offsets_by_extents) {
    auto m = testMap();
    TraceResult tr = m->collision.trace({0, 10, 0}, {400, 10, 0}, kPlayerMins, kPlayerMaxs, MASK_PLAYER);
    CHECK(tr.hit());
    CHECK_NEAR(tr.endpos.x, 185.0, 0.3);  // wall at 200 minus half-width 15
}

TEST(trace_start_solid_detected) {
    auto m = testMap();
    TraceResult tr = m->collision.trace({210, 10, 0}, {210, 10, 0}, kPlayerMins, kPlayerMaxs, MASK_PLAYER);
    CHECK(tr.startSolid);
}

TEST(player_falls_and_lands) {
    auto m = testMap();
    PlayerMove pm;
    pm.origin = {0, 100, 0};
    settle(pm, m->collision, 120);
    CHECK(pm.flags & PMF_ON_GROUND);
    CHECK_NEAR(pm.origin.y, 0.0, 0.5);
}

TEST(wall_blocks_movement) {
    auto m = testMap();
    PlayerMove pm;
    pm.origin = {0, 0.5f, 0};
    settle(pm, m->collision, 10);
    UserCmd c;
    c.forward = 127;  // yaw 0 = +X, toward the wall
    MoveParams p;
    for (int i = 0; i < 240; ++i) pmove(pm, c, m->collision, p);
    CHECK(pm.origin.x < 185.5f);
    CHECK(pm.origin.x > 180.0f);
}

TEST(steps_up_small_ledges) {
    auto m = testMap();
    PlayerMove pm;
    pm.origin = {0, 0.5f, -200};
    settle(pm, m->collision, 10);
    UserCmd c;
    c.yaw = -90;  // toward -Z
    c.forward = 127;
    MoveParams p;
    for (int i = 0; i < 40; ++i) pmove(pm, c, m->collision, p);
    CHECK(pm.origin.z < -300.0f);
    CHECK_NEAR(pm.origin.y, 16.0, 1.0);
}

TEST(walks_up_ramp) {
    auto m = testMap();
    PlayerMove pm;
    pm.origin = {-250, 0.5f, 0};
    settle(pm, m->collision, 10);
    UserCmd c;
    c.yaw = 180;  // toward -X, up the ramp
    c.forward = 127;
    MoveParams p;
    for (int i = 0; i < 50; ++i) pmove(pm, c, m->collision, p);
    CHECK(pm.origin.y > 60.0f);
    CHECK(pm.flags & PMF_ON_GROUND);
}

TEST(jump_reaches_expected_height) {
    auto m = testMap();
    PlayerMove pm;
    pm.origin = {0, 0.5f, 0};
    settle(pm, m->collision, 10);
    UserCmd c;
    c.buttons = BTN_JUMP;
    MoveParams p;
    p.autoHop = false;
    float maxY = 0;
    for (int i = 0; i < 60; ++i) {
        pmove(pm, c, m->collision, p);
        maxY = std::max(maxY, pm.origin.y);
    }
    CHECK_NEAR(maxY, 45.5, 3.0);
}

TEST(strafe_jumping_gains_speed) {
    auto m = testMap();
    PlayerMove pm;
    pm.origin = {-1500, 0.5f, -1500};
    settle(pm, m->collision, 10);
    MoveParams p;
    UserCmd c;
    c.yaw = 45;
    c.forward = 127;
    for (int i = 0; i < 60; ++i) pmove(pm, c, m->collision, p);  // run up to ground speed
    float groundSpeed = std::sqrt(pm.velocity.x * pm.velocity.x + pm.velocity.z * pm.velocity.z);
    CHECK_NEAR(groundSpeed, 320.0, 5.0);
    // bunny hop: hold jump, strafe right, keep the view aligned with velocity
    c.forward = 0;
    c.right = 127;
    c.buttons = BTN_JUMP;
    for (int i = 0; i < 150; ++i) {
        c.yaw = std::atan2(pm.velocity.z, pm.velocity.x) * kRad2Deg;
        pmove(pm, c, m->collision, p);
    }
    float speed = std::sqrt(pm.velocity.x * pm.velocity.x + pm.velocity.z * pm.velocity.z);
    CHECK(speed > 420.0f);
}

TEST(friction_stops_player) {
    auto m = testMap();
    PlayerMove pm;
    pm.origin = {0, 0.5f, 0};
    pm.velocity = {300, 0, 0};
    settle(pm, m->collision, 60);
    CHECK(length(pm.velocity) < 1.0f);
}

TEST(jump_pad_launches) {
    auto m = testMap();
    PlayerMove pm;
    pm.origin = {0, 0.5f, 450};
    UserCmd c;
    MoveParams p;
    bool launched = false;
    for (int i = 0; i < 5; ++i) launched |= pmove(pm, c, m->collision, p).padLaunched;
    CHECK(launched);
    CHECK(pm.velocity.y > 500.0f);
}

TEST(pmove_deterministic) {
    auto m = testMap();
    PlayerMove a, b;
    a.origin = b.origin = {-100, 50, 100};
    MoveParams p;
    for (int i = 0; i < 300; ++i) {
        UserCmd c;
        c.yaw = (float)(i * 7 % 360);
        c.forward = (int8_t)((i % 3) * 60);
        c.right = (int8_t)(((i / 7) % 3 - 1) * 127);
        c.buttons = (i % 40 < 20) ? BTN_JUMP : 0;
        pmove(a, c, m->collision, p);
        pmove(b, c, m->collision, p);
    }
    CHECK(a.origin == b.origin);
    CHECK(a.velocity == b.velocity);
}

TEST(brush_windings_closed) {
    auto m = testMap();
    for (const Brush& b : m->collision.brushes()) {
        auto ws = brushWindings(b);
        int faces = 0;
        for (auto& w : ws)
            if (!w.empty()) ++faces;
        CHECK(faces == 6 || faces == 5);
    }
}
