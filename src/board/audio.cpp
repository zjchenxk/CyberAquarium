#include "audio.h"

#include <Arduino.h>
#include <Wire.h>
#include <driver/i2s_std.h>
#include <math.h>
#include <string.h>

#include "board_pins.h"
#include "board/bubble_pcm.h"
#include "es8311/es8311.h"

namespace {

constexpr uint32_t kSampleRate = 22050;
constexpr int kChunk = 128;
constexpr float kMaster = 0.60f;

i2s_chan_handle_t s_i2s = nullptr;
es8311_handle_t s_codec = nullptr;
bool s_ready = false;
bool s_enabled = true;
uint8_t s_volume = 15;

// ---------------------------------------------------------------- 合成器
// 环境冒泡声是内嵌的实录水泡循环（bubble_pcm.c），其余音效仍是
// 简单的一阶滤波器、低频正弦和圆滑包络，整体再做一道低通，
// 目标是"水里咕噜咕噜"的轻柔质感，而不是电子提示音。

enum VoiceType : uint8_t {
    V_NONE = 0,
    V_BUBBLE,  // 气泡：实录冒泡声片段
    V_SPLASH,  // 落水：低通噪声 + 低沉扑通
    V_NIBBLE,  // 吃食：含糊短促的"啵"
    V_WHOOSH,  // 窜动：低通带噪声扫频
    V_CHIME,   // 切页：柔和水滴钟音
    V_PINCH,   // 夹手：闷闷的"噗"
    V_HEART,   // 爱心：温暖低五度
    V_STIR,    // 搅水：低通噪声涌动
};

struct Voice {
    uint8_t type;
    float t, dur, amp;
    float f0, f1;
    float phase, phase2;
    float lp, bp;  // 噪声滤波状态
};

constexpr int kMaxVoices = 12;
Voice s_voices[kMaxVoices];

// 环境声状态（实录水泡循环）
uint32_t s_amb_pos = 0;
constexpr float kAmbGain = 1.0f;
float s_out_lp = 0;

float noise() { return (float)((int32_t)esp_random() >> 9) / 4194304.0f; }  // -1~1

Voice *alloc_voice() {
    for (int i = 0; i < kMaxVoices; i++)
        if (s_voices[i].type == V_NONE) return &s_voices[i];
    return nullptr;
}

Voice *spawn(uint8_t type, float dur, float amp, float f0, float f1, float delay = 0.0f) {
    Voice *v = alloc_voice();
    if (!v) return nullptr;
    memset(v, 0, sizeof(*v));
    v->type = type;
    v->t = -delay;
    v->dur = dur;
    v->amp = amp;
    v->f0 = f0;
    v->f1 = f1;
    return v;
}

// 圆滑钟形包络：两端都缓慢起落，避免任何"嘀"的硬起音
float bell(float k) {
    if (k <= 0.0f) return 0.0f;
    if (k >= 1.0f) return 0.0f;
    const float s = sinf(k * 3.14159265f);
    return s * s;
}

int16_t render_sample() {
    const float dt = 1.0f / (float)kSampleRate;
    const float white = noise();

    // 环境声：循环播放内嵌的实录水泡冒泡声（保持原声，不经过合成音效的低通）
    float sample_mix = 0.0f;
    float synth_mix = 0.0f;
    if (kBubblePcmLen > 0) {
        sample_mix = (float)kBubblePcm[s_amb_pos] * (1.0f / 32768.0f) * kAmbGain;
        if (++s_amb_pos >= kBubblePcmLen) s_amb_pos = 0;
    }

    // 音效
    for (int i = 0; i < kMaxVoices; i++) {
        Voice &vc = s_voices[i];
        if (vc.type == V_NONE) continue;
        vc.t += dt;
        if (vc.t < 0) continue;  // 延迟起振
        if (vc.t >= vc.dur) {
            vc.type = V_NONE;
            continue;
        }
        const float k = vc.t / vc.dur;
        switch (vc.type) {
            case V_BUBBLE: {  // 实录水泡：播放循环音频里的一小段，首尾短淡入淡出防爆音
                float e = 1.0f;
                if (vc.t < 0.008f) e = vc.t / 0.008f;
                const float left = vc.dur - vc.t;
                if (left < 0.040f) e *= left / 0.040f;
                if (kBubblePcmLen > 0) {
                    uint32_t idx = (uint32_t)vc.phase + (uint32_t)(vc.t * (float)kSampleRate);
                    if (idx >= kBubblePcmLen) idx %= kBubblePcmLen;
                    sample_mix += (float)kBubblePcm[idx] * (1.0f / 32768.0f) * e * vc.amp;
                }
                break;
            }
            case V_SPLASH: {  // 低通噪声 + 低沉扑通
                const float e = bell(k) * vc.amp;
                vc.lp += 0.09f * (white - vc.lp);
                vc.phase += 6.2831f * (95.0f - 30.0f * k) * dt;
                synth_mix += vc.lp * 2.4f * e + sinf(vc.phase) * 0.75f * e;
                break;
            }
            case V_NIBBLE: {  // 含糊短促的"啵"
                const float f = vc.f0 + (vc.f1 - vc.f0) * k;
                vc.phase += 6.2831f * f * dt;
                synth_mix += sinf(vc.phase) * bell(k) * vc.amp;
                break;
            }
            case V_WHOOSH: {  // 低通带噪声扫频：鱼窜动的水流
                const float f = vc.f0 + (vc.f1 - vc.f0) * k;
                const float c = fminf(0.28f, f * 6.2831f * dt * 1.3f);
                vc.lp += c * (white - vc.lp);
                vc.bp += 0.032f * (vc.lp - vc.bp);
                const float band2 = vc.lp - vc.bp;
                synth_mix += band2 * bell(k) * vc.amp * 1.6f;
                break;
            }
            case V_CHIME: {  // 柔和水滴音：慢起音 + 慢衰减
                const float dec = expf(-vc.t * 3.2f / vc.dur);
                const float atk = fminf(1.0f, vc.t / 0.045f);
                vc.phase += 6.2831f * vc.f0 * dt;
                vc.phase2 += 6.2831f * vc.f0 * 2.0f * dt;
                synth_mix += (sinf(vc.phase) + 0.18f * sinf(vc.phase2)) * dec * atk * vc.amp;
                break;
            }
            case V_PINCH: {  // 闷闷的短"噗"
                const float f = vc.f0 + (vc.f1 - vc.f0) * k;
                vc.phase += 6.2831f * f * dt;
                vc.lp += 0.12f * (white - vc.lp);
                const float e = bell(k) * vc.amp;
                synth_mix += sinf(vc.phase) * e + vc.lp * 1.2f * e;
                break;
            }
            case V_HEART: {  // 温暖低五度双音，带轻微颤音
                const float dec = expf(-vc.t * 3.2f / vc.dur);
                const float vib = 1.0f + 0.010f * sinf(vc.t * 6.2831f * 5.5f);
                vc.phase += 6.2831f * vc.f0 * vib * dt;
                vc.phase2 += 6.2831f * vc.f0 * 1.5f * vib * dt;
                const float atk = fminf(1.0f, vc.t / 0.04f);
                synth_mix += (sinf(vc.phase) + 0.5f * sinf(vc.phase2)) * dec * atk * vc.amp;
                break;
            }
            case V_STIR: {  // 低通噪声涌动
                const float e = bell(k) * vc.amp;
                vc.lp += (0.020f + 0.045f * e) * (white - vc.lp);
                synth_mix += vc.lp * (2.2f + 0.8f * sinf(vc.t * 6.2831f * 1.9f)) * e * 2.0f;
                break;
            }
            default:
                vc.type = V_NONE;
                break;
        }
    }

    // 合成音效整体柔和低通（去掉刺耳高频），实录冒泡声保持原样；最后柔限幅
    s_out_lp += 0.38f * (synth_mix - s_out_lp);
    float out = (sample_mix + s_out_lp) * kMaster * (s_volume / 100.0f);
    if (out > 0.92f) out = 0.92f;
    if (out < -0.92f) out = -0.92f;
    return (int16_t)lrintf(out * 32767.0f);
}

void audio_task(void *) {
    int16_t *buf = (int16_t *)malloc(kChunk * 2 * sizeof(int16_t));  // 立体声
    if (!buf) {
        vTaskDelete(nullptr);
        return;
    }
    for (;;) {
        if (!s_enabled) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        for (int i = 0; i < kChunk; i++) {
            const int16_t s = render_sample();
            buf[2 * i] = s;  // 喇叭接在左声道
            buf[2 * i + 1] = s;
        }
        size_t written = 0;
        if (i2s_channel_write(s_i2s, buf, kChunk * 2 * sizeof(int16_t), &written, portMAX_DELAY) != ESP_OK)
            vTaskDelay(1);
    }
}

}  // namespace

bool audio_init() {
    // 功放先关，等配置好再开，避免上电爆音
    pinMode(PIN_PA_CTRL, OUTPUT);
    digitalWrite(PIN_PA_CTRL, LOW);

    // ES8311（I2C 与触摸共用 Wire）
    s_codec = es8311_create(I2C_NUM_0, ES8311_ADDRESS_0);
    if (!s_codec) {
        Serial.println("[audio] 未找到 ES8311");
        return false;
    }
    const es8311_clock_config_t clk = {
        .mclk_inverted = false,
        .sclk_inverted = false,
        .mclk_from_mclk_pin = true,
        .mclk_frequency = kSampleRate * 256,
        .sample_frequency = (int)kSampleRate,
    };
    if (es8311_init(s_codec, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK ||
        es8311_sample_frequency_config(s_codec, kSampleRate * 256, kSampleRate) != ESP_OK) {
        Serial.println("[audio] ES8311 初始化失败");
        return false;
    }
    es8311_microphone_config(s_codec, false);  // 不用麦克风，只输出
    es8311_voice_volume_set(s_codec, 85, nullptr);

    // I2S：标准菲利普，16 位立体声，主时钟 256 倍
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 6;
    chan_cfg.dma_frame_num = kChunk;
    if (i2s_new_channel(&chan_cfg, &s_i2s, nullptr) != ESP_OK) {
        Serial.println("[audio] I2S 通道创建失败");
        return false;
    }
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kSampleRate),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg =
            {
                .mclk = (gpio_num_t)PIN_I2S_MCLK,
                .bclk = (gpio_num_t)PIN_I2S_BCLK,
                .ws = (gpio_num_t)PIN_I2S_LRCK,
                .dout = (gpio_num_t)PIN_I2S_DOUT,
                .din = I2S_GPIO_UNUSED,
                .invert_flags = {},
            },
    };
    if (i2s_channel_init_std_mode(s_i2s, &std_cfg) != ESP_OK || i2s_channel_enable(s_i2s) != ESP_OK) {
        Serial.println("[audio] I2S 初始化失败");
        return false;
    }

    memset(s_voices, 0, sizeof(s_voices));
    s_ready = true;
    s_enabled = true;
    digitalWrite(PIN_PA_CTRL, HIGH);
    xTaskCreatePinnedToCore(audio_task, "audio", 4096, nullptr, 5, nullptr, 0);
    Serial.println("[audio] 就绪");
    return true;
}

void audio_set_enabled(bool on) {
    if (on && !s_enabled) memset(s_voices, 0, sizeof(s_voices));
    s_enabled = on;
    if (s_ready) digitalWrite(PIN_PA_CTRL, on ? HIGH : LOW);
}

bool audio_enabled() { return s_enabled; }

void audio_set_volume(uint8_t v) {
    if (v > 100) v = 100;
    s_volume = v;
}

uint8_t audio_get_volume() { return s_volume; }

// ---------------------------------------------------------------- 音效

void sfx_bubble(float size) {
    if (!s_ready || !s_enabled || kBubblePcmLen == 0) return;
    if (size < 0.8f) size = 0.8f;
    if (size > 4.0f) size = 4.0f;
    const float dur = 0.30f + size * 0.055f;  // 大泡截取更长的一段
    const uint32_t n = (uint32_t)(dur * kSampleRate);
    const uint32_t start = kBubblePcmLen > n ? esp_random() % (kBubblePcmLen - n) : 0;
    Voice *v = spawn(V_BUBBLE, dur, 0.50f, 0, 0);
    if (v) v->phase = (float)start;
}

void sfx_splash() {
    if (!s_ready || !s_enabled) return;
    spawn(V_SPLASH, 0.26f, 0.42f, 0, 0);
}

void sfx_nibble() {
    if (!s_ready || !s_enabled) return;
    spawn(V_NIBBLE, 0.075f, 0.20f, 300.0f + noise() * 30.0f, 210.0f + noise() * 20.0f);
}

void sfx_whoosh(float power) {
    if (!s_ready || !s_enabled) return;
    if (power < 0.4f) power = 0.4f;
    if (power > 1.6f) power = 1.6f;
    const float base = 175.0f * (0.7f + 0.55f * power);
    spawn(V_WHOOSH, 0.30f + 0.14f * power, 0.20f * power, base, base * 2.4f);
}

void sfx_pinch() {
    if (!s_ready || !s_enabled) return;
    spawn(V_PINCH, 0.09f, 0.24f, 360.0f + noise() * 30.0f, 220.0f);
}

void sfx_heart() {
    if (!s_ready || !s_enabled) return;
    spawn(V_HEART, 0.50f, 0.13f, 330.0f, 0);
}

void sfx_stir() {
    if (!s_ready || !s_enabled) return;
    spawn(V_STIR, 0.70f, 0.50f, 0, 0);
}

void sfx_chime(bool up) {
    if (!s_ready || !s_enabled) return;
    // 上行 G-C-E / 下行 E-C-G，三颗柔和"水滴"，略错开起音
    static const float UP[3] = {392.00f, 523.25f, 659.25f};
    static const float DN[3] = {659.25f, 523.25f, 392.00f};
    const float *n = up ? UP : DN;
    for (int i = 0; i < 3; i++)
        spawn(V_CHIME, 0.32f, 0.14f, n[i], 0, 0.085f * i);
}

void sfx_boot() {
    if (!s_ready || !s_enabled) return;
    // 三声轻柔的咕噜，像刚接通的水族箱气泵
    spawn(V_BUBBLE, 0.34f, 0.55f, 0, 0, 0.00f);
    spawn(V_BUBBLE, 0.32f, 0.50f, 0, 0, 0.18f);
    spawn(V_BUBBLE, 0.30f, 0.45f, 0, 0, 0.36f);
}
