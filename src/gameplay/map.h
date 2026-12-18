// DEAD AIR - arena map format (.dam text files) and loader.
//
// Lines (whitespace separated, '#' comments):
//   name "<title>"
//   ambient r g b               fog r g b density          sky r g b (sky tint)
//   box   x0 y0 z0 x1 y1 z1 MAT[/TOP[/BOTTOM]] [solid|clip|sludge|nodraw] [scale=S]
//   wedge x0 y0 z0 x1 y1 z1 +x|-x|+z|-z MAT[/TOP[/BOTTOM]] [flags]
//   light x y z r g b radius [steady|flicker|buzz|pulse]
//   spawn x y z yaw
//   item <type> x y z
//   pad x0 y0 z0 x1 y1 z1 vx vy vz
//   prop <model> x y z yaw scale
//   hurt x0 y0 z0 x1 y1 z1 dps
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/math.h"
#include "physics/collision.h"

namespace da {

struct MapBrushDef {
    bool wedge = false;
    int rise = 0;
    Vec3 mins, maxs;
    int matSide = 0, matTop = 0, matBottom = 0;
    uint32_t contents = CONTENTS_SOLID;
    bool visible = true;
    float texScale = 1.0f;
};

enum class LightStyle : uint8_t { Steady = 0, Flicker, Buzz, Pulse };

struct MapLight {
    Vec3 pos;
    Vec3 color;
    float radius = 300;
    LightStyle style = LightStyle::Steady;
};

struct MapSpawn {
    Vec3 pos;
    float yaw = 0;
};

struct MapItem {
    int type = 0;
    Vec3 pos;
};

struct MapProp {
    std::string model;
    Vec3 pos;
    float yaw = 0;
    float scale = 1;
};

struct MapHurt {
    AABB box;
    float dps = 20;
};

struct MapData {
    std::string name = "UNTITLED";
    std::string file;
    Vec3 ambient{0.08f, 0.08f, 0.08f};
    Vec3 fogColor{0.05f, 0.06f, 0.05f};
    float fogDensity = 0.0008f;
    Vec3 skyTint{0.4f, 0.5f, 0.3f};

    std::vector<MapBrushDef> brushDefs;
    std::vector<MapLight> lights;
    std::vector<MapSpawn> spawns;
    std::vector<MapItem> items;
    std::vector<JumpPad> pads;
    std::vector<MapProp> props;
    std::vector<MapHurt> hurts;

    CollisionWorld collision;  // built from brushDefs (index-aligned)
};

// Parses map text. On failure returns nullptr and fills `error`.
std::shared_ptr<MapData> parseMap(const std::string& text, std::string& error);
std::shared_ptr<MapData> loadMap(const std::string& name, std::string& error);  // maps/<name>.dam

}  // namespace da
