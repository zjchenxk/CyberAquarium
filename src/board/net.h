#pragma once
// 网络模块：WiFi 配网（AP 热点 + 强制门户）、手机控制页（STA）、NTP 对时、Open-Meteo 天气。
// 全部跑在独立 FreeRTOS 任务里（核心 0，低优先级），不阻塞渲染。
#include <stdint.h>

struct NetStatus {
    volatile int mode = 2;  // 0 = AP 配网, 1 = STA, 2 = 未启动
    volatile bool connected = false;
    char ap_name[24] = "";
    char ssid[33] = "";  // STA 已保存/正在连接的网络名
    char ip[16] = "";
    volatile int rssi = 0;
    volatile bool time_ok = false;
    volatile bool wx_ok = false;
    volatile float wx_temp = 0, wx_feels = 0, wx_wind = 0;
    volatile int wx_humidity = 0, wx_code = -1, wx_is_day = 1;
    char wx_text[16] = "";
    char city[24] = "";
    volatile uint32_t wx_ms = 0;    // 最近一次天气成功时刻（millis）
    volatile uint32_t sync_ms = 0;  // NTP 首次同步时刻（millis，0 = 尚未）
};

enum NetCmdId : uint8_t {
    NCMD_FEED = 1,
    NCMD_PAGE_NEXT,
    NCMD_PAGE_PREV,
    NCMD_PAGE_SET,
    NCMD_FISH_PLUS,
    NCMD_FISH_MINUS,
    NCMD_CLEAR_WATER,
    NCMD_RESCAPE,
    NCMD_STIR,
    NCMD_BRIGHT,
    NCMD_VOL,
    NCMD_SOUND_TOGGLE,
    NCMD_SOUND_SET,
    NCMD_TRANSFORM_NEXT,
    NCMD_TRANSFORM_SET,
    NCMD_FISH_ADD,
    NCMD_FISH_RELEASE,
    NCMD_STYLE_SET,
};

struct NetCmdMsg {
    uint8_t cmd;
    int v;   // 命令参数 1（页码 / 亮度 / 音量 / 品种等）
    int v2;  // 命令参数 2（数量等）
};

// 网页控制台显示的状态（主循环写，网页读）
struct ApiSnapshot {
    int page = 0, fish = 0, sat = 0, sat_low = 100, bright = 85, vol = 15, sound_on = 1,
        transform = 0, style = 1;
    int bat_pct = 0, charging = 0, bat_present = 0;
    float bat_v = 0;
    uint32_t uptime_s = 0;
    uint32_t heap_kb = 0, psram_free_kb = 0, psram_total_kb = 0;
    int reset_reason = 0;
    uint8_t fish_sp[8] = {0};
    uint8_t fish_sat[8] = {0};
};

void net_init();
NetStatus net_status();
bool net_poll_cmd(NetCmdMsg &out);
void net_set_snapshot(const ApiSnapshot &s);
