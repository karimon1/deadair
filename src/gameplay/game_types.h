// DEAD AIR - shared gameplay constants: weapons, items, materials, match rules.
#pragma once

#include <cstdint>

namespace da {

constexpr int kMaxPlayers = 16;
constexpr int kMaxNameLen = 16;
constexpr uint16_t kProtocolVersion = 4;
constexpr uint16_t kDefaultPort = 27960;

// ---------------------------------------------------------------- weapons
enum Weapon : uint8_t {
    WP_NOISE = 0,     // "NOISE CARBINE": rapid hitscan, starting weapon
    WP_LAUNCHER = 1,  // "SIGNAL MORTAR": splash projectile, enables mortar-jumps
    WP_RIFLE = 2,     // "BROADCAST RIFLE": instant beam, long refire
    WP_STATIC_RIFLE = 3, // AK-derived full-size automatic rifle
    WP_CUTTER = 4,       // compact AK-derived carbine
    WP_COUNT
};

struct WeaponDef {
    const char* name;
    const char* shortName;
    int refireMs;
    int damage;
    int maxAmmo;
    int startAmmo;
    int pickupAmmo;   // ammo granted by weapon pickup / ammo box
    float spread;     // radians (hitscan)
    float range;
};

inline const WeaponDef& weaponDef(int w) {
    static const WeaponDef defs[WP_COUNT] = {
        {"NOISE CARBINE", "NOISE", 100, 8, 200, 100, 50, 0.022f, 4096.0f},
        {"SIGNAL MORTAR", "MORTAR", 800, 100, 30, 0, 10, 0.0f, 0.0f},
        {"BROADCAST RIFLE", "RIFLE", 1300, 80, 20, 0, 6, 0.0f, 8192.0f},
        {"STATIC RIFLE", "STATIC", 100, 15, 180, 0, 45, 0.014f, 4096.0f},
        {"SHORTWAVE CARBINE", "SHORT", 75, 10, 240, 0, 60, 0.026f, 3072.0f},
    };
    return defs[w < 0 || w >= WP_COUNT ? 0 : w];
}

constexpr float kRocketSpeed = 900.0f;
constexpr float kRocketSplashRadius = 120.0f;
constexpr int kRocketSplashDamage = 100;
constexpr float kRocketKnockback = 5.0f;     // velocity (u/s) per point of splash damage
constexpr float kSelfDamageScale = 0.5f;

// ---------------------------------------------------------------- items
enum ItemType : uint8_t {
    IT_HEALTH = 0,     // +25 (to 100)
    IT_MEGA,           // +100 (to 200)
    IT_ARMOR,          // +50 armor
    IT_SHARD,          // +5 armor
    IT_LAUNCHER,
    IT_RIFLE,
    IT_AMMO_LAUNCHER,
    IT_AMMO_RIFLE,
    IT_AMMO_NOISE,
    IT_STATIC_RIFLE,
    IT_SHORTWAVE_CARBINE,
    IT_AMMO_STATIC,
    IT_AMMO_SHORTWAVE,
    IT_COUNT
};

struct ItemDef {
    const char* mapName;
    const char* label;
    int respawnMs;
};

inline const ItemDef& itemDef(int t) {
    static const ItemDef defs[IT_COUNT] = {
        {"health", "VITAL FLUID", 20000},     {"mega", "MEGA DOSE", 35000},
        {"armor", "CORPORATE ARMOR", 25000},  {"shard", "PLATE", 15000},
        {"launcher", "SIGNAL MORTAR", 5000},  {"rifle", "BROADCAST RIFLE", 5000},
        {"ammo_launcher", "MORTAR SHELLS", 15000}, {"ammo_rifle", "RIFLE CELLS", 15000},
        {"ammo_noise", "NOISE MAG", 15000},
        {"static_rifle", "STATIC RIFLE", 5000}, {"shortwave_carbine", "SHORTWAVE CARBINE", 5000},
        {"ammo_static", "STATIC ROUNDS", 15000}, {"ammo_shortwave", "SHORTWAVE ROUNDS", 15000},
    };
    return defs[t < 0 || t >= IT_COUNT ? 0 : t];
}

// ---------------------------------------------------------------- materials
// Material ids referenced by map files (by name) and the renderer's procedural texture set.
enum Material : uint8_t {
    MAT_CONCRETE = 0,
    MAT_TILE_GREEN,
    MAT_CEILING,
    MAT_CARPET,
    MAT_GRATE,
    MAT_HAZARD,
    MAT_WOODPANEL,
    MAT_RUST,
    MAT_CRTWALL,
    MAT_LIGHTPANEL,
    MAT_SLUDGE,
    MAT_SKY,
    MAT_TILE_BLUE,
    MAT_BLOCK,
    MAT_POSTER,
    MAT_PADMAT,
    MAT_CHECKER,
    MAT_DRYWALL,
    MAT_COUNT
};

inline const char* materialName(int m) {
    static const char* names[MAT_COUNT] = {"concrete", "tile_green", "ceiling", "carpet", "grate", "hazard",
                                           "woodpanel", "rust", "crtwall", "lightpanel", "sludge", "sky",
                                           "tile_blue", "block", "poster", "padmat", "checker", "drywall"};
    return (m >= 0 && m < MAT_COUNT) ? names[m] : "concrete";
}

// ---------------------------------------------------------------- match
enum class MatchState : uint8_t { Warmup = 0, Live = 1, Intermission = 2 };

constexpr int kWarmupMs = 4000;
constexpr int kIntermissionMs = 9000;
constexpr int kRespawnDelayMs = 1500;
constexpr int kForceRespawnMs = 5000;
constexpr int kSpawnProtectMs = 1200;

// Bot difficulty labels (1..5)
inline const char* botSkillName(int s) {
    static const char* n[] = {"INTERN", "TECHNICIAN", "PRODUCER", "EXECUTIVE", "THE NETWORK"};
    return n[s < 1 ? 0 : (s > 5 ? 4 : s - 1)];
}

}  // namespace da
