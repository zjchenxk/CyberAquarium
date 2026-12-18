#include "buttons.h"

#include <Arduino.h>

#include "board_pins.h"

#define DEBOUNCE_MS 20

static const int8_t s_pins[3] = {PIN_KEY_MINUS, PIN_KEY_PLUS, PIN_KEY_PWR};
static uint8_t s_stable = 0;
static uint8_t s_last_raw = 0;
static uint32_t s_last_change = 0;

void buttons_init() {
    for (int i = 0; i < 3; i++) pinMode(s_pins[i], INPUT_PULLUP);
}

uint8_t buttons_read() {
    uint8_t raw = 0;
    for (int i = 0; i < 3; i++) {
        if (digitalRead(s_pins[i]) == LOW) raw |= (uint8_t)(1 << i);
    }
    uint32_t now = millis();
    if (raw != s_last_raw) {
        s_last_raw = raw;
        s_last_change = now;
    } else if (now - s_last_change >= DEBOUNCE_MS) {
        s_stable = raw;
    }
    return s_stable;
}
