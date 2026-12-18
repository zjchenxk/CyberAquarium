#include "power.h"

#include <Arduino.h>

#include "board_pins.h"

// 官方 BSP：电池电压经 3 倍分压接到 GPIO1（ADC1 通道 0）
#define BAT_ADC_DIVIDER 3.0f

void power_init() {
    // 电池供电时必须尽早拉高，否则按下 PWR 松手后就会断电
    pinMode(PIN_BAT_EN, OUTPUT);
    digitalWrite(PIN_BAT_EN, HIGH);

    pinMode(PIN_CHG_STAT, INPUT_PULLUP);

    analogReadResolution(12);
    analogSetPinAttenuation(PIN_BAT_ADC, ADC_11db);
}

float power_battery_voltage() {
    uint32_t mv = analogReadMilliVolts(PIN_BAT_ADC);
    return (mv / 1000.0f) * BAT_ADC_DIVIDER;
}

bool power_is_charging() { return digitalRead(PIN_CHG_STAT) == LOW; }

void power_off() { digitalWrite(PIN_BAT_EN, LOW); }
