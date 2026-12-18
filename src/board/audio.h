#pragma once
#include <stdint.h>

// ES8311 + I2S 合成器：环境水流声 + 事件音效（气泡/落水/吃食/窜动/夹手/爱心/搅水/切页提示音）
bool audio_init();
void audio_set_enabled(bool on);
bool audio_enabled();
void audio_set_volume(uint8_t v);
uint8_t audio_get_volume();

void sfx_bubble(float size);     // size 1~4，大气泡音调更低
void sfx_splash();               // 鱼食落水 / 水面落点
void sfx_nibble();               // 鱼吃食
void sfx_whoosh(float power);    // 鱼加速窜动 / 受惊水流声，power 0.6~1.5
void sfx_pinch();                // 螃蟹夹手
void sfx_heart();                // 摸鱼冒爱心
void sfx_stir();                 // 搅水
void sfx_chime(bool up);         // 切页提示音（上行 / 下行）
void sfx_boot();                 // 开机气泡三连
