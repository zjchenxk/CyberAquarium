#pragma once
// QMI8658 加速度计（用于左右倾斜切页）
bool imu_init();
// 读取原始三轴加速度（单位 g，板载坐标系）
bool imu_read(float &x, float &y, float &z);
