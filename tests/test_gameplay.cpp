// Gameplay rules, map content and bot tests.
#include <functional>
#include <set>

#include "bots/bot.h"
#include "bots/navgraph.h"
#include "gameplay/game_world.h"
#include "test_framework.h"

using namespace da;

namespace {
std::shared_ptr<MapData> arena() {
    std::string err;
    auto m = loadMap("sublevel9", err);
    if (!m) fprintf(stderr, "map error: %s\n", err.c_str());
    return m;
}

std::shared_ptr<MapData> flatMap() {
    std::string err;
    return parseMap(
        "box -2048 -32 -2048 2048 0 2048 concrete\n"
        "spawn 0 1 0 0\nspawn 500 1 0 180\n"
        "item health 0 0 300\n",
        err);
}
}  // namespace

TEST(arena_loads_and_spawns_are_valid) {
    auto m = arena();
    CHECK(m != nullptr);
    if (!m) return;
    CHECK(m->spawns.size() >= 8);
    CHECK(m->items.size() <= 64);
    for (const MapSpawn& s : m->spawns) {
        TraceResult tr = m->collision.trace(s.pos, s.pos, kPlayerMins, kPlayerMaxs, MASK_PLAYER);
        CHECK(!tr.startSolid);
        // must land on something within a short fall
        PlayerMove pm;
        pm.origin = s.pos;
        UserCmd c;
        MoveParams p;
        for (int i = 0; i < 30; ++i) pmove(pm, c, m->collision, p);
        CHECK(pm.flags & PMF_ON_GROUND);
        CHECK(std::fabs(pm.origin.y - s.pos.y) < 4.0f);
    }
}

TEST(arena_items_reachable_by_nav) {
    auto m = arena();
    if (!m) return;
    NavGraph nav;
    MoveParams p;
    nav.build(*m, p);
    CHECK(nav.nodes().size() > 300);
    int start = nav.nearestNode(m->spawns[0].pos);
    CHECK(start >= 0);
    int reachable = 0;
    for (const MapItem& it : m->items) {
        int n = nav.nearestNode(it.pos, 128.0f);
        if (n >= 0 && !nav.findPath(start, n).empty()) ++reachable;
        else fprintf(stderr, "    item %s at %.0f %.0f %.0f unreachable\n", itemDef(it.type).mapName, it.pos.x, it.pos.y, it.pos.z);
    }
    CHECK(reachable == (int)m->items.size());
}

TEST(jump_pad_lands_on_mega_platform) {
    auto m = arena();
    if (!m) return;
    PlayerMove pm;
    pm.origin = {240, 4.5f, 0};
    UserCmd c;
    MoveParams p;
    bool launched = false;
    for (int i = 0; i < 240; ++i) {
        launched |= pmove(pm, c, m->collision, p).padLaunched;
        if (launched && i > 20 && (pm.flags & PMF_ON_GROUND)) break;
    }
    CHECK(launched);
    CHECK_NEAR(pm.origin.y, 192.0, 2.0);
    CHECK(std::fabs(pm.origin.x) < 96 && std::fabs(pm.origin.z) < 96);
}

TEST(hitscan_damage_and_frag) {
    GameWorld w(flatMap(), 1);
    int a = w.addPlayer("A", false), b = w.addPlayer("B", false);
    auto& P = w.players();
    // let warmup pass
    for (int i = 0; i < (int)(kWarmupMs / 1000.0f * kTickRate) + 5; ++i) w.tick();
    CHECK(w.matchState() == MatchState::Live);  // (match start respawns everyone)
    P[a].pm.origin = {0, 0, 0};
    P[b].pm.origin = {400, 0, 0};
    P[a].spawnProtectMs = P[b].spawnProtectMs = 0;
    P[a].hasWeapon[WP_SNIPER] = true;
    P[a].ammo[WP_SNIPER] = 10;
    for (int i = 0; i < 30; ++i) w.tick();  // build lag-comp history
    UserCmd c;
    c.yaw = 0;
    c.weapon = WP_SNIPER;
    c.buttons = BTN_ATTACK | BTN_AIM;
    c.viewTimeMs = w.timeMs();
    P[a].weaponReadyMs = 0;
    // switch, raise the scope, fire
    c.buttons = BTN_AIM;
    for (int i = 0; i < 15; ++i) { w.runPlayerCmd(a, c); w.tick(); }
    c.buttons = BTN_ATTACK | BTN_AIM;
    for (int i = 0; i < 20; ++i) { w.runPlayerCmd(a, c); w.tick(); }
    CHECK(P[b].health < 100);
    CHECK(P[a].ammo[WP_SNIPER] < 10);
    P[b].health = 10;
    P[a].weaponReadyMs = 0;
    for (int i = 0; i < 5; ++i) { w.runPlayerCmd(a, c); w.tick(); }
    CHECK(!P[b].alive);
    CHECK(P[a].frags == 1);
    CHECK(P[b].deaths == 1);
}

TEST(rocket_jump_self_knockback) {
    GameWorld w(flatMap(), 2);
    int a = w.addPlayer("A", false);
    auto& P = w.players();
    for (int i = 0; i < 300; ++i) w.tick();
    P[a].pm.origin = {0, 0, 0};
    P[a].hasWeapon[WP_LAUNCHER] = true;
    P[a].ammo[WP_LAUNCHER] = 5;
    P[a].spawnProtectMs = 0;
    UserCmd c;
    c.pitch = -89;
    c.weapon = WP_LAUNCHER;
    for (int i = 0; i < 40; ++i) { w.runPlayerCmd(a, c); w.tick(); }  // weapon switch + spawn refire delay
    c.buttons = BTN_ATTACK | BTN_JUMP;
    float maxVy = 0;
    for (int i = 0; i < 20; ++i) {
        w.runPlayerCmd(a, c);
        w.tick();
        c.buttons = BTN_JUMP;
        maxVy = std::max(maxVy, P[a].pm.velocity.y);
    }
    CHECK(maxVy > 400.0f);        // blast lifted the player above a normal jump
    CHECK(P[a].health < 100);     // self damage applies...
    CHECK(P[a].health > 40);      // ...but halved
}

TEST(item_pickup_and_respawn) {
    GameWorld w(flatMap(), 3);
    int a = w.addPlayer("A", false);
    auto& P = w.players();
    P[a].health = 50;
    P[a].pm.origin = {0, 0, 300};
    UserCmd c;
    w.runPlayerCmd(a, c);
    CHECK(P[a].health == 75);
    CHECK(!w.items()[0].available);
    for (int i = 0; i < (int)(itemDef(IT_HEALTH).respawnMs / 1000.0f * kTickRate) + 2; ++i) w.tick();
    CHECK(w.items()[0].available);
}

TEST(automatic_weapon_items_unlock_and_refill) {
    std::string err;
    auto m = parseMap("box -2048 -32 -2048 2048 0 2048 concrete\nspawn 0 1 0 0\n"
                      "item static_rifle 0 0 300\nitem ammo_shortwave 0 0 500\n", err);
    CHECK(m != nullptr);
    if (!m) return;
    GameWorld w(m, 70);
    int a = w.addPlayer("A", false);
    auto& p = w.players()[a];
    p.pm.origin = {0, 0, 300};
    UserCmd cmd;
    w.runPlayerCmd(a, cmd);
    CHECK(p.hasWeapon[WP_STATIC_RIFLE]);
    CHECK(p.ammo[WP_STATIC_RIFLE] == weaponDef(WP_STATIC_RIFLE).pickupAmmo);
    p.hasWeapon[WP_CUTTER] = true;
    p.pm.origin = {0, 0, 500};
    w.runPlayerCmd(a, cmd);
    CHECK(p.ammo[WP_CUTTER] == weaponDef(WP_CUTTER).pickupAmmo);
}

TEST(bots_play_a_match) {
    auto m = arena();
    if (!m) return;
    GameWorld w(m, 9);
    MatchRules r;
    r.timeLimitSec = 600;
    r.fragLimit = 0;
    w.setRules(r);
    NavGraph nav;
    nav.build(*m, w.moveParams());
    std::vector<std::unique_ptr<Bot>> bots;
    for (int i = 0; i < 4; ++i) {
        int id = w.addPlayer(botName(i), true, 4);
        bots.push_back(std::make_unique<Bot>(id, 4, 100 + i));
    }
    w.restartMatch();
    std::set<int> visitedCells;
    for (int t = 0; t < 60 * 90; ++t) {
        for (auto& b : bots) w.runPlayerCmd(b->playerId(), b->think(w, nav));
        w.tick();
        w.takeEvents();
        for (auto& b : bots) {
            const Player& p = w.players()[b->playerId()];
            CHECK(isFinite(p.pm.origin));
            visitedCells.insert(((int)std::floor(p.pm.origin.x / 256) + 64) * 1000 + ((int)std::floor(p.pm.origin.z / 256) + 64));
        }
    }
    int frags = 0;
    for (auto& b : bots) frags += std::max(0, w.players()[b->playerId()].frags);
    fprintf(stderr, "    bots: %d frags in 90 s, %zu map cells visited\n", frags, visitedCells.size());
    CHECK(frags >= 3);
    CHECK(visitedCells.size() >= 12);
}

// ---------------------------------------------------------------- every shipped map
#include "core/fs.h"

namespace {
std::vector<std::string> shippedMaps() {
    std::vector<std::string> names;
    for (const std::string& f : fsListDir(fsDataPath("maps"), ".dam")) names.push_back(f.substr(0, f.size() - 4));
    return names;
}
}  // namespace

TEST(all_maps_load_with_valid_spawns) {
    auto names = shippedMaps();
    CHECK(names.size() >= 2);
    for (const std::string& n : names) {
        std::string err;
        auto m = loadMap(n, err);
        if (!m) fprintf(stderr, "    %s: %s\n", n.c_str(), err.c_str());
        CHECK(m != nullptr);
        if (!m) continue;
        CHECK(m->spawns.size() >= 8);
        CHECK(m->items.size() <= 64);
        for (const MapSpawn& s : m->spawns) {
            TraceResult tr = m->collision.trace(s.pos, s.pos, kPlayerMins, kPlayerMaxs, MASK_PLAYER);
            PlayerMove pm;
            pm.origin = s.pos;
            UserCmd c;
            MoveParams p;
            for (int i = 0; i < 30; ++i) pmove(pm, c, m->collision, p);
            bool ok = !tr.startSolid && (pm.flags & PMF_ON_GROUND) && std::fabs(pm.origin.y - s.pos.y) < 4.0f;
            if (!ok) fprintf(stderr, "    %s: bad spawn %.0f %.0f %.0f\n", n.c_str(), s.pos.x, s.pos.y, s.pos.z);
            CHECK(ok);
        }
    }
}

TEST(all_maps_items_reachable_from_every_spawn_area) {
    for (const std::string& n : shippedMaps()) {
        std::string err;
        auto m = loadMap(n, err);
        if (!m) continue;
        NavGraph nav;
        MoveParams p;
        nav.build(*m, p);
        int start = nav.nearestNode(m->spawns[0].pos);
        CHECK(start >= 0);
        // every item and every spawn must be connected to the first spawn
        for (const MapItem& it : m->items) {
            int node = nav.nearestNode(it.pos, 128.0f);
            bool ok = node >= 0 && !nav.findPath(start, node).empty();
            if (!ok) fprintf(stderr, "    %s: item %s at %.0f %.0f %.0f unreachable\n", n.c_str(), itemDef(it.type).mapName,
                             it.pos.x, it.pos.y, it.pos.z);
            CHECK(ok);
        }
        for (const MapSpawn& s : m->spawns) {
            int node = nav.nearestNode(s.pos, 128.0f);
            bool ok = node >= 0 && (node == start || !nav.findPath(node, start).empty());
            if (!ok) fprintf(stderr, "    %s: spawn %.0f %.0f %.0f cannot reach the rest\n", n.c_str(), s.pos.x, s.pos.y, s.pos.z);
            CHECK(ok);
        }
        fprintf(stderr, "    %s: %zu nav nodes\n", n.c_str(), nav.nodes().size());
    }
}

TEST(all_maps_jump_pads_lift_the_player) {
    for (const std::string& n : shippedMaps()) {
        std::string err;
        auto m = loadMap(n, err);
        if (!m) continue;
        for (const JumpPad& pad : m->pads) {
            PlayerMove pm;
            pm.origin = Vec3{(pad.box.mins.x + pad.box.maxs.x) * 0.5f, pad.box.mins.y + 1.0f, (pad.box.mins.z + pad.box.maxs.z) * 0.5f};
            pm.flags = PMF_ON_GROUND;
            UserCmd c;
            MoveParams p;
            float start = pm.origin.y;
            bool launched = false;
            for (int i = 0; i < 240; ++i) {
                pmove(pm, c, m->collision, p);
                if (!(pm.flags & PMF_ON_GROUND)) launched = true;
                if (launched && (pm.flags & PMF_ON_GROUND) && i > 10) break;
            }
            bool ok = launched && (pm.flags & PMF_ON_GROUND) && pm.origin.y > start + 40.0f;
            if (!ok) fprintf(stderr, "    %s: pad at %.0f %.0f landed at %.0f %.0f %.0f\n", n.c_str(), pm.origin.x, pm.origin.z,
                             pm.origin.x, pm.origin.y, pm.origin.z);
            CHECK(ok);
        }
    }
}
