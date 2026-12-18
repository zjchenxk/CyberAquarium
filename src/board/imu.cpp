#include "imu.h"

#include <Arduino.h>
#include <Wire.h>

#include "SensorQMI8658.hpp"
#include "board_pins.h"

static SensorQMI8658 s_imu;
static bool s_ready = false;

bool imu_init() {
    // Wire 已由 touch_init() 启动，这里传入相同引脚即可
    if (!s_imu.begin(Wire, QMI8658_L_SLAVE_ADDRESS, PIN_I2C_SDA, PIN_I2C_SCL)) {
        Serial.println("[imu] 未找到 QMI8658");
        return false;
    }
    s_imu.configAccelerometer(SensorQMI8658::ACC_RANGE_4G, SensorQMI8658::ACC_ODR_125Hz);
    s_imu.enableAccelerometer();
    s_ready = true;
    Serial.printf("[imu] QMI8658 就绪 (WHOAMI=0x%02X)\n", s_imu.whoAmI());
    return true;
}

bool imu_read(float &x, float &y, float &z) {
    if (!s_ready) return false;
    return s_imu.getAccelerometer(x, y, z);
}
