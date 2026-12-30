#include "banner_tex.hpp"

#include <algorithm>
#include <cstring>

namespace {

// 5x7 bitmap font (each row is 5 bits, MSB = left)
const uint8_t* glyph5x7(char c)
{
    static const uint8_t kSpace[7] = {0,0,0,0,0,0,0};
    static const uint8_t kA[7] = {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11};
    static const uint8_t kE[7] = {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F};
    static const uint8_t kG[7] = {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F};
    static const uint8_t kI[7] = {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E};
    static const uint8_t kM[7] = {0x11,0x1B,0x15,0x15,0x11,0x11,0x11};
    static const uint8_t kN[7] = {0x11,0x19,0x15,0x13,0x11,0x11,0x11};
    static const uint8_t kP[7] = {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10};
    static const uint8_t kR[7] = {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11};
    static const uint8_t kS[7] = {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E};
    static const uint8_t kX[7] = {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11};
    static const uint8_t k1[7] = {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E};
    static const uint8_t kDot[7] = {0x00,0x00,0x0C,0x0C,0x00,0x00,0x00};

    switch (c) {
        case 'A': return kA;
        case 'E': return kE;
        case 'G': return kG;
        case 'I': return kI;
        case 'M': return kM;
        case 'N': return kN;
        case 'P': return kP;
        case 'R': return kR;
        case 'S': return kS;
        case 'X': return kX;
        case '1': return k1;
        case '*': return kDot;
        default:       return kSpace;
    }
}

void putPx(BannerTextureData& tex, int x, int y, uint8_t r, uint8_t g, uint8_t b)
{
    if (x < 0 || y < 0 || x >= static_cast<int>(tex.width) || y >= static_cast<int>(tex.height))
        return;
    size_t idx = (static_cast<size_t>(y) * tex.width + static_cast<size_t>(x)) * 4;
    tex.rgba[idx + 0] = r;
    tex.rgba[idx + 1] = g;
    tex.rgba[idx + 2] = b;
    tex.rgba[idx + 3] = 255;
}

void fillRect(BannerTextureData& tex, int x0, int y0, int w, int h, uint8_t r, uint8_t g, uint8_t b)
{
    for (int y = y0; y < y0 + h; ++y) {
        for (int x = x0; x < x0 + w; ++x) {
            putPx(tex, x, y, r, g, b);
        }
    }
}

void drawText(BannerTextureData& tex, const char* str, int startX, int startY, int scale,
              uint8_t r, uint8_t g, uint8_t b)
{
    int curX = startX;
    for (size_t i = 0; str[i] != '\0'; ++i) {
        const uint8_t* rows = glyph5x7(str[i]);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if (rows[row] & (1u << (4 - col))) {
                    fillRect(tex, curX + col * scale, startY + row * scale, scale, scale, r, g, b);
                }
            }
        }
        curX += 6 * scale;
    }
}

} // namespace

BannerTextureData buildF1BannerAtlas()
{
    BannerTextureData tex;
    tex.width  = 512;
    tex.height = 256;
    tex.rgba.resize(static_cast<size_t>(tex.width) * tex.height * 4, 255);

    // --- Top Banner (y: 0..127): F1 Carbon + Racing Red + "IGNIS GP" ---
    fillRect(tex, 0, 0, 512, 128, 18, 20, 26);
    // Red racing stripes on left/right + top/bottom borders
    fillRect(tex, 0, 0, 512, 10, 225, 24, 24);
    fillRect(tex, 0, 118, 512, 10, 225, 24, 24);
    fillRect(tex, 0, 10, 36, 108, 225, 24, 24);
    fillRect(tex, 476, 10, 36, 108, 225, 24, 24);
    // Slanted white accent bar
    fillRect(tex, 44, 16, 14, 96, 245, 245, 245);
    fillRect(tex, 454, 16, 14, 96, 245, 245, 245);

    // Shadow + crisp white text "IGNIS GP" (8 chars * 6 * 8 = 384px wide)
    drawText(tex, "IGNIS GP", 68, 38, 8, 8, 8, 10);
    drawText(tex, "IGNIS GP", 64, 34, 8, 252, 252, 252);

    // --- Bottom Banner (y: 128..255): Navy + Gold + "APEX MARINE" ---
    fillRect(tex, 0, 128, 512, 128, 12, 34, 72);
    fillRect(tex, 0, 128, 512, 10, 245, 190, 28);
    fillRect(tex, 0, 246, 512, 10, 245, 190, 28);
    fillRect(tex, 0, 138, 28, 108, 0, 185, 215);
    fillRect(tex, 484, 138, 28, 108, 0, 185, 215);

    // "APEX MARINE" (11 chars * 6 * 6 = 396px wide)
    drawText(tex, "APEX MARINE", 62, 174, 6, 6, 14, 32);
    drawText(tex, "APEX MARINE", 58, 170, 6, 255, 220, 60);

    return tex;
}
