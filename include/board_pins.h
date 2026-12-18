#pragma once
// 微雪 ESP32-S3-Touch-LCD-1.54 板载引脚
// 来源：官方文档 https://docs.waveshare.net/ESP32-S3-Touch-LCD-1.54 的引脚定义表

// 屏幕 ST7789（SPI，240x240）
#define PIN_LCD_SCLK 38
#define PIN_LCD_MOSI 39
#define PIN_LCD_CS   21
#define PIN_LCD_DC   45
#define PIN_LCD_RST  40
#define PIN_LCD_BL   46  // 背光，LEDC PWM 调光

// I2C 总线：触摸 CST816、IMU QMI8658、声卡 ES8311 共用
#define PIN_I2C_SDA  42
#define PIN_I2C_SCL  41
#define PIN_TP_INT   48
#define PIN_TP_RST   47

// 音频 ES8311（I2S）
#define PIN_I2S_MCLK 8
#define PIN_I2S_BCLK 9
#define PIN_I2S_LRCK 10
#define PIN_I2S_DOUT 12  // ESP32 -> 声卡
#define PIN_PA_CTRL  7   // 功放使能，高电平有效

// 电源
#define PIN_BAT_EN   2   // 拉高才能在电池供电时保持开机
#define PIN_BAT_ADC  1   // 电池电压 ADC，分压比 3.0
#define PIN_CHG_STAT 3   // 充电状态，低电平 = 正在充电

// 按键（低电平按下）
#define PIN_KEY_MINUS 0  // BOOT 键
#define PIN_KEY_PLUS  4
#define PIN_KEY_PWR   5

// IMU QMI8658 中断（轮询读取，不用中断）
#define PIN_IMU_INT  6

#define LCD_W 240
#define LCD_H 240
