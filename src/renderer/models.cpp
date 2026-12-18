#include "renderer/models.h"

#include "core/fs.h"
#include "core/log.h"

namespace da {

namespace {
void buildWeapon(int w, MeshBuilder& m) {
    // origin at the grip, barrel along +X
    switch (w) {
        case WP_NOISE:
            m.setColor({0.25f, 0.26f, 0.24f});
            m.box({-6, -2, -2}, {10, 3, 2});
            m.setColor({0.15f, 0.15f, 0.16f});
            m.box({-2, -7, -1.5f}, {1, -2, 1.5f});  // grip
            m.cylinderX({10, 0.5f, 0}, 1.2f, 8, 6);
            m.setColor({0.55f, 0.5f, 0.35f});
            m.box({-11, -1, -1.8f}, {-6, 2.5f, 1.8f});  // stock
            m.setColor({0.3f, 1.0f, 0.4f}, 0.5f);       // little status display
            m.box({0, 3, -1.2f}, {4, 4, 1.2f});
            // Compact, original reflex sight; glowing dot sits on the aim line.
            m.setColor({0.09f, 0.09f, 0.08f});
            m.box({2, 4.1f, -1.4f}, {7, 4.8f, 1.4f});
            // Open circular hood: twelve radial bars leave a clear line of sight.
            for (int i = 0; i < 12; ++i) {
                m.setTransform(Mat4::translate({5.5f, 5.0f, 0}) * Mat4::rotateX(i * 30.0f));
                m.box({-1.2f, 0.91f, -0.30f}, {1.2f, 1.24f, 0.30f});
            }
            m.setTransform(Mat4::identity());
            m.setColor({1.0f, 0.08f, 0.04f});
            m.sphere({4.50f, 5.0f, 0}, 0.16f, 8, 8);
            break;
        case WP_LAUNCHER:
            m.setColor({0.55f, 0.45f, 0.15f});
            m.cylinderX({-10, 1, 0}, 4.0f, 24, 8);
            m.setColor({0.1f, 0.1f, 0.1f});
            m.cylinderX({14, 1, 0}, 4.6f, 3, 8, 6.5f);  // flared muzzle "dish"
            m.box({-2, -7, -1.5f}, {1, -3, 1.5f});
            m.setColor({1.0f, 0.4f, 0.1f}, 0.5f);
            m.cylinderX({4, 1, 0}, 4.3f, 1.2f, 8);       // glowing band
            break;
        case WP_STATIC_RIFLE:
        case WP_CUTTER: {
            const bool shorty = w == WP_CUTTER;
            const float stockEnd = shorty ? -12.0f : -19.0f;
            m.setColor({0.19f, 0.2f, 0.19f});
            m.box({-5, -1.5f, -2.0f}, {12, 3.0f, 2.0f}); // stamped receiver
            m.box({7, 0.5f, -1.1f}, {shorty ? 24.0f : 30.0f, 1.4f, 1.1f}); // barrel
            m.cylinderX({shorty ? 24.0f : 30.0f, 0.5f, 0}, 1.6f, 2.0f, 8); // canted brake
            m.box({-1, 2.5f, -1.3f}, {12, 4.0f, 1.3f}); // gas tube
            m.setColor({0.39f, 0.24f, 0.12f});
            m.box({-14, -1.2f, -2.1f}, {stockEnd, 2.0f, 2.1f}); // wood stock
            m.box({2, -2.5f, -2.0f}, {10, -0.8f, 2.0f}); // wood handguard
            m.setColor({0.17f, 0.17f, 0.16f});
            m.box({-1.0f, -8.0f, -1.5f}, {2.0f, -2.0f, 1.5f}); // grip
            // Curved magazine assembled from descending stamped segments.
            for (int i = 0; i < 5; ++i) {
                float x = 2.0f + i * 0.55f;
                float y = -3.0f - i * 1.7f;
                m.box({x, y - 1.8f, -1.4f}, {x + 3.2f, y, 1.4f});
            }
            m.box({-2.0f, 3.7f, -0.35f}, {0.2f, 7.0f, 0.35f}); // high front sight
            m.box({-10, 3.0f, -0.5f}, {-9, 5.0f, 0.5f}); // rear sight
            break;
        }
        default:  // broadcast rifle
            m.setColor({0.2f, 0.22f, 0.26f});
            m.box({-12, -2, -1.6f}, {6, 2.5f, 1.6f});
            m.cylinderX({6, 0.5f, 0}, 1.0f, 22, 6);
            m.setColor({0.15f, 0.15f, 0.16f});
            m.box({-2, -7, -1.5f}, {1, -2, 1.5f});
            m.setColor({0.3f, 0.9f, 1.0f}, 0.5f);
            for (int i = 0; i < 3; ++i) m.cylinderX({10.0f + i * 5.0f, 0.5f, 0}, 2.4f, 1.0f, 6);
            m.setColor({0.4f, 0.4f, 0.42f});
            m.box({-1, 2.5f, -0.8f}, {5, 4.5f, 0.8f});  // scope rail
            break;
    }
    m.setTransform(Mat4::identity());
}
}  // namespace

ModelId ModelLibrary::itemModel(int item) {
    switch (item) {
        case IT_HEALTH: return MDL_ITEM_HEALTH;
        case IT_MEGA: return MDL_ITEM_MEGA;
        case IT_ARMOR: return MDL_ITEM_ARMOR;
        case IT_SHARD: return MDL_ITEM_SHARD;
        case IT_LAUNCHER: return MDL_WEAPON_MORTAR;
        case IT_RIFLE: return MDL_WEAPON_RIFLE;
        case IT_STATIC_RIFLE: return MDL_WEAPON_STATIC;
        case IT_SHORTWAVE_CARBINE: return MDL_WEAPON_SHORTWAVE;
        default: return MDL_ITEM_AMMO;
    }
}

void ModelLibrary::build() {
    MeshBuilder m;
    // ---- player: a broadcast mannequin in a cheap suit with a television for a head
    m.setColor({0.28f, 0.3f, 0.27f});
    m.box({-5, 28, -9}, {5, 47, 9});
    m.setColor({0.72f, 0.7f, 0.62f});
    m.box({4.5f, 40, -2.5f}, {5.5f, 47, 2.5f});  // shirt
    m.setColor({0.6f, 0.08f, 0.06f});
    m.box({5.2f, 33, -1}, {6.0f, 46, 1});        // tie
    m.setColor({0.2f, 0.2f, 0.2f});
    m.box({-4, 26, -8}, {4, 29, 8});             // belt
    models_[MDL_TORSO].upload(m);

    m = MeshBuilder{};
    m.setColor({0.62f, 0.58f, 0.48f});
    m.box({-8, 47, -8.5f}, {6, 61, 8.5f});
    m.setColor({0.5f, 0.47f, 0.4f});
    m.box({-13, 49, -6}, {-8, 59, 6});
    m.setColor({0.06f, 0.06f, 0.06f});
    m.box({6, 48, -8}, {7, 60, 8});
    m.setColor({1, 1, 1}, 1.0f);  // animated face screen (tinted per player in the shader)
    m.quad({7.1f, 49.5f, 6.5f}, {7.1f, 49.5f, -6.5f}, {7.1f, 58.5f, -6.5f}, {7.1f, 58.5f, 6.5f});
    m.setColor({0.1f, 0.1f, 0.1f});
    m.box({-1, 61, -0.4f}, {0, 70, 0.4f});  // rabbit-ear antennas
    m.setTransform(Mat4::translate({-0.5f, 61, 0}) * Mat4::rotateX(30));
    m.box({-0.4f, 0, -0.4f}, {0.4f, 9, 0.4f});
    m.setTransform(Mat4::identity());
    models_[MDL_HEAD].upload(m);

    m = MeshBuilder{};
    m.setColor({0.17f, 0.17f, 0.19f});
    m.box({-3, -26, -3.5f}, {3, 0, 3.5f});
    m.setColor({0.08f, 0.07f, 0.06f});
    m.box({-3.5f, -28, -3.8f}, {6, -25, 3.8f});  // shoe
    models_[MDL_LEG].upload(m);

    m = MeshBuilder{};
    m.setColor({0.28f, 0.3f, 0.27f});
    m.box({-2.5f, -17, -2.5f}, {2.5f, 0, 2.5f});
    m.setColor({0.75f, 0.65f, 0.55f});
    m.box({-2, -20, -2}, {2, -17, 2});
    models_[MDL_ARM].upload(m);

    for (int w = 0; w < WP_COUNT; ++w) {
        m = MeshBuilder{};
        buildWeapon(w, m);
        models_[MDL_WEAPON_NOISE + w].upload(m);
    }
    // Faint cyan procedural glass disk, drawn blended over the reflex aperture while aiming.
    m = MeshBuilder{};
    m.setColor({0.30f, 0.80f, 0.82f});
    constexpr int lensSegments = 32;
    constexpr float lensRadius = 0.90f;
    for (int i = 0; i < lensSegments; ++i) {
        float a0 = 2.0f * kPi * i / lensSegments;
        float a1 = 2.0f * kPi * (i + 1) / lensSegments;
        Vec3 center{0, 0, 0};
        Vec3 p0{0, std::cos(a0) * lensRadius, std::sin(a0) * lensRadius};
        Vec3 p1{0, std::cos(a1) * lensRadius, std::sin(a1) * lensRadius};
        m.tri(center, p1, p0);
    }
    models_[MDL_WEAPON_REFLEX_LENS].upload(m);
    m = MeshBuilder{};
    m.setColor({1.0f, 0.55f, 0.12f}, 0.5f);
    m.tri({0, 0, 0}, {8, 3.8f, 0}, {14, 0, 0});
    m.tri({0, 0, 0}, {7, -3.0f, 1.2f}, {13, 0, 0});
    m.setColor({1.0f, 0.9f, 0.45f}, 0.5f);
    m.tri({0, 0, 0}, {7, 0.8f, 2.0f}, {11, 0, 0});
    m.tri({0, 0, 0}, {6, -0.7f, -1.8f}, {11, 0, 0});
    models_[MDL_MUZZLE_FLASH].upload(m);
    m = MeshBuilder{};
    m.setColor({0.11f, 0.12f, 0.12f});
    m.box({-2, -0.6f, -1.2f}, {2.5f, 0.6f, 1.2f});
    m.setColor({0.3f, 0.31f, 0.29f});
    m.box({1.5f, -0.2f, -1.6f}, {4.5f, 0.2f, -1.2f});
    models_[MDL_WEAPON_BOLT].upload(m);

    // ---- items (centered on origin, bob/rotation applied at render time)
    m = MeshBuilder{};
    m.setColor({0.5f, 1.0f, 0.4f}, 0.5f);
    m.cylinder({0, 0, 0}, 5, 16, 8);
    m.setColor({0.85f, 0.85f, 0.8f});
    m.cylinder({0, 16, 0}, 3, 4, 8);
    m.box({-6, -2, -6}, {6, 0, 6});
    models_[MDL_ITEM_HEALTH].upload(m);

    m = MeshBuilder{};
    m.setColor({1.0f, 0.3f, 0.8f}, 0.5f);
    m.sphere({0, 12, 0}, 10, 5, 8);
    m.setColor({0.1f, 0.1f, 0.12f});
    m.cylinder({0, 3, 0}, 11, 2, 12, true);
    m.cylinder({0, 20, 0}, 11, 2, 12, true);
    models_[MDL_ITEM_MEGA].upload(m);

    m = MeshBuilder{};
    m.setColor({0.8f, 0.65f, 0.15f});
    m.box({-3, 0, -11}, {3, 22, 11});
    m.box({-3, 18, -14}, {3, 24, -6});
    m.box({-3, 18, 6}, {3, 24, 14});
    m.setColor({1.0f, 0.9f, 0.3f}, 0.5f);
    m.box({3, 8, -9}, {3.6f, 12, 9});
    models_[MDL_ITEM_ARMOR].upload(m);

    m = MeshBuilder{};
    m.setColor({0.9f, 0.8f, 0.3f}, 0.5f);
    m.setTransform(Mat4::translate({0, 8, 0}) * Mat4::rotateZ(45));
    m.box({-4, -4, -1}, {4, 4, 1});
    m.setTransform(Mat4::identity());
    models_[MDL_ITEM_SHARD].upload(m);

    m = MeshBuilder{};
    m.setColor({0.3f, 0.32f, 0.28f});
    m.box({-7, 0, -5}, {7, 10, 5});
    m.setColor({0.9f, 0.9f, 0.9f}, 0.5f);  // band tinted per ammo type in the shader
    m.box({-7.3f, 4, -5.3f}, {7.3f, 6, 5.3f});
    models_[MDL_ITEM_AMMO].upload(m);

    m = MeshBuilder{};
    m.setColor({0.4f, 0.38f, 0.3f});
    m.cylinderX({-8, 0, 0}, 2.2f, 12, 6, 1.0f);
    m.setColor({1.0f, 0.5f, 0.1f}, 0.5f);
    m.cylinderX({-10, 0, 0}, 2.4f, 2, 6);
    models_[MDL_ROCKET].upload(m);
    LOGI("model library built");
}

const GpuMesh* ModelLibrary::prop(const std::string& name) {
    auto it = props_.find(name);
    if (it != props_.end()) return it->second.get();
    MeshBuilder mb;
    std::string err;
    auto text = fsReadText(fsDataPath("assets/models/" + name + ".obj"));
    bool ok = text && loadObj(*text, mb, err);
    if (!ok) {
        LOGW("prop '%s': %s; using procedural fallback", name.c_str(), text ? err.c_str() : "missing obj");
        mb = MeshBuilder{};
        if (!buildProp(name, mb)) {
            props_[name] = nullptr;
            return nullptr;
        }
    }
    auto g = std::make_unique<GpuMesh>();
    g->upload(mb);
    const GpuMesh* raw = g.get();
    props_[name] = std::move(g);
    return raw;
}

void ModelLibrary::destroy() {
    for (auto& m : models_) m.destroy();
    props_.clear();
}

}  // namespace da
