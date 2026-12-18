#include <cmath>
#include <vector>
// DEAD AIR - asset generator. Writes the procedural prop library as OBJ files into
// assets/models so the runtime exercises a real mesh-loading path and artists can edit them.
#include <cstdio>

#include "assets/mesh_builder.h"
#include "core/fs.h"
#include "utilities/png_write.h"
#include "core/log.h"

using namespace da;

int main(int argc, char** argv) {
    fsInit(argv[0]);
    std::string outDir = argc > 1 ? argv[1] : fsDataPath("assets/models");
    int written = 0;
    for (const std::string& name : propNames()) {
        MeshBuilder mb;
        buildProp(name, mb);
        std::string path = outDir + "/" + name + ".obj";
        if (!mb.writeObj(path, name)) {
            LOGE("cannot write %s", path.c_str());
            return 1;
        }
        AABB b = mb.bounds();
        LOGI("%-8s %5zu tris  bounds (%.0f %.0f %.0f)-(%.0f %.0f %.0f) -> %s", name.c_str(), mb.indices.size() / 3,
             b.mins.x, b.mins.y, b.mins.z, b.maxs.x, b.maxs.y, b.maxs.z, path.c_str());
        ++written;
    }
    printf("wrote %d models\n", written);

    // desktop icon: a test-card television with a single green eye
    const int N = 64;
    std::vector<uint8_t> px((size_t)N * N * 4, 0);
    auto put = [&](int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
        if (x < 0 || y < 0 || x >= N || y >= N) return;
        uint8_t* p = &px[((size_t)y * N + x) * 4];
        p[0] = r; p[1] = g; p[2] = b; p[3] = a;
    };
    const uint8_t bars[7][3] = {{190, 190, 190}, {190, 190, 0}, {0, 190, 190}, {0, 190, 0}, {190, 0, 190}, {190, 0, 0}, {0, 0, 190}};
    for (int y = 4; y < 56; ++y)
        for (int x = 2; x < 62; ++x) {
            bool border = x < 5 || x > 58 || y < 7 || y > 52;
            if (border) { put(x, y, 40, 42, 38); continue; }
            int bar = (x - 5) * 7 / 54;
            float dx = (x - 32) / 14.0f, dy = (y - 30) / 10.0f, r = std::sqrt(dx * dx + dy * dy);
            if (r < 1.0f) {
                if (r < 0.35f) put(x, y, 10, 10, 10);
                else if (r < 0.7f) put(x, y, 80, 255, 110);
                else put(x, y, 235, 235, 220);
            } else {
                int s = (y % 2) ? 1 : 0;  // scanline
                put(x, y, (uint8_t)(bars[bar][0] >> s), (uint8_t)(bars[bar][1] >> s), (uint8_t)(bars[bar][2] >> s));
            }
        }
    for (int x = 20; x < 44; ++x) put(x, 56, 40, 42, 38), put(x, 57, 40, 42, 38);  // stand
    for (int i = 0; i < 6; ++i) put(26 - i, 3 - i / 2, 200, 200, 200), put(38 + i, 3 - i / 2, 200, 200, 200);  // antennas
    std::string iconPath = fsDataPath("packaging/deadair.png");
    if (argc > 2) iconPath = argv[2];
    if (writePng(iconPath, N, N, 4, px.data())) printf("wrote icon %s\n", iconPath.c_str());
    return 0;
}
