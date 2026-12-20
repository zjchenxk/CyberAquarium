#pragma once
// 信息页：状态 / 天气 / 时间 / 电量 / 网络，以及切页过渡与 toast 浮层。
#include <stdint.h>

#include "ascii_tank.h"
#include "gfx.h"

namespace pages {

enum PageId : uint8_t {
    PAGE_TANK = 0,
    PAGE_STATUS,
    PAGE_WEATHER,
    PAGE_CLOCK,
    PAGE_BATTERY,
    PAGE_NET,
    PAGE_COUNT,
};

struct SystemInfo {
    bool time_ok = false;
    int year = 2026, mon = 1, day = 1;
    int hour = 0, min = 0, sec = 0;
    int wday = 0;  // 0=周日

    bool wx_ok = false;
    float wx_temp = 0, wx_feels = 0, wx_wind = 0;
    int wx_humidity = 0;
    int wx_code = -1;
    bool wx_is_day = true;
    const char *wx_text = "";
    const char *city = "";
    int wx_age_min = 0;

    bool bat_present = false, charging = false;
    float bat_v = 0;
    int bat_pct = 0;

    int net_mode = 0;  // 0=AP 配网, 1=STA, 2=关闭
    bool net_connected = false;
    const char *net_ssid = "";
    const char *ip = "";
    const char *ap_name = "";
    int rssi = 0;

    bool sound_on = true;
    int volume = 15;
    int brightness = 85;
    int style = 1;  // 0 = ASCII 字符画 / 1 = 卡通精灵
    int status_fish = 0;  // 状态页当前查看的小鱼下标
};

const char *page_key(int page);   // "tank"/"status"/"weather"/"clock"/"battery"/"net"
const char *page_title(int page); // 中文标题

// 电量页底部的音量滑块：命中判定与像素->音量(0~100)换算
bool battery_volume_hit(int x, int y);
uint8_t battery_volume_from_px(int x);

// 状态页的 < / > 切换按钮：返回 -1（<）、+1（>）或 0（未命中）
int status_btn_hit(int x, int y);

void render_page(gfx::Canvas &c, PageId page, tank::Tank &tk, const SystemInfo &info, float t);
// 切页过渡：旧页占 [0, split)，新页占 [split, W)，分界处一条亮线
void render_page_wipe(gfx::Canvas &c, PageId from, PageId to, int split, tank::Tank &tk,
                      const SystemInfo &info, float t);
// 中间胶囊提示；alpha 0..255 同时控制底与文字
void render_toast(gfx::Canvas &c, const char *text, int alpha);

}  // namespace pages
