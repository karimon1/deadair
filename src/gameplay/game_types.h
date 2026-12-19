// DEAD AIR - shared gameplay constants: weapons, items, materials, match rules.
#pragma once

#include <cstdint>

namespace da {

constexpr int kMaxPlayers = 16;
constexpr int kMaxNameLen = 16;
constexpr uint16_t kProtocolVersion = 5;
constexpr uint16_t kDefaultPort = 27960;

// ---------------------------------------------------------------- weapons
enum Weapon : uint8_t {
    WP_NOISE = 0,        // DROPOUT: red-dot carbine, starting weapon
    WP_LAUNCHER = 1,     // BLACKOUT: splash projectile, enables mortar-jumps
    WP_SNIPER = 2,       // SIGNOFF: scoped bolt-action rifle
    WP_STATIC_RIFLE = 3, // HARDLINE: full-size automatic rifle
    WP_CUTTER = 4,       // CROSSTALK: compact, fast automatic
    WP_COUNT
};

struct WeaponDef {
    const char* name;
    int refireMs;
    int damage;         // body hit
    float headMul;      // headshot damage multiplier (hitscan)
    int maxAmmo;
    int startAmmo;
    int pickupAmmo;     // ammo granted by weapon pickup / ammo box
    float spread;       // radians (hitscan), fired from the hip
    float adsSpread;    // radians, fully aimed (only used when adsZoom > 1)
    float range;
    float adsZoom;      // magnification when aiming; 1 = the weapon has no optic
};

inline const WeaponDef& weaponDef(int w) {
    static const WeaponDef defs[WP_COUNT] = {
        {"DROPOUT", 100, 15, 2.0f, 200, 100, 50, 0.022f, 0.0025f, 4096.0f, 2.2f},
        {"BLACKOUT", 800, 100, 1.0f, 30, 0, 10, 0.0f, 0.0f, 0.0f, 1.0f},
        {"SIGNOFF", 1300, 80, 2.5f, 20, 0, 6, 0.045f, 0.0f, 8192.0f, 4.5f},
        {"HARDLINE", 100, 21, 2.0f, 180, 0, 45, 0.014f, 0.014f, 4096.0f, 1.0f},
        {"CROSSTALK", 75, 15, 2.0f, 240, 0, 60, 0.026f, 0.026f, 3072.0f, 1.0f},
    };
    return defs[w < 0 || w >= WP_COUNT ? 0 : w];
}
inline bool weaponHasOptic(int w) { return weaponDef(w).adsZoom > 1.0f; }

constexpr float kAimTimeMs = 180.0f;       // hip to fully aimed
constexpr float kArmorAbsorb = 0.5f;       // share of damage taken by armor while it lasts

// Next owned weapon from `current` in direction `dir` (+1/-1), wrapping around. Weapons missing
// from `mask` are skipped; returns `current` when nothing else is owned.
inline int cycleWeapon(int current, unsigned mask, int dir) {
    for (int i = 1; i < WP_COUNT; ++i) {
        int w = ((current + dir * i) % WP_COUNT + WP_COUNT) % WP_COUNT;
        if (mask & (1u << w)) return w;
    }
    return current;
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
    IT_SNIPER,
    IT_AMMO_LAUNCHER,
    IT_AMMO_SNIPER,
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
        {"launcher", "BLACKOUT", 5000},  {"sniper", "SIGNOFF", 5000},
        {"ammo_launcher", "BLACKOUT SHELLS", 15000}, {"ammo_sniper", "SIGNOFF ROUNDS", 15000},
        {"ammo_noise", "DROPOUT ROUNDS", 15000},
        {"static_rifle", "HARDLINE", 5000}, {"shortwave_carbine", "CROSSTALK", 5000},
        {"ammo_static", "HARDLINE ROUNDS", 15000}, {"ammo_shortwave", "CROSSTALK ROUNDS", 15000},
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
