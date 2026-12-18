#include "touch.h"

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>

#include "TouchDrvCSTXXX.hpp"
#include "board_pins.h"

static TouchDrvCSTXXX s_touch;
static bool s_ready = false;

bool touch_init() {
    // I2C 总线由这里创建：触摸、声卡、传感器共用
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    pinMode(PIN_TP_INT, INPUT);
    s_touch.setPins(PIN_TP_RST, PIN_TP_INT);
    s_ready = s_touch.begin(Wire, CST816_SLAVE_ADDRESS, PIN_I2C_SDA, PIN_I2C_SCL);
    if (s_ready) {
        int16_t rx = 0, ry = 0;
        s_touch.getResolution(&rx, &ry);
        Serial.printf("[touch] 初始化 OK，芯片分辨率 %d x %d\n", rx, ry);
        s_touch.setMaxCoordinates(LCD_W, LCD_H);
    } else {
        Serial.println("[touch] 未找到触摸芯片");
    }
    return s_ready;
}

bool touch_poll(int16_t *x, int16_t *y) {
    if (!s_ready) return false;
    // CST816 触摸期间 INT 为低，先看引脚再读 I2C，省总线
    if (digitalRead(PIN_TP_INT) != LOW) return false;
    int16_t tx = 0, ty = 0;
    uint8_t n = s_touch.getPoint(&tx, &ty, 1);
    if (n == 0) return false;
    if (tx < 0) tx = 0;
    if (ty < 0) ty = 0;
    if (tx >= LCD_W) tx = LCD_W - 1;
    if (ty >= LCD_H) ty = LCD_H - 1;
    *x = tx;
    *y = ty;
    return true;
}
