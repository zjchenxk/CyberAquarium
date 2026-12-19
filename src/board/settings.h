#pragma once
#include <stdint.h>

#include "core/ascii_tank.h"

struct Settings {
    uint8_t brightness = 85;
    uint8_t volume = 15;
    bool sound_on = true;
    uint8_t transform = 2;  // 0 无 / 1 左右镜像 / 2 上下 / 3 旋转 180°
    uint8_t style = 1;      // 0 = ASCII 字符画 / 1 = 卡通精灵
};

void settings_load(Settings &s);
void settings_save(const Settings &s);

// 鱼缸存档（NVS blob）与上次保存时的 Unix 时间（用于离线饱和扣减）
void tank_store_save(const tank::TankSave &ts, uint32_t epoch);
bool tank_store_load(tank::TankSave &ts, uint32_t *epoch);
