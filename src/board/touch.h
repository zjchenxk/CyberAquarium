#pragma once
#include <stdint.h>

bool touch_init();
// 读当前触摸点（屏幕原始坐标 0..239）；无触摸返回 false
bool touch_poll(int16_t *x, int16_t *y);
