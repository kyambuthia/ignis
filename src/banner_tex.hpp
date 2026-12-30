#pragma once

#include <cstdint>
#include <vector>

struct BannerTextureData {
    uint32_t width  = 512;
    uint32_t height = 256;
    std::vector<uint8_t> rgba; // width * height * 4
};

// Generates a 512x256 RGBA8 atlas with two high-contrast F1-style sponsor banners:
//   Top half    (v in [0.0, 0.5]): "IGNIS GP"
//   Bottom half (v in [0.5, 1.0]): "APEX MARINE"
BannerTextureData buildF1BannerAtlas();
