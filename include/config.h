#pragma once
// 全局可调参数。改完重新编译烧录即可。

namespace cfg {

// ---------------------------------------------------------------- 显示 / 棱镜
// 棱镜显示方向（0 不翻转 / 1 左右镜像 / 2 上下翻转 / 3 旋转 180°）。
// 直接看屏幕（不放棱镜）默认 0 = 正常；放上 30mm 分光棱镜（屏幕朝上、斜面向着自己）
// 通常需要改成 2（上下翻转）。用 PLUS 长按 / 网页 / 串口 'x' 循环切换，满意后自动存进 NVS。
constexpr int kDefaultTransform = 0;

// ---------------------------------------------------------------- 系统
constexpr const char *kFwVersion = "1.2.3";

// 帧率上限
constexpr int kFps = 30;

// 白天亮度 0~100
constexpr int kDefaultBrightness = 85;

// 默认音量 0~100
constexpr int kDefaultVolume = 15;

// 鱼缸画面风格：0 = ASCII 字符画，1 = 卡通精灵（assets/cartoon）
// 可在手机端控制台「画面风格」或串口 'k' 随时切换，自动存入 NVS
constexpr int kDefaultStyle = 1;

// ---------------------------------------------------------------- 倾斜切页
// 把板子竖直立起来时，水平轴（左右方向）的重力分量约 0~1g。
// 倾斜角超过进入阈值切页，回到阈值一半以内才允许下一次切换（滞回）。
constexpr float kTiltEnterDeg = 27.0f;   // 超过这个角度触发切页
constexpr float kTiltExitDeg = 12.0f;    // 回落多少度后解除
constexpr float kTiltMinG = 0.85f;       // 横竖方向合加速度不足时视为平放，不触发
constexpr uint32_t kTiltCooldownMs = 900; // 两次切页的最小间隔
// 传感器方向修正：默认板子坐标系 +X 向右、+Y 向上。
// 如果左右倾斜切页方向反了，把 kImuTiltSign 改成 -1；如果轴不对，把 kImuSwapXY 改成 true。
constexpr bool kImuSwapXY = false;
constexpr int kImuTiltSign = 1;

// ---------------------------------------------------------------- 触摸
constexpr int kDoubleTapMs = 320;   // 两次点击的最大间隔
constexpr int kDoubleTapDistPx = 34; // 两次点击的最大位移（逻辑像素）
constexpr int kTapMaxMs = 260;      // 单次点击的按下时长上限
// 按下需连续保持的最短时间与允许的采样丢失间隔：滤掉分光棱镜压在电容屏上
// 改变基线后 CST816 偶发的瞬态虚假触摸（否则会被当成点击凑成双击误喂食）
constexpr int kTouchConfirmMs = 45;
constexpr int kTouchConfirmGapMs = 8;

// ---------------------------------------------------------------- 夜间
constexpr int kNightStartHour = 22;
constexpr int kNightEndHour = 7;
constexpr float kNightDimK = 0.55f;

// ---------------------------------------------------------------- 网络
constexpr const char *kApPrefix = "CyberTank-";
constexpr const char *kApPass = "12345678";
constexpr const char *kWxHost = "http://api.open-meteo.com";

}  // namespace cfg
