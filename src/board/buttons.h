#pragma once
#include <stdint.h>

enum {
    BTN_MINUS = 1 << 0,  // GPIO0 BOOT
    BTN_PLUS = 1 << 1,   // GPIO4
    BTN_PWR = 1 << 2,    // GPIO5
};

void buttons_init();
// 消抖后的按键状态位图（1 = 按下）
uint8_t buttons_read();
