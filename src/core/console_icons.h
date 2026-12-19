#pragma once
// 手机控制台卡通品种图标：由 tools/gen_console_icons.py 从 assets/cartoon/ 生成。
#include <stdint.h>

namespace console_icons {

struct Icon {
    const uint8_t *data;  // PNG 字节
    uint16_t len;
};

constexpr uint8_t COUNT = 12;  // 0..10 鱼，11 螃蟹
const Icon &get(uint8_t i);

}  // namespace console_icons
