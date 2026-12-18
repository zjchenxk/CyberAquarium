#pragma once

void power_init();
float power_battery_voltage();  // 电池电压 V
bool power_is_charging();       // CHG_STAT 低 = 充电中
void power_off();               // 拉低 BAT_EN 断电（USB 供电时仅停机）
