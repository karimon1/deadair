// DEAD AIR - procedural prop designs. Deliberately crude, slightly wrong proportions: office and
// broadcast furniture from a facility that never quite existed. Feet at y=0, front faces +X.
#include <cmath>

#include "assets/mesh_builder.h"

namespace da {

namespace {
const Vec3 kBeige{0.62f, 0.58f, 0.46f};
const Vec3 kGrey{0.36f, 0.37f, 0.36f};
const Vec3 kDark{0.12f, 0.12f, 0.13f};
const Vec3 kSick{0.55f, 0.62f, 0.33f};

void crt(MeshBuilder& m, const Mat4& base, float s, const Vec3& screenTint) {
    m.setTransform(base * Mat4::scale({s, s, s}));
    m.setColor(kBeige);
    m.box({-10, 0, -11}, {8, 18, 11});        // housing
    m.setColor(kBeige * 0.8f);
    m.box({-18, 3, -7}, {-10, 15, 7});        // tube back
    m.setColor(kDark);
    m.box({8, 1.5f, -10}, {9.5f, 16.5f, 10});  // bezel
    m.setColor(screenTint, 1.0f);              // animated screen
    m.quad({9.6f, 3, 8}, {9.6f, 3, -8}, {9.6f, 15, -8}, {9.6f, 15, 8});
    m.setColor({0.8f, 0.1f, 0.05f}, 0.5f);
    m.box({9.5f, 1.8f, 7.5f}, {10, 2.6f, 8.5f}); // power led
}
}  // namespace

const std::vector<std::string>& propNames() {
    static const std::vector<std::string> n = {"desk", "crt", "chair", "cabinet", "cooler",
                                               "plant", "head", "camera", "speaker", "totem"};
    return n;
}

bool buildProp(const std::string& name, MeshBuilder& m) {
    m.setTransform(Mat4::identity());
    if (name == "desk") {
        m.setColor(kBeige * 0.9f);
        m.box({-32, 32, -32}, {32, 36, 32});
        m.setColor(kGrey);
        for (float x : {-29.0f, 27.0f})
            for (float z : {-29.0f, 27.0f}) m.box({x, 0, z}, {x + 2, 32, z + 2});
        m.box({-31, 10, -30}, {-29, 32, 30});     // modesty panel
        m.setColor(kBeige * 0.7f);
        m.box({-28, 20, 12}, {20, 31, 30});       // drawer block
        m.setColor(kDark);
        m.box({20, 24, 16}, {21, 26, 26});
    } else if (name == "crt") {
        crt(m, Mat4::identity(), 1.0f, {0.45f, 0.9f, 0.5f});
    } else if (name == "chair") {
        m.setColor({0.22f, 0.24f, 0.3f});
        m.box({-10, 18, -10}, {10, 22, 10});      // seat
        m.box({-12, 22, -9}, {-9, 44, 9});        // back
        m.setColor(kDark);
        m.cylinder({0, 4, 0}, 1.5f, 14, 6);
        for (int i = 0; i < 5; ++i) {
            m.setTransform(Mat4::rotateY(i * 72.0f));
            m.box({0, 2, -1}, {13, 4, 1});
            m.box({12, 0, -1.5f}, {14, 2, 1.5f});
        }
    } else if (name == "cabinet") {
        m.setColor({0.4f, 0.43f, 0.38f});
        m.box({-12, 0, -10}, {12, 54, 10});
        for (int i = 0; i < 4; ++i) {
            float y = 3 + i * 12.5f;
            m.setColor({0.46f, 0.49f, 0.42f});
            m.box({12, y, -9}, {13, y + 11, 9});
            m.setColor({0.75f, 0.72f, 0.6f});
            m.box({13, y + 7, -3}, {14.5f, y + 8.5f, 3});
        }
    } else if (name == "cooler") {
        m.setColor({0.8f, 0.8f, 0.76f});
        m.box({-8, 0, -8}, {8, 34, 8});
        m.setColor({0.2f, 0.4f, 0.9f});
        m.box({8, 22, -2}, {10, 25, 2});
        m.setColor({0.35f, 0.65f, 0.95f}, 0.5f);  // faintly glowing water
        m.cylinder({0, 34, 0}, 7, 16, 8, true, 6);
        m.cylinder({0, 50, 0}, 3, 3, 6);
    } else if (name == "plant") {
        m.setColor({0.45f, 0.25f, 0.15f});
        m.cylinder({0, 0, 0}, 7, 12, 7, true, 9);
        m.setColor({0.25f, 0.2f, 0.1f});
        m.cylinder({0, 12, 0}, 1, 22, 4);
        for (int i = 0; i < 7; ++i) {
            m.setTransform(Mat4::translate({0, 18.0f + i * 2.5f, 0}) * Mat4::rotateY(i * 137.0f) * Mat4::rotateZ(35.0f));
            m.setColor(i % 2 ? kSick : Vec3{0.5f, 0.45f, 0.2f});
            m.box({0, -0.5f, -2.5f}, {(float)(14 - i), 0.5f, 2.5f});
        }
    } else if (name == "head") {
        // the facility mascot: a featureless low-poly bust with a slot mouth
        m.setColor({0.7f, 0.6f, 0.5f});
        m.setTransform(Mat4::scale({0.9f, 1.25f, 1.0f}));
        m.sphere({0, 36, 0}, 18, 5, 7);
        m.setTransform(Mat4::identity());
        m.setColor(kGrey);
        m.box({-14, 0, -14}, {14, 14, 14});
        m.cylinder({0, 14, 0}, 7, 8, 6);
        m.setColor({0.02f, 0.02f, 0.02f});
        m.box({13, 44, -8}, {17, 49, -3});
        m.box({13, 44, 3}, {17, 49, 8});
        m.setColor({1.0f, 0.85f, 0.3f}, 0.5f);
        m.box({14.5f, 30, -7}, {17.5f, 32, 7});
    } else if (name == "camera") {
        m.setColor(kDark);
        for (int i = 0; i < 3; ++i) {
            m.setTransform(Mat4::rotateY(i * 120.0f) * Mat4::rotateZ(-14.0f));
            m.box({-1, 0, -1}, {1, 46, 1});
        }
        m.setTransform(Mat4::identity());
        m.setColor({0.3f, 0.3f, 0.32f});
        m.box({-14, 46, -7}, {12, 60, 7});
        m.setColor(kDark);
        m.cylinderX({12, 53, 0}, 5, 9, 8, 6);
        m.setColor({0.2f, 0.3f, 0.6f}, 0.5f);
        m.quad({21.1f, 49, 4}, {21.1f, 49, -4}, {21.1f, 57, -4}, {21.1f, 57, 4});
        m.setColor({1.0f, 0.05f, 0.02f}, 0.5f);  // tally light: ON AIR
        m.box({4, 60, -2}, {8, 63, 2});
    } else if (name == "speaker") {
        for (int i = 0; i < 2; ++i) {
            float y = i * 30.0f;
            m.setColor({0.14f, 0.13f, 0.12f});
            m.box({-12, y, -14}, {12, y + 29, 14});
            m.setColor({0.05f, 0.05f, 0.05f});
            m.cylinderX({12, y + 15, 0}, 9, 1.5f, 10, 5);
        }
    } else if (name == "totem") {
        // stacked televisions on a plinth, each a little rotated
        m.setColor({0.3f, 0.32f, 0.28f});
        m.box({-16, 0, -16}, {16, 10, 16});
        Vec3 tints[] = {{0.9f, 0.3f, 0.6f}, {0.4f, 0.9f, 0.5f}, {0.4f, 0.6f, 1.0f}, {1.0f, 0.9f, 0.4f}};
        for (int i = 0; i < 4; ++i)
            crt(m, Mat4::translate({0, 10.0f + i * 17.5f, 0}) * Mat4::rotateY((i % 2 ? 1 : -1) * (12.0f + i * 9.0f)),
                0.95f - i * 0.05f, tints[i]);
    } else {
        return false;
    }
    m.setTransform(Mat4::identity());
    return true;
}

}  // namespace da
