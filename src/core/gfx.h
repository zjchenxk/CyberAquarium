#pragma once
// 240x240 RGB565 软件画布：几何图元、混合/叠加、位图文字、字符网格字形、棱镜画面变换。
#include <stddef.h>
#include <stdint.h>

struct BmpFont;
struct BmpGlyph;

namespace gfx {

constexpr int W = 240;
constexpr int H = 240;

// 0xRRGGBB -> RGB565
constexpr uint16_t rgb(uint32_t hex) {
    return (uint16_t)(((hex >> 8) & 0xF800) | ((hex >> 5) & 0x07E0) | ((hex >> 3) & 0x001F));
}

struct Canvas {
    uint16_t *px;
    int cx0, cy0, cx1, cy1;  // 裁剪区 [cx0,cx1) x [cy0,cy1)

    void set_clip(int x0, int y0, int x1, int y1);
    void reset_clip();
};

uint16_t mix565(uint16_t a, uint16_t b, int t);  // t=0 -> a, 256 -> b
uint16_t scale565(uint16_t a, int k);            // k/256 亮度

void fill(Canvas &c, uint16_t color);
void fill_rect(Canvas &c, int x, int y, int w, int h, uint16_t color);
void blend_rect(Canvas &c, int x, int y, int w, int h, uint16_t color, uint8_t alpha);
// 垂直渐变混合：顶部 (top, a_top) -> 底部 (bottom, a_bottom)
void vgradient(Canvas &c, int x, int y, int w, int h, uint16_t top, uint8_t a_top,
               uint16_t bottom, uint8_t a_bottom);
// 垂直加色渐变
void add_vgradient(Canvas &c, int x, int y, int w, int h, uint16_t top, int k_top,
                   uint16_t bottom, int k_bottom);

void blend_px(Canvas &c, int x, int y, uint16_t color, uint8_t alpha);
void add_px(Canvas &c, int x, int y, uint16_t color, uint8_t alpha);

void hline(Canvas &c, int x0, int x1, int y, uint16_t color, uint8_t alpha = 255);
void vline(Canvas &c, int x, int y0, int y1, uint16_t color, uint8_t alpha = 255);
void line(Canvas &c, int x0, int y0, int x1, int y1, uint16_t color, uint8_t alpha = 255);
void round_rect_stroke(Canvas &c, int x, int y, int w, int h, int r, uint16_t color,
                       uint8_t alpha = 255);
void circle_stroke(Canvas &c, int cx, int cy, int r, uint16_t color, uint8_t alpha = 255);
void fill_ellipse_alpha(Canvas &c, int cx, int cy, int rx, int ry, uint16_t color, uint8_t alpha);

// 字符网格字形（GRID_FONT 的 code），x/y 为格子的左上角像素
void grid_glyph(Canvas &c, int x, int y, uint8_t code, uint16_t color, uint8_t alpha = 255);
void grid_glyph_add(Canvas &c, int x, int y, uint8_t code, uint16_t color, uint8_t alpha);
// 按 scale256/256 倍率放大的网格字形（最近邻，笔画保持细线）
void grid_glyph_scaled(Canvas &c, int x, int y, uint8_t code, uint16_t color,
                       uint8_t alpha, int scale256);
void grid_glyph_add_scaled(Canvas &c, int x, int y, uint8_t code, uint16_t color,
                           uint8_t alpha, int scale256);

// UTF-8 位图文字
int utf8_next(const char *&s);
const BmpGlyph *font_find(const BmpFont &f, uint32_t cp);
int text_width(const BmpFont &f, const char *s, int tracking = 0);
int text_draw(Canvas &c, const BmpFont &f, int x, int y, const char *s, uint16_t color,
              uint8_t alpha = 255, int tracking = 0);
int text_centered(Canvas &c, const BmpFont &f, int cx, int y, const char *s,
                  uint16_t color, uint8_t alpha = 255, int tracking = 0);
int text_right(Canvas &c, const BmpFont &f, int rx, int y, const char *s,
               uint16_t color, uint8_t alpha = 255, int tracking = 0);
// 带加色辉光的文字
int text_glow(Canvas &c, const BmpFont &f, int x, int y, const char *s, uint16_t color,
              uint16_t glow, int tracking = 0, int radius = 1, bool centered = false);

// 棱镜显示变换：0 不翻转 / 1 左右镜像 / 2 上下翻转 / 3 旋转 180°
void transform_frame(const uint16_t *src, uint16_t *dst, int mode);
void transform_point(int &x, int &y, int mode);

}  // namespace gfx
