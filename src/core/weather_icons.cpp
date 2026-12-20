#include "weather_icons.h"

namespace weather_icons {

extern const Icon ICONS[COUNT];

const Icon &get(uint8_t id) { return ICONS[id < COUNT ? id : 0]; }

void draw(gfx::Canvas &c, uint8_t id, int cx, int cy, int alpha_k) {
    if (alpha_k <= 0) return;
    const Icon &ic = get(id);
    if (!ic.data || !ic.w || !ic.h) return;
    const int x0 = cx - (int)ic.w / 2;
    const int y0 = cy - (int)ic.h / 2;
    const int sw = (int)ic.w;
    for (int y = 0; y < (int)ic.h; y++) {
        const int py = y0 + y;
        if (py < c.cy0 || py >= c.cy1) continue;
        const uint8_t *row = ic.data + y * sw;
        uint16_t *dst = c.px + py * gfx::W;
        for (int x = 0; x < sw; x++) {
            const int px = x0 + x;
            if (px < c.cx0 || px >= c.cx1) continue;
            const uint8_t b = row[x];
            const int a3 = b & 7;
            if (!a3) continue;
            const uint16_t col = ic.pal[b >> 3];
            if (a3 == 7 && alpha_k >= 256) {
                dst[px] = col;
            } else {
                int a = (a3 * 255 + 3) / 7;
                if (alpha_k < 256) a = a * alpha_k >> 8;
                dst[px] = gfx::mix565(dst[px], col, a);
            }
        }
    }
}

}  // namespace weather_icons
