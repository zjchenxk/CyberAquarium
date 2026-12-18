#pragma once
#include <stdint.h>

bool display_init();
void display_backlight_init();
void display_set_backlight(uint8_t percent);
uint8_t display_get_backlight();
// 推送一帧 240x240 RGB565；返回耗时（微秒）
uint32_t display_push_frame(const uint16_t *pixels);
