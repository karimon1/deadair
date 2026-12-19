// DEAD AIR - model library: procedural character/weapon/item meshes built at startup, plus the
// prop library loaded from OBJ files in assets/models (falls back to procedural generation).
#pragma once

#include <map>
#include <memory>
#include <string>

#include "gameplay/game_types.h"
#include "renderer/mesh.h"

namespace da {

// First-person optic geometry (weapon model space), shared with the viewmodel placement code.
constexpr Vec3 kReflexCenter{4.0f, 6.6f, 0.0f};
constexpr float kReflexRadius = 1.8f;
constexpr Vec3 kScopeEyepiece{-4.0f, 5.6f, 0.0f};
// Barrel tip of each weapon model, indexed by Weapon.
constexpr Vec3 kMuzzle[WP_COUNT] = {{21, 0.8f, 0}, {17, 1, 0}, {39, 0.8f, 0}, {32, 0.9f, 0}, {20, 0.9f, 0}};

enum ModelId {
    MDL_TORSO = 0,
    MDL_HEAD,
    MDL_THIGH,
    MDL_SHIN,
    MDL_UPPER_ARM,
    MDL_FOREARM,
    MDL_WEAPON_NOISE,
    MDL_WEAPON_MORTAR,
    MDL_WEAPON_SNIPER,
    MDL_WEAPON_STATIC,
    MDL_WEAPON_SHORTWAVE,
    MDL_WEAPON_REFLEX_LENS,
    MDL_MUZZLE_FLASH,
    MDL_WEAPON_BOLT,
    MDL_ITEM_HEALTH,
    MDL_ITEM_MEGA,
    MDL_ITEM_ARMOR,
    MDL_ITEM_SHARD,
    MDL_ITEM_AMMO,
    MDL_ROCKET,
    MDL_COUNT
};

class ModelLibrary {
public:
    void build();
    void destroy();
    const GpuMesh& get(ModelId id) const { return models_[id]; }
    const GpuMesh* prop(const std::string& name);  // loads assets/models/<name>.obj on first use
    static ModelId weaponModel(int weapon) { return (ModelId)(MDL_WEAPON_NOISE + std::min(std::max(weapon, 0), WP_COUNT - 1)); }
    static ModelId itemModel(int item);

private:
    GpuMesh models_[MDL_COUNT];
    std::map<std::string, std::unique_ptr<GpuMesh>> props_;
};

}  // namespace da
