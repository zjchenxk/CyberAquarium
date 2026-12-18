// 自动生成，勿手改。生成脚本：tools/gen_font.py
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BmpGlyph {
    uint32_t cp;      // Unicode 码点
    uint16_t offset;  // bits 内字节偏移
    uint8_t w, h;     // ink 位图尺寸
    uint8_t adv;      // 前进宽度
    int8_t ox, oy;    // 相对 (x, y=行顶) 的偏移
    uint8_t flags;
} BmpGlyph;

typedef struct BmpFont {
    const BmpGlyph *glyphs;  // 按 cp 升序
    uint16_t count;
    const uint8_t *bits;     // 每行 (w+7)/8 字节，MSB 在左
    uint8_t line_h;
    uint8_t ascent;
} BmpFont;

// 9x12 字符网格：bit x (0..8) = 从左数第 x 列
extern const uint16_t GRID_FONT[256][12];

extern const BmpFont FONT_UI;     // 微软雅黑粗体 16px
extern const BmpFont FONT_UI_L;   // 微软雅黑粗体 24px
extern const BmpFont FONT_TITLE;  // Consolas Bold 24px
extern const BmpFont FONT_BIG;    // Consolas Bold 56px（数字/符号）

#ifdef __cplusplus
}
#endif
