#include "cartoon.h"

namespace cartoon {

extern const Sprite SPRITES[SPR_COUNT];

const Sprite &sprite(uint8_t id) { return SPRITES[id < SPR_COUNT ? id : 0]; }

namespace {

inline uint16_t blend565(uint16_t a, uint16_t b, int t) {
    if (t >= 256) return b;
    if (t <= 0) return a;
    const int ar = (a >> 11) & 0x1F, ag = (a >> 5) & 0x3F, ab = a & 0x1F;
    const int br = (b >> 11) & 0x1F, bg = (b >> 5) & 0x3F, bb = b & 0x1F;
    return (uint16_t)((((ar * (256 - t) + br * t) >> 8) << 11) |
                      (((ag * (256 - t) + bg * t) >> 8) << 5) |
                      ((ab * (256 - t) + bb * t) >> 8));
}

inline uint16_t scale565(uint16_t a, int k) {
    if (k >= 256) return a;
    const int r = ((a >> 11) & 0x1F) * k >> 8;
    const int g = ((a >> 5) & 0x3F) * k >> 8;
    const int b = (a & 0x1F) * k >> 8;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

}  // namespace

void draw(gfx::Canvas &c, uint8_t id, int frame, int cx, int cy, bool flip, int shade,
          int alpha_k) {
    const Sprite &s = SPRITES[id < SPR_COUNT ? id : 0];
    if (!s.data || !s.nframes) return;
    if (s.nframes > 1) frame = ((frame % s.nframes) + s.nframes) % s.nframes;
    else frame = 0;
    if (alpha_k <= 0 || shade <= 0) return;
    const uint8_t *src = s.data + (size_t)frame * s.w * s.h;
    const int x0 = cx - (int)s.w / 2;
    const int y0 = cy - (int)s.h / 2;
    const int sw = (int)s.w;
    for (int y = 0; y < (int)s.h; y++) {
        const int py = y0 + y;
        if (py < c.cy0 || py >= c.cy1) continue;
        const uint8_t *row = src + y * sw;
        uint16_t *dst = c.px + py * gfx::W;
        for (int x = 0; x < sw; x++) {
            const int px = x0 + x;
            if (px < c.cx0 || px >= c.cx1) continue;
            const uint8_t b = row[flip ? sw - 1 - x : x];
            const int a3 = b & 7;
            if (!a3) continue;
            uint16_t col = s.pal[b >> 3];
            if (shade < 256) col = scale565(col, shade);
            if (a3 == 7 && alpha_k >= 256) {
                dst[px] = col;
            } else {
                int a = (a3 * 255 + 3) / 7;
                if (alpha_k < 256) a = a * alpha_k >> 8;
                dst[px] = blend565(dst[px], col, a);
            }
        }
    }
}

}  // namespace cartoon
