#pragma once
// 卡通鱼缸精灵：由 tools/build_cartoon.py 从 assets/cartoon/ 的透明底 PNG 生成的逐帧动画。
#include <stdint.h>

#include "gfx.h"

namespace cartoon {

enum SpriteId : uint8_t {
    SPR_CLOWN = 0,     // 小丑鱼
    SPR_ZEBRA,         // 斑马鱼
    SPR_YELLOW_ANGEL,  // 黄天使
    SPR_BLUE_ANGEL,    // 蓝天使
    SPR_CYAN_ANGEL,    // 青天使
    SPR_ANGELFISH,     // 神仙鱼
    SPR_PURPLE_TETRA,  // 紫灯鱼
    SPR_BLUE_TETRA,    // 蓝灯鱼
    SPR_BUTTERFLY,     // 蝴蝶鱼
    SPR_GOLDFISH,      // 金鱼
    SPR_MANTA,         // 魔鬼鱼
    SPR_JELLY,         // 水母
    SPR_SEAHORSE,      // 海马
    SPR_CRAB,          // 螃蟹
    SPR_PLANT1,        // 水草1
    SPR_PLANT2,        // 水草2
    SPR_PLANT3,        // 水草3
    SPR_PLANT4,        // 水草4
    SPR_COUNT
};

struct Sprite {
    const uint8_t *data;   // nframes * w * h 字节；每字节 = (调色板下标 << 3) | 3bit alpha
    const uint16_t *pal;   // 调色板 RGB565
    uint16_t w, h;
    uint8_t nframes;
    uint8_t ncolors;
};

const Sprite &sprite(uint8_t id);

// 以 (cx, cy) 为中心绘制指定帧。flip=水平翻转（朝左），shade=亮度 0..256，
// alpha_k=整体透明度 0..256（用于淡入淡出）。
void draw(gfx::Canvas &c, uint8_t id, int frame, int cx, int cy, bool flip = false,
          int shade = 256, int alpha_k = 256);

}  // namespace cartoon
