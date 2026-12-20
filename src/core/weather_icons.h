#pragma once
// 卡通天气图标：由 tools/gen_weather_icons.py 生成（64x64，32 色 + 3bit alpha）。
#include <stdint.h>

#include "gfx.h"

namespace weather_icons {

enum Id : uint8_t {
    SUN = 0,
    MOON,
    PARTLY_DAY,
    PARTLY_NIGHT,
    CLOUD,
    FOG,
    RAIN,
    SNOW,
    THUNDER,
    COUNT
};

struct Icon {
    const uint8_t *data;  // 64x64 字节；每字节 = (调色板下标 << 3) | 3bit alpha
    const uint16_t *pal;  // 调色板 RGB565
    uint16_t w, h;
};

const Icon &get(uint8_t id);

// 以 (cx, cy) 为中心绘制；alpha_k 整体透明度 0..256
void draw(gfx::Canvas &c, uint8_t id, int cx, int cy, int alpha_k = 256);

}  // namespace weather_icons
