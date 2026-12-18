#include "display.h"

#include <Arduino.h>
#include <Arduino_GFX_Library.h>

#include "board_pins.h"

// 与微雪官方 BSP 一致：背光 5kHz PWM，10 位分辨率
#define BL_LEDC_FREQ_HZ 5000
#define BL_LEDC_RES_BITS 10
#define BL_LEDC_DUTY_MAX 1023

static Arduino_DataBus *s_bus = nullptr;
static Arduino_GFX *s_gfx = nullptr;
static uint8_t s_backlight = 100;

bool display_init() {
    s_bus = new Arduino_ESP32SPI(PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_MOSI, GFX_NOT_DEFINED);
    // 第 4 个参数 true = IPS 屏开启颜色反色（官方 IDF 示例里是 invert_color(true)）
    s_gfx = new Arduino_ST7789(s_bus, PIN_LCD_RST, 0, true, LCD_W, LCD_H);
    if (!s_gfx->begin()) {
        Serial.println("[display] 面板初始化失败");
        return false;
    }
    s_gfx->fillScreen(RGB565_BLACK);
    return true;
}

void display_backlight_init() {
    if (!ledcAttach(PIN_LCD_BL, BL_LEDC_FREQ_HZ, BL_LEDC_RES_BITS)) {
        Serial.println("[display] 背光 PWM 初始化失败");
    }
    display_set_backlight(s_backlight);
}

void display_set_backlight(uint8_t percent) {
    if (percent > 100) percent = 100;
    s_backlight = percent;
    uint32_t duty = (uint32_t)percent * BL_LEDC_DUTY_MAX / 100;
    ledcWrite(PIN_LCD_BL, duty);
}

uint8_t display_get_backlight() { return s_backlight; }

uint32_t display_push_frame(const uint16_t *pixels) {
    if (!s_gfx) return 0;
    uint32_t t0 = micros();
    s_gfx->draw16bitRGBBitmap(0, 0, const_cast<uint16_t *>(pixels), LCD_W, LCD_H);
    return micros() - t0;
}
