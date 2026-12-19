#include "gfx.h"

#include <math.h>
#include <string.h>

#include "font_gen.h"

namespace gfx {

namespace {

inline uint16_t pack(int r, int g, int b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

inline void unpack(uint16_t c, int &r, int &g, int &b) {
    r = (c >> 8) & 0xF8;
    g = (c >> 3) & 0xFC;
    b = (c << 3) & 0xF8;
    r |= r >> 5;
    g |= g >> 6;
    b |= b >> 5;
}

}  // namespace

uint16_t mix565(uint16_t a, uint16_t b, int t) {
    if (t <= 0) return a;
    if (t >= 256) return b;
    int ar, ag, ab, br, bg, bb;
    unpack(a, ar, ag, ab);
    unpack(b, br, bg, bb);
    return pack((ar * (256 - t) + br * t) >> 8, (ag * (256 - t) + bg * t) >> 8,
                (ab * (256 - t) + bb * t) >> 8);
}

uint16_t scale565(uint16_t a, int k) {
    if (k >= 256) return a;
    int r, g, b;
    unpack(a, r, g, b);
    return pack((r * k) >> 8, (g * k) >> 8, (b * k) >> 8);
}

void Canvas::set_clip(int x0, int y0, int x1, int y1) {
    cx0 = x0 < 0 ? 0 : x0;
    cy0 = y0 < 0 ? 0 : y0;
    cx1 = x1 > W ? W : x1;
    cy1 = y1 > H ? H : y1;
}

void Canvas::reset_clip() {
    cx0 = cy0 = 0;
    cx1 = cy1 = W;
}

void fill(Canvas &c, uint16_t color) { fill_rect(c, 0, 0, W, H, color); }

void fill_rect(Canvas &c, int x, int y, int w, int h, uint16_t color) {
    int x0 = x < c.cx0 ? c.cx0 : x, y0 = y < c.cy0 ? c.cy0 : y;
    int x1 = x + w > c.cx1 ? c.cx1 : x + w, y1 = y + h > c.cy1 ? c.cy1 : y + h;
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *p = c.px + yy * W + x0;
        for (int xx = x0; xx < x1; xx++) *p++ = color;
    }
}

void blend_px(Canvas &c, int x, int y, uint16_t color, uint8_t alpha) {
    if (x < c.cx0 || x >= c.cx1 || y < c.cy0 || y >= c.cy1) return;
    uint16_t &d = c.px[y * W + x];
    if (alpha == 255) {
        d = color;
        return;
    }
    if (alpha == 0) return;
    int dr, dg, db, sr, sg, sb;
    unpack(d, dr, dg, db);
    unpack(color, sr, sg, sb);
    int ia = 255 - alpha;
    d = pack((sr * alpha + dr * ia) / 255, (sg * alpha + dg * ia) / 255,
             (sb * alpha + db * ia) / 255);
}

void add_px(Canvas &c, int x, int y, uint16_t color, uint8_t alpha) {
    if (x < c.cx0 || x >= c.cx1 || y < c.cy0 || y >= c.cy1) return;
    uint16_t &d = c.px[y * W + x];
    int dr, dg, db, sr, sg, sb;
    unpack(d, dr, dg, db);
    unpack(color, sr, sg, sb);
    sr = (sr * alpha) >> 8;
    sg = (sg * alpha) >> 8;
    sb = (sb * alpha) >> 8;
    dr += sr;
    dg += sg;
    db += sb;
    if (dr > 255) dr = 255;
    if (dg > 255) dg = 255;
    if (db > 255) db = 255;
    d = pack(dr, dg, db);
}

void blend_rect(Canvas &c, int x, int y, int w, int h, uint16_t color, uint8_t alpha) {
    int x0 = x < c.cx0 ? c.cx0 : x, y0 = y < c.cy0 ? c.cy0 : y;
    int x1 = x + w > c.cx1 ? c.cx1 : x + w, y1 = y + h > c.cy1 ? c.cy1 : y + h;
    if (alpha == 255) {
        for (int yy = y0; yy < y1; yy++) {
            uint16_t *p = c.px + yy * W + x0;
            for (int xx = x0; xx < x1; xx++) *p++ = color;
        }
        return;
    }
    int sr, sg, sb;
    unpack(color, sr, sg, sb);
    int ia = 255 - alpha;
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *p = c.px + yy * W;
        for (int xx = x0; xx < x1; xx++) {
            int dr, dg, db;
            unpack(p[xx], dr, dg, db);
            p[xx] = pack((sr * alpha + dr * ia) / 255, (sg * alpha + dg * ia) / 255,
                         (sb * alpha + db * ia) / 255);
        }
    }
}

void vgradient(Canvas &c, int x, int y, int w, int h, uint16_t top, uint8_t a_top,
               uint16_t bottom, uint8_t a_bottom) {
    if (h <= 0) return;
    int x0 = x < c.cx0 ? c.cx0 : x, x1 = x + w > c.cx1 ? c.cx1 : x + w;
    int y0 = y < c.cy0 ? c.cy0 : y, y1 = y + h > c.cy1 ? c.cy1 : y + h;
    for (int yy = y0; yy < y1; yy++) {
        int t = ((yy - y) * 256) / (h > 1 ? h - 1 : 1);
        uint16_t col = mix565(top, bottom, t);
        uint8_t a = (uint8_t)(a_top + ((int)a_bottom - (int)a_top) * t / 256);
        if (a == 255) {
            uint16_t *p = c.px + yy * W + x0;
            for (int xx = x0; xx < x1; xx++) *p++ = col;
        } else {
            for (int xx = x0; xx < x1; xx++) blend_px(c, xx, yy, col, a);
        }
    }
}

void add_vgradient(Canvas &c, int x, int y, int w, int h, uint16_t top, int k_top,
                   uint16_t bottom, int k_bottom) {
    if (h <= 0) return;
    int x0 = x < c.cx0 ? c.cx0 : x, x1 = x + w > c.cx1 ? c.cx1 : x + w;
    int y0 = y < c.cy0 ? c.cy0 : y, y1 = y + h > c.cy1 ? c.cy1 : y + h;
    for (int yy = y0; yy < y1; yy++) {
        int t = ((yy - y) * 256) / (h > 1 ? h - 1 : 1);
        uint16_t col = mix565(top, bottom, t);
        int k = k_top + ((k_bottom - k_top) * t) / 256;
        int sr, sg, sb;
        unpack(col, sr, sg, sb);
        sr = (sr * k) >> 8;
        sg = (sg * k) >> 8;
        sb = (sb * k) >> 8;
        for (int xx = x0; xx < x1; xx++) {
            if (xx < c.cx0 || xx >= c.cx1) continue;
            uint16_t &d = c.px[yy * W + xx];
            int dr, dg, db;
            unpack(d, dr, dg, db);
            dr += sr;
            dg += sg;
            db += sb;
            if (dr > 255) dr = 255;
            if (dg > 255) dg = 255;
            if (db > 255) db = 255;
            d = pack(dr, dg, db);
        }
    }
}

void hline(Canvas &c, int x0, int x1, int y, uint16_t color, uint8_t alpha) {
    if (y < c.cy0 || y >= c.cy1) return;
    if (x0 > x1) {
        int t = x0;
        x0 = x1;
        x1 = t;
    }
    if (x0 < c.cx0) x0 = c.cx0;
    if (x1 >= c.cx1) x1 = c.cx1 - 1;
    if (alpha == 255) {
        uint16_t *p = c.px + y * W + x0;
        for (int x = x0; x <= x1; x++) *p++ = color;
    } else {
        for (int x = x0; x <= x1; x++) blend_px(c, x, y, color, alpha);
    }
}

void vline(Canvas &c, int x, int y0, int y1, uint16_t color, uint8_t alpha) {
    if (x < c.cx0 || x >= c.cx1) return;
    if (y0 > y1) {
        int t = y0;
        y0 = y1;
        y1 = t;
    }
    if (y0 < c.cy0) y0 = c.cy0;
    if (y1 >= c.cy1) y1 = c.cy1 - 1;
    for (int y = y0; y <= y1; y++) blend_px(c, x, y, color, alpha);
}

void line(Canvas &c, int x0, int y0, int x1, int y1, uint16_t color, uint8_t alpha) {
    int dx = x1 - x0, dy = y1 - y0;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;
    for (;;) {
        blend_px(c, x0, y0, color, alpha);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void circle_stroke(Canvas &c, int cx, int cy, int r, uint16_t color, uint8_t alpha) {
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        blend_px(c, cx + x, cy + y, color, alpha);
        blend_px(c, cx + y, cy + x, color, alpha);
        blend_px(c, cx - y, cy + x, color, alpha);
        blend_px(c, cx - x, cy + y, color, alpha);
        blend_px(c, cx - x, cy - y, color, alpha);
        blend_px(c, cx - y, cy - x, color, alpha);
        blend_px(c, cx + y, cy - x, color, alpha);
        blend_px(c, cx + x, cy - y, color, alpha);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

void round_rect_stroke(Canvas &c, int x, int y, int w, int h, int r, uint16_t color,
                       uint8_t alpha) {
    int x1 = x + w - 1, y1 = y + h - 1;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    hline(c, x + r, x1 - r, y, color, alpha);
    hline(c, x + r, x1 - r, y1, color, alpha);
    vline(c, x, y + r, y1 - r, color, alpha);
    vline(c, x1, y + r, y1 - r, color, alpha);
    if (r <= 0) return;
    const float step = 1.0f / (r + 1);
    for (float a = 0; a <= 1.570797f; a += step) {
        int dx = (int)lrintf(cosf(a) * r);
        int dy = (int)lrintf(sinf(a) * r);
        blend_px(c, x + r - dx, y + r - dy, color, alpha);    // 左上
        blend_px(c, x1 - r + dx, y + r - dy, color, alpha);   // 右上
        blend_px(c, x + r - dx, y1 - r + dy, color, alpha);   // 左下
        blend_px(c, x1 - r + dx, y1 - r + dy, color, alpha);  // 右下
    }
}

void fill_ellipse_alpha(Canvas &c, int cx, int cy, int rx, int ry, uint16_t color, uint8_t alpha) {
    for (int dy = -ry; dy <= ry; dy++) {
        float k = 1.0f - (float)(dy * dy) / (float)(ry * ry + 1);
        if (k < 0) continue;
        int half = (int)(rx * sqrtf(k));
        for (int dx = -half; dx <= half; dx++) blend_px(c, cx + dx, cy + dy, color, alpha);
    }
}

void grid_glyph(Canvas &c, int x, int y, uint8_t code, uint16_t color, uint8_t alpha) {
    const uint16_t *rows = GRID_FONT[code];
    for (int r = 0; r < 12; r++) {
        uint16_t m = rows[r];
        if (!m) continue;
        int yy = y + r;
        if (yy < c.cy0 || yy >= c.cy1) continue;
        for (int col = 0; col < 9; col++) {
            if (m & (1 << col)) blend_px(c, x + col, yy, color, alpha);
        }
    }
}

void grid_glyph_add(Canvas &c, int x, int y, uint8_t code, uint16_t color, uint8_t alpha) {
    const uint16_t *rows = GRID_FONT[code];
    for (int r = 0; r < 12; r++) {
        uint16_t m = rows[r];
        if (!m) continue;
        int yy = y + r;
        if (yy < c.cy0 || yy >= c.cy1) continue;
        for (int col = 0; col < 9; col++) {
            if (m & (1 << col)) add_px(c, x + col, yy, color, alpha);
        }
    }
}

template <bool Add>
static void grid_glyph_scaled_impl(Canvas &c, int x, int y, uint8_t code, uint16_t color,
                                   uint8_t alpha, int scale256) {
    const uint16_t *rows = GRID_FONT[code];
    for (int r = 0; r < 12; r++) {
        uint16_t m = rows[r];
        if (!m) continue;
        const int yy0 = y + ((r * scale256) >> 8);
        const int yy1 = y + (((r + 1) * scale256) >> 8);
        for (int col = 0; col < 9; col++) {
            if (!(m & (1 << col))) continue;
            const int xx0 = x + ((col * scale256) >> 8);
            const int xx1 = x + (((col + 1) * scale256) >> 8);
            for (int yy = yy0; yy < yy1; yy++) {
                if (yy < c.cy0 || yy >= c.cy1) continue;
                for (int xx = xx0; xx < xx1; xx++) {
                    if (Add) add_px(c, xx, yy, color, alpha);
                    else blend_px(c, xx, yy, color, alpha);
                }
            }
        }
    }
}

void grid_glyph_scaled(Canvas &c, int x, int y, uint8_t code, uint16_t color, uint8_t alpha,
                       int scale256) {
    grid_glyph_scaled_impl<false>(c, x, y, code, color, alpha, scale256);
}

void grid_glyph_add_scaled(Canvas &c, int x, int y, uint8_t code, uint16_t color, uint8_t alpha,
                           int scale256) {
    grid_glyph_scaled_impl<true>(c, x, y, code, color, alpha, scale256);
}

// ---------------------------------------------------------------- 文字

int utf8_next(const char *&s) {
    const unsigned char *p = (const unsigned char *)s;
    int cp = *p;
    if (cp < 0x80) {
        s += 1;
        return cp;
    }
    if ((cp & 0xE0) == 0xC0 && p[1]) {
        cp = ((cp & 0x1F) << 6) | (p[1] & 0x3F);
        s += 2;
        return cp;
    }
    if ((cp & 0xF0) == 0xE0 && p[1] && p[2]) {
        cp = ((cp & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
        s += 3;
        return cp;
    }
    if ((cp & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) {
        cp = ((cp & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F);
        s += 4;
        return cp;
    }
    s += 1;
    return '?';
}

const BmpGlyph *font_find(const BmpFont &f, uint32_t cp) {
    int lo = 0, hi = (int)f.count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        uint32_t c = f.glyphs[mid].cp;
        if (c == cp) return &f.glyphs[mid];
        if (c < cp) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    if (cp != '?') return font_find(f, '?');
    return nullptr;
}

int text_width(const BmpFont &f, const char *s, int tracking) {
    int w = 0;
    const char *p = s;
    while (*p) {
        int cp = utf8_next(p);
        const BmpGlyph *g = font_find(f, cp);
        int adv = g ? g->adv : (int)f.ascent / 2;
        w += adv + tracking;
    }
    if (w > 0) w -= tracking;
    return w;
}

static void glyph_blit(Canvas &c, const BmpGlyph *g, const uint8_t *bits, int x, int y,
                       uint16_t color, uint8_t alpha, bool add) {
    if (!g || g->w == 0 || g->h == 0) return;
    const uint8_t *b = bits + g->offset;
    const int rb = (g->w + 7) >> 3;
    for (int r = 0; r < g->h; r++) {
        for (int col = 0; col < g->w; col++) {
            if (b[r * rb + (col >> 3)] & (0x80 >> (col & 7))) {
                if (add) {
                    add_px(c, x + col, y + r, color, alpha);
                } else {
                    blend_px(c, x + col, y + r, color, alpha);
                }
            }
        }
    }
}

int text_draw(Canvas &c, const BmpFont &f, int x, int y, const char *s, uint16_t color,
              uint8_t alpha, int tracking) {
    const char *p = s;
    int cx = x;
    while (*p) {
        int cp = utf8_next(p);
        const BmpGlyph *g = font_find(f, cp);
        if (!g) continue;
        glyph_blit(c, g, f.bits, cx + g->ox, y + g->oy, color, alpha, false);
        cx += g->adv + tracking;
    }
    return cx;
}

int text_centered(Canvas &c, const BmpFont &f, int cx, int y, const char *s, uint16_t color,
                  uint8_t alpha, int tracking) {
    int w = text_width(f, s, tracking);
    return text_draw(c, f, cx - w / 2, y, s, color, alpha, tracking);
}

int text_right(Canvas &c, const BmpFont &f, int rx, int y, const char *s, uint16_t color,
               uint8_t alpha, int tracking) {
    int w = text_width(f, s, tracking);
    return text_draw(c, f, rx - w, y, s, color, alpha, tracking);
}

int text_glow(Canvas &c, const BmpFont &f, int x, int y, const char *s, uint16_t color,
              uint16_t glow, int tracking, int radius, bool centered) {
    int w = text_width(f, s, tracking);
    if (centered) x -= w / 2;
    // 加色辉光：周围多圈偏移，外圈更淡
    for (int ring = radius; ring >= 1; ring--) {
        uint8_t a = (uint8_t)(110 / ring);
        const char *p = s;
        int cx = x;
        while (*p) {
            int cp = utf8_next(p);
            const BmpGlyph *g = font_find(f, cp);
            if (!g) continue;
            for (int dy = -ring; dy <= ring; dy++) {
                for (int dx = -ring; dx <= ring; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    if (abs(dx) != ring && abs(dy) != ring) continue;
                    // 正交偏移更亮一点
                    uint8_t aa = (dx == 0 || dy == 0) ? a : (uint8_t)(a * 3 / 4);
                    glyph_blit(c, g, f.bits, cx + g->ox + dx, y + g->oy + dy, glow, aa, true);
                }
            }
            cx += g->adv + tracking;
        }
    }
    return text_draw(c, f, x, y, s, color, 255, tracking);
}

void transform_frame(const uint16_t *src, uint16_t *dst, int mode) {
    mode &= 3;
    if (mode == 0) {
        if (src != dst) memcpy(dst, src, W * H * sizeof(uint16_t));
        return;
    }
    for (int y = 0; y < H; y++) {
        const uint16_t *srow = src + y * W;
        int dy = (mode == 2 || mode == 3) ? (H - 1 - y) : y;
        uint16_t *drow = dst + dy * W;
        if (mode == 1) {
            for (int x = 0; x < W; x++) drow[W - 1 - x] = srow[x];
        } else if (mode == 2) {
            memcpy(drow, srow, W * sizeof(uint16_t));
        } else {
            for (int x = 0; x < W; x++) drow[W - 1 - x] = srow[x];
        }
    }
}

void transform_point(int &x, int &y, int mode) {
    mode &= 3;
    if (mode == 1 || mode == 3) x = W - 1 - x;
    if (mode == 2 || mode == 3) y = H - 1 - y;
    if (x < 0) x = 0;
    if (x >= W) x = W - 1;
    if (y < 0) y = 0;
    if (y >= H) y = H - 1;
}

}  // namespace gfx
