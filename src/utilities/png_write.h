// DEAD AIR - dependency-free PNG writer (stored/uncompressed deflate). Used for screenshots and
// generated assets such as the desktop icon.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace da {
// rgb: 3 or 4 bytes per pixel, rows top to bottom.
bool writePng(const std::string& path, int w, int h, int channels, const uint8_t* pixels);
std::vector<uint8_t> encodePng(int w, int h, int channels, const uint8_t* pixels);
}  // namespace da
