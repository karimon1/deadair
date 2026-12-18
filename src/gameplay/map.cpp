#include "gameplay/map.h"

#include <cstdlib>
#include <sstream>

#include "core/config.h"
#include "core/fs.h"
#include "core/log.h"
#include "gameplay/game_types.h"

namespace da {

namespace {
bool parseFloat(const std::string& s, float& out) {
    char* end = nullptr;
    out = strtof(s.c_str(), &end);
    return end != s.c_str() && *end == 0 && std::isfinite(out);
}

int materialByName(const std::string& n) {
    for (int i = 0; i < MAT_COUNT; ++i)
        if (n == materialName(i)) return i;
    return -1;
}

bool parseMaterials(const std::string& spec, MapBrushDef& b) {
    std::vector<std::string> parts;
    std::string cur;
    for (char ch : spec) {
        if (ch == '/') { parts.push_back(cur); cur.clear(); }
        else cur += ch;
    }
    parts.push_back(cur);
    if (parts.size() > 3) return false;
    int ids[3] = {0, 0, 0};
    for (size_t i = 0; i < parts.size() && i < 3; ++i) {
        ids[i] = materialByName(parts[i]);
        if (ids[i] < 0) return false;
    }
    b.matSide = ids[0];
    b.matTop = parts.size() > 1 ? ids[1] : ids[0];
    b.matBottom = parts.size() > 2 ? ids[2] : b.matTop;
    return true;
}
}  // namespace

std::shared_ptr<MapData> parseMap(const std::string& text, std::string& error) {
    auto map = std::make_shared<MapData>();
    std::istringstream in(text);
    std::string line;
    int lineNo = 0;
    auto fail = [&](const std::string& msg) {
        error = "line " + std::to_string(lineNo) + ": " + msg;
        return nullptr;
    };
    while (std::getline(in, line)) {
        ++lineNo;
        size_t hash = line.find('#');
        if (hash != std::string::npos) line = line.substr(0, hash);
        auto tok = splitWs(line);
        if (tok.empty()) continue;
        const std::string& cmd = tok[0];
        auto nums = [&](size_t from, size_t count, float* out) -> bool {
            if (tok.size() < from + count) return false;
            for (size_t i = 0; i < count; ++i)
                if (!parseFloat(tok[from + i], out[i])) return false;
            return true;
        };
        float v[9];
        if (cmd == "name") {
            if (tok.size() < 2) return fail("name needs a value");
            map->name = tok[1];
        } else if (cmd == "ambient" || cmd == "sky") {
            if (!nums(1, 3, v)) return fail("expected r g b");
            (cmd == "ambient" ? map->ambient : map->skyTint) = {v[0], v[1], v[2]};
        } else if (cmd == "fog") {
            if (!nums(1, 4, v)) return fail("expected r g b density");
            map->fogColor = {v[0], v[1], v[2]};
            map->fogDensity = v[3];
        } else if (cmd == "box" || cmd == "wedge") {
            MapBrushDef b;
            if (!nums(1, 6, v)) return fail("expected x0 y0 z0 x1 y1 z1");
            b.mins = vmin(Vec3{v[0], v[1], v[2]}, Vec3{v[3], v[4], v[5]});
            b.maxs = vmax(Vec3{v[0], v[1], v[2]}, Vec3{v[3], v[4], v[5]});
            if (b.maxs.x - b.mins.x < 0.5f || b.maxs.y - b.mins.y < 0.5f || b.maxs.z - b.mins.z < 0.5f)
                return fail("degenerate brush");
            size_t idx = 7;
            if (cmd == "wedge") {
                b.wedge = true;
                if (tok.size() <= idx) return fail("wedge needs direction");
                const std::string& d = tok[idx++];
                if (d == "+x") b.rise = 0;
                else if (d == "-x") b.rise = 1;
                else if (d == "+z") b.rise = 2;
                else if (d == "-z") b.rise = 3;
                else return fail("bad wedge direction " + d);
            }
            if (tok.size() <= idx) return fail("missing material");
            if (!parseMaterials(tok[idx++], b)) return fail("unknown material " + tok[idx - 1]);
            for (; idx < tok.size(); ++idx) {
                const std::string& f = tok[idx];
                if (f == "solid") b.contents = CONTENTS_SOLID;
                else if (f == "clip") { b.contents = CONTENTS_PLAYERCLIP; b.visible = false; }
                else if (f == "sludge") b.contents = CONTENTS_SLUDGE;
                else if (f == "nodraw") b.visible = false;
                else if (f.rfind("scale=", 0) == 0) {
                    float s;
                    if (!parseFloat(f.substr(6), s) || s <= 0) return fail("bad scale");
                    b.texScale = s;
                } else return fail("unknown flag " + f);
            }
            map->brushDefs.push_back(b);
        } else if (cmd == "light") {
            MapLight l;
            if (!nums(1, 7, v)) return fail("expected x y z r g b radius");
            l.pos = {v[0], v[1], v[2]};
            l.color = {v[3], v[4], v[5]};
            l.radius = std::max(1.0f, v[6]);
            if (tok.size() > 8) {
                if (tok[8] == "flicker") l.style = LightStyle::Flicker;
                else if (tok[8] == "buzz") l.style = LightStyle::Buzz;
                else if (tok[8] == "pulse") l.style = LightStyle::Pulse;
            }
            map->lights.push_back(l);
        } else if (cmd == "spawn") {
            if (!nums(1, 4, v)) return fail("expected x y z yaw");
            map->spawns.push_back({{v[0], v[1], v[2]}, v[3]});
        } else if (cmd == "item") {
            if (tok.size() < 5 || !nums(2, 3, v)) return fail("expected item type x y z");
            int type = -1;
            for (int i = 0; i < IT_COUNT; ++i)
                if (tok[1] == itemDef(i).mapName) type = i;
            if (type < 0) return fail("unknown item " + tok[1]);
            map->items.push_back({type, {v[0], v[1], v[2]}});
        } else if (cmd == "pad") {
            if (!nums(1, 9, v)) return fail("expected pad box + velocity");
            JumpPad p;
            p.box.mins = vmin(Vec3{v[0], v[1], v[2]}, Vec3{v[3], v[4], v[5]});
            p.box.maxs = vmax(Vec3{v[0], v[1], v[2]}, Vec3{v[3], v[4], v[5]});
            p.launch = {v[6], v[7], v[8]};
            map->pads.push_back(p);
        } else if (cmd == "prop") {
            if (tok.size() < 7 || !nums(2, 5, v)) return fail("expected prop model x y z yaw scale");
            map->props.push_back({tok[1], {v[0], v[1], v[2]}, v[3], v[4]});
        } else if (cmd == "hurt") {
            if (!nums(1, 7, v)) return fail("expected hurt box + dps");
            MapHurt h;
            h.box.mins = vmin(Vec3{v[0], v[1], v[2]}, Vec3{v[3], v[4], v[5]});
            h.box.maxs = vmax(Vec3{v[0], v[1], v[2]}, Vec3{v[3], v[4], v[5]});
            h.dps = v[6];
            map->hurts.push_back(h);
        } else {
            return fail("unknown directive " + cmd);
        }
    }
    if (map->spawns.empty()) {
        error = "map has no spawn points";
        return nullptr;
    }
    // Build collision world
    for (const MapBrushDef& d : map->brushDefs) {
        Brush b = d.wedge ? CollisionWorld::makeWedge(d.mins, d.maxs, d.rise) : CollisionWorld::makeBox(d.mins, d.maxs);
        b.contents = d.contents;
        b.material = d.matSide;
        b.visible = d.visible;
        map->collision.addBrush(std::move(b));
    }
    map->collision.jumpPads = map->pads;
    map->collision.finalize();
    return map;
}

std::shared_ptr<MapData> loadMap(const std::string& name, std::string& error) {
    for (char c : name) {
        if (!(isalnum((unsigned char)c) || c == '_' || c == '-')) {
            error = "invalid map name";
            return nullptr;
        }
    }
    std::string path = fsDataPath("maps/" + name + ".dam");
    auto text = fsReadText(path);
    if (!text) {
        error = "cannot read " + path;
        return nullptr;
    }
    auto m = parseMap(*text, error);
    if (m) {
        m->file = name;
        LOGI("map '%s' loaded: %zu brushes, %zu lights, %zu spawns, %zu items", m->name.c_str(),
             m->brushDefs.size(), m->lights.size(), m->spawns.size(), m->items.size());
    }
    return m;
}

}  // namespace da
