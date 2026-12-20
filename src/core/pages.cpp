// 信息页渲染：与鱼缸页共用同一套深色全息边框风格。
#include "core/pages.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/font_gen.h"
#include "core/weather_icons.h"

namespace pages {

namespace {

using gfx::H;
using gfx::W;

// 调色板（与鱼缸页一致）
constexpr uint32_t C_OUTER = 0x02080b, C_BG_TOP = 0x061a20, C_BG_BOT = 0x031116;
constexpr uint32_t C_SCAN = 0x0c2c33;
constexpr uint32_t C_FRAME = 0x2dbea8, C_FRAME_HI = 0x63f7e8;
constexpr uint32_t C_BRIGHT = 0xc9fbf6, C_MAIN = 0x9ffcff, C_DIM = 0x5ea9ab;
constexpr uint32_t C_ACCENT = 0xffe28a, C_PINK = 0xff8ada, C_WARN = 0xffc457;
constexpr uint32_t C_ALARM = 0xff6b6b, C_GREEN = 0x8affd0, C_GOLD = 0xffd86b;

uint16_t C(uint32_t hex) { return gfx::rgb(hex); }

// 柔和辉光色（主色的暗一档）
constexpr uint32_t G_CYAN = 0x26838a, G_WARM = 0x6b4a18, G_GREEN = 0x1f6b52, G_ALARM = 0x6b2424;

// 电量页底部的音量滑块
constexpr int kVolX0 = 118, kVolX1 = 216, kVolY = 216, kVolBH = 8;
constexpr int kVolHitTop = 204;

// 状态页的小鱼切换按钮（< 在左，> 在右）
constexpr int kStBtnW = 46, kStBtnH = 46, kStBtnY = 160;
constexpr int kStBtnLX = 10, kStBtnRX = W - 10 - kStBtnW;
constexpr int kStHitTop = 132;  // 下半区整片左右半屏都可换鱼

// 饱食度颜色分级：<15% 红 / <40% 琥珀 / 其余亮青
void sat_colors(float sat, uint16_t &col, uint16_t &glow) {
    if (sat < 15.0f) {
        col = C(C_ALARM);
        glow = C(G_ALARM);
    } else if (sat < 40.0f) {
        col = C(C_WARN);
        glow = C(G_WARM);
    } else {
        col = C(C_BRIGHT);
        glow = C(G_CYAN);
    }
}

void draw_chrome(gfx::Canvas &c) {
    gfx::fill(c, C(C_OUTER));
    gfx::vgradient(c, 0, 0, W, H, C(C_BG_TOP), 255, C(C_BG_BOT), 255);
    gfx::vgradient(c, 0, 0, W, 60, C(0x0e3540), 110, C(C_BG_BOT), 0);
    for (int y = 2; y < H; y += 4) gfx::hline(c, 0, W - 1, y, C(C_SCAN), 70);
}

void draw_title(gfx::Canvas &c, const char *zh, const char *en) {
    gfx::text_glow(c, FONT_UI_L, 22, 20, zh, C(C_BRIGHT), C(G_CYAN), 1, 1, false);
    gfx::text_right(c, FONT_TITLE, 218, 20, en, C(C_DIM), 255, 2);
    gfx::hline(c, 22, 217, 51, C(C_FRAME), 120);
    gfx::fill_rect(c, 21, 49, 2, 4, C(C_FRAME_HI));
    gfx::fill_rect(c, 217, 49, 2, 4, C(C_FRAME_HI));
}

// 鱼缸页顶部状态：左侧 SAT AVG xx%（颜色跟最饿的鱼），右侧 鱼数/容量
void draw_tank_hud(gfx::Canvas &c, const tank::Tank &tk) {
    constexpr int kY = 0;   // 16px 字体墨迹高 12px，落在顶部留白内（y≈3..15）
    constexpr int kPadX = 12;

    char buf[24];
    float avg = tk.sat_avg();
    if (avg < 0) avg = 0;
    if (avg > 100) avg = 100;
    snprintf(buf, sizeof(buf), "%d%%", (int)lroundf(avg));

    uint16_t valCol = C(C_BRIGHT), glowCol = C(G_CYAN);
    sat_colors(tk.sat_low(), valCol, glowCol);

    const int lx = kPadX;
    gfx::text_glow(c, FONT_UI, lx, kY, "SAT AVG", C(C_DIM), C(G_CYAN), 1, 1, false);
    const int vx = lx + gfx::text_width(FONT_UI, "SAT AVG", 1) + 6;
    gfx::text_glow(c, FONT_UI, vx, kY, buf, valCol, glowCol, 1, 1, false);

    char cap[8];
    snprintf(buf, sizeof(buf), "%d", tk.fish_count());
    snprintf(cap, sizeof(cap), "/%d", tank::Tank::MAX_FISH);
    const int capW = gfx::text_width(FONT_UI, cap, 1);
    const int cntW = gfx::text_width(FONT_UI, buf, 1);
    const int rx = W - kPadX;
    gfx::text_glow(c, FONT_UI, rx - capW - cntW - 1, kY, buf, C(C_BRIGHT), C(G_CYAN), 1, 1,
                   false);
    gfx::text_glow(c, FONT_UI, rx - capW, kY, cap, C(C_DIM), C(G_CYAN), 1, 1, false);
}

void draw_ticks(gfx::Canvas &c, int page) {
    const int n = PAGE_COUNT, tw = 14, gap = 5;
    const int total = n * tw + (n - 1) * gap;
    int x = (W - total) / 2;
    for (int i = 0; i < n; i++, x += tw + gap) {
        if (i == page) {
            gfx::blend_rect(c, x - 1, 11, tw + 2, 6, C(C_FRAME_HI), 44);
            gfx::fill_rect(c, x, 12, tw, 3, C(C_FRAME_HI));
        } else {
            gfx::fill_rect(c, x, 13, tw, 2, C(0x1c565a));
        }
    }
}

// 9x12 网格字形按整数倍放大
void art_glyph(gfx::Canvas &c, int x, int y, uint8_t code, int sx, int sy, uint16_t color,
               uint8_t alpha, bool add) {
    const uint16_t *rows = GRID_FONT[code];
    for (int r = 0; r < 12; r++) {
        const uint16_t m = rows[r];
        if (!m) continue;
        for (int col = 0; col < 9; col++) {
            if (!(m & (1u << col))) continue;
            const int px = x + col * sx, py = y + r * sy;
            for (int yy = 0; yy < sy; yy++) {
                for (int xx = 0; xx < sx; xx++) {
                    if (add) {
                        gfx::add_px(c, px + xx, py + yy, color, alpha);
                    } else {
                        gfx::blend_px(c, px + xx, py + yy, color, alpha);
                    }
                }
            }
        }
    }
}

// 8 列 ASCII 图标，2 倍放大（单字宽约 12px，步进 13px；行步进 20px）
constexpr int ART_SX = 2, ART_SY = 2, STEP_X = 13, STEP_Y = 20;

void draw_art(gfx::Canvas &c, const char *const *rows, int n, int x, int y, uint16_t color) {
    for (int r = 0; r < n; r++) {
        const char *row = rows[r];
        for (int col = 0; row[col]; col++) {
            const uint8_t code = (uint8_t)row[col];
            if (code <= 0x20) continue;
            const int gx = x + col * STEP_X, gy = y + r * STEP_Y;
            art_glyph(c, gx - 1, gy, code, ART_SX, ART_SY, color, 26, true);
            art_glyph(c, gx + 1, gy, code, ART_SX, ART_SY, color, 26, true);
            art_glyph(c, gx, gy - 1, code, ART_SX, ART_SY, color, 26, true);
            art_glyph(c, gx, gy + 1, code, ART_SX, ART_SY, color, 26, true);
            art_glyph(c, gx, gy, code, ART_SX, ART_SY, color, 255, false);
        }
    }
}

const char *const ART_SUN[4] = {
    " \\ | /  ",
    "  .--.  ",
    "  (  )  ",
    "  `--'  ",
};
const char *const ART_MOON[4] = {
    "   .--. ",
    "  /    \\",
    "  \\    /",
    "   `--' ",
};
const char *const ART_CLOUD[3] = {
    " .----. ",
    "(      )",
    " `----' ",
};
const char *const ART_PARTLY[4] = {
    " \\  |  /",
    "  .--.  ",
    " ( () ) ",
    "  `--'  ",
};
const char *const ART_FOG[4] = {
    " .----. ",
    "(      )",
    " `----' ",
    "  ------",
};
const char *const ART_RAIN[4] = {
    " .----. ",
    "(      )",
    " `----' ",
    "  ' ' ' ",
};
const char *const ART_SNOW[4] = {
    " .----. ",
    "(      )",
    " `----' ",
    "  * * * ",
};
const char *const ART_THUNDER[4] = {
    " .----. ",
    "(      )",
    " `----' ",
    "   /_\\  ",
};

struct Art {
    const char *const *rows;
    int n;
    uint16_t color;
};

Art pick_art(int code, bool is_day) {
    if (code == 0) {
        return is_day ? Art{ART_SUN, 4, C(C_GOLD)} : Art{ART_MOON, 4, C(0xcfe8ff)};
    }
    if (code == 1 || code == 2) return Art{ART_PARTLY, 4, C(C_GOLD)};
    if (code == 3) return Art{ART_CLOUD, 3, C(0xcfe9ee)};
    if (code == 45 || code == 48) return Art{ART_FOG, 4, C(0xa9c4c8)};
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) {
        return Art{ART_RAIN, 4, C(0x7fd8ff)};
    }
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) {
        return Art{ART_SNOW, 4, C(0xeaf7ff)};
    }
    if (code >= 95) return Art{ART_THUNDER, 4, C(C_ACCENT)};
    return Art{ART_CLOUD, 3, C(0xcfe9ee)};
}

uint8_t pick_wx_icon(int code, bool is_day) {
    using namespace weather_icons;
    if (code == 0) return is_day ? SUN : MOON;
    if (code == 1 || code == 2) return is_day ? PARTLY_DAY : PARTLY_NIGHT;
    if (code == 3) return CLOUD;
    if (code == 45 || code == 48) return FOG;
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) return RAIN;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return SNOW;
    if (code >= 95) return THUNDER;
    return CLOUD;
}

void draw_status_button(gfx::Canvas &c, int x, const char *label) {
    const int y = kStBtnY;
    gfx::blend_rect(c, x, y, kStBtnW, kStBtnH, C(0x04161b), 200);
    gfx::round_rect_stroke(c, x, y, kStBtnW, kStBtnH, 10, C(C_FRAME_HI), 190);
    gfx::text_glow(c, FONT_UI_L, x + kStBtnW / 2, y + (kStBtnH - FONT_UI_L.line_h) / 2, label,
                   C(C_BRIGHT), C(G_CYAN), 0, 1, true);
}

void render_status(gfx::Canvas &c, const tank::Tank &tk, const SystemInfo &info, float t) {
    (void)t;
    draw_chrome(c);
    draw_title(c, "状态", "STATUS");
    draw_ticks(c, PAGE_STATUS);

    float avg = tk.sat_avg();
    if (avg < 0) avg = 0;
    if (avg > 100) avg = 100;
    uint16_t acol = C(C_BRIGHT), aglow = C(G_CYAN);
    sat_colors(avg, acol, aglow);

    char buf[48];
    gfx::text_centered(c, FONT_UI, W / 2, 54, "平均饱食度", C(C_DIM), 255, 1);
    snprintf(buf, sizeof(buf), "%d%%", (int)lroundf(avg));
    gfx::text_glow(c, FONT_BIG, W / 2, 70, buf, acol, aglow, 0, 2, true);

    gfx::hline(c, 22, 217, 132, C(C_FRAME), 100);

    const int n = tk.fish_count();
    if (n <= 0) {
        gfx::text_centered(c, FONT_UI_L, W / 2, 164, "鱼缸里还没有鱼", C(C_DIM), 255, 1);
        return;
    }
    int sel = info.status_fish;
    if (sel < 0) sel = 0;
    if (sel >= n) sel = n - 1;

    float sat = tk.fish_satiety(sel);
    if (sat < 0) sat = 0;
    if (sat > 100) sat = 100;
    uint16_t fcol = C(C_BRIGHT), fglow = C(G_CYAN);
    sat_colors(sat, fcol, fglow);

    gfx::text_centered(c, FONT_UI_L, W / 2, 138, tk.fish_name(sel), C(C_BRIGHT), 255, 1);
    snprintf(buf, sizeof(buf), "%d%%", (int)lroundf(sat));
    gfx::text_glow(c, FONT_UI_L, W / 2, 168, buf, fcol, fglow, 1, 1, true);

    // 饱食度进度条
    const int bx = 64, bw = 112, by = 202, bh = 6;
    gfx::fill_rect(c, bx, by, bw, bh, C(0x0e3438));
    const int fw = (int)lroundf(bw * sat / 100.0f);
    if (fw > 0) gfx::fill_rect(c, bx, by, fw, bh, fcol);

    snprintf(buf, sizeof(buf), "%d/%d", sel + 1, n);
    gfx::text_centered(c, FONT_UI, W / 2, 212, buf, C(C_DIM), 255, 0);

    draw_status_button(c, kStBtnLX, "<");
    draw_status_button(c, kStBtnRX, ">");
}

void render_weather(gfx::Canvas &c, const SystemInfo &info, float t) {
    (void)t;
    draw_chrome(c);
    draw_title(c, "天气", "WEATHER");
    draw_ticks(c, PAGE_WEATHER);

    if (!info.wx_ok) {
        gfx::text_glow(c, FONT_UI_L, W / 2, 74, "未联网", C(C_WARN), C(G_WARM), 2, 1, true);
        if (info.net_mode == 0) {
            gfx::text_centered(c, FONT_UI, W / 2, 114, "请用手机连接热点", C(C_DIM), 255, 1);
            if (info.ap_name && info.ap_name[0]) {
                gfx::text_glow(c, FONT_TITLE, W / 2, 138, info.ap_name, C(C_MAIN), C(G_CYAN), 1,
                               1, true);
            }
            gfx::text_centered(c, FONT_UI_L, W / 2, 170, "密码 12345678", C(C_BRIGHT), 255, 1);
            gfx::text_centered(c, FONT_UI, W / 2, 204, "打开网页配置 WiFi 与城市", C(C_DIM), 255);
        } else {
            gfx::text_centered(c, FONT_UI, W / 2, 118,
                               info.net_connected ? "正在获取天气…" : "正在连接网络…", C(C_DIM),
                               255, 1);
            gfx::text_centered(c, FONT_UI, W / 2, 144,
                               info.net_connected ? "联网成功，正在同步天气…" : "连接成功后自动获取天气",
                               C(C_DIM), 255);
        }
        return;
    }

    if (info.style != 0) {
        weather_icons::draw(c, pick_wx_icon(info.wx_code, info.wx_is_day), 57, 106);
    } else {
        const Art art = pick_art(info.wx_code, info.wx_is_day);
        draw_art(c, art.rows, art.n, 20, 66, art.color);
    }

    char buf[72];
    snprintf(buf, sizeof(buf), "%d°", (int)lroundf(info.wx_temp));
    const int tw = gfx::text_width(FONT_BIG, buf, 0);
    gfx::text_glow(c, FONT_BIG, 222 - tw, 60, buf, C(C_MAIN), C(G_CYAN), 0, 2, false);

    gfx::text_right(c, FONT_UI_L, 222, 122, info.wx_text ? info.wx_text : "", C(C_BRIGHT), 255, 1);

    snprintf(buf, sizeof(buf), "体感 %d°", (int)lroundf(info.wx_feels));
    gfx::text_right(c, FONT_UI, 222, 154, buf, C(C_DIM), 255, 0);

    gfx::hline(c, 22, 217, 177, C(C_FRAME), 100);
    snprintf(buf, sizeof(buf), "湿度 %d%%   风速 %.0fkm/h", info.wx_humidity,
             (double)info.wx_wind);
    gfx::text_centered(c, FONT_UI, W / 2, 184, buf, C(C_BRIGHT), 255, 0);

    const char *city = info.city ? info.city : "";
    if (info.time_ok) {
        snprintf(buf, sizeof(buf), "%s · %02d:%02d 更新", city, info.hour, info.min);
    } else {
        snprintf(buf, sizeof(buf), "%s · %d 分钟前更新", city, info.wx_age_min);
    }
    gfx::text_centered(c, FONT_UI, W / 2, 206, buf, C(C_DIM), 255);
}

void render_clock(gfx::Canvas &c, const SystemInfo &info, float t) {
    (void)t;
    draw_chrome(c);
    draw_title(c, "时间", "CLOCK");
    draw_ticks(c, PAGE_CLOCK);

    char buf[40];
    if (info.time_ok) {
        snprintf(buf, sizeof(buf), "%02d:%02d", info.hour, info.min);
        gfx::text_glow(c, FONT_BIG, W / 2, 62, buf, C(C_MAIN), C(G_CYAN), 0, 2, true);
    } else {
        gfx::text_centered(c, FONT_BIG, W / 2, 62, "--:--", C(0x2f6c6e), 255, 0);
    }

    // 秒进度条
    const int bx = 50, bw = 140, by = 132;
    gfx::fill_rect(c, bx, by, bw, 4, C(0x0e3438));
    for (int i = 1; i < 4; i++) gfx::fill_rect(c, bx + i * bw / 4, by - 2, 1, 8, C(0x1c565a));
    if (info.time_ok) {
        const int fw = info.sec * bw / 60;
        if (fw > 0) {
            gfx::fill_rect(c, bx, by, fw, 4, C(C_FRAME_HI));
            gfx::blend_rect(c, bx + fw - 3, by - 1, 3, 6, C(C_FRAME_HI), 150);
        }
    }

    if (info.time_ok) {
        snprintf(buf, sizeof(buf), "%d年%d月%d日", info.year, info.mon, info.day);
        gfx::text_centered(c, FONT_UI_L, W / 2, 148, buf, C(C_BRIGHT), 255, 0);
        static const char *const WD[7] = {"日", "一", "二", "三", "四", "五", "六"};
        snprintf(buf, sizeof(buf), "星期%s", WD[((info.wday % 7) + 7) % 7]);
        gfx::text_glow(c, FONT_UI_L, W / 2, 178, buf, C(C_ACCENT), C(G_WARM), 2, 1, true);
        gfx::text_centered(c, FONT_UI, W / 2, 208, "网络时间已同步", C(C_DIM), 255);
    } else {
        gfx::text_glow(c, FONT_UI_L, W / 2, 156, "等待网络对时", C(C_WARN), C(G_WARM), 1, 1, true);
        gfx::text_centered(c, FONT_UI, W / 2, 196,
                           info.net_mode == 1 ? "正在同步网络时间…" : "未联网 · 请先配网",
                           C(C_DIM), 255);
    }
}

void render_battery(gfx::Canvas &c, const SystemInfo &info, float t) {
    draw_chrome(c);
    draw_title(c, "电量", "POWER");
    draw_ticks(c, PAGE_BATTERY);

    const int pct = info.bat_pct < 0 ? 0 : info.bat_pct > 100 ? 100 : info.bat_pct;
    uint16_t col = C(C_MAIN);
    uint16_t glow = C(G_CYAN);
    if (!info.bat_present) {
        col = C(C_DIM);
        glow = C(0x243c3e);
    } else if (info.charging) {
        col = C(C_GREEN);
        glow = C(G_GREEN);
    } else if (pct <= 15) {
        col = C(C_ALARM);
        glow = C(G_ALARM);
    } else if (pct <= 35) {
        col = C(C_WARN);
        glow = C(G_WARM);
    }

    char buf[48];
    snprintf(buf, sizeof(buf), "%d%%", pct);
    gfx::text_glow(c, FONT_BIG, W / 2, 53, buf, col, glow, 0, 2, true);

    // 电池图标
    const int bx = 54, by = 114, bw = 112, bh = 26;
    gfx::round_rect_stroke(c, bx, by, bw, bh, 5, C(C_BRIGHT), 210);
    gfx::fill_rect(c, bx + bw + 2, by + 8, 5, bh - 16, C(C_BRIGHT));
    const int segs = 10, segW = 8, segGap = 2, sx = bx + 7, sy = by + 5, sh = bh - 10;
    const int filled = (pct * segs + 99) / 100;
    for (int i = 0; i < segs; i++) {
        const int x = sx + i * (segW + segGap);
        if (i < filled) {
            gfx::fill_rect(c, x, sy, segW, sh, col);
            if (info.charging) {
                // 充电时一道高光来回扫
                const int hi = ((int)(t * 7.0f)) % (segs * 2);
                const int hpos = hi < segs ? hi : segs * 2 - 1 - hi;
                if (i == hpos) gfx::blend_rect(c, x, sy, segW, sh, C(0xffffff), 130);
            }
        } else {
            gfx::fill_rect(c, x, sy, segW, sh, C(0x0f3438));
        }
    }

    const char *st = info.charging ? "充电中" : info.bat_present ? "电池供电" : "外接电源";
    const uint16_t stc = info.charging ? C(C_GREEN) : info.bat_present ? C(C_BRIGHT) : C(C_WARN);
    gfx::text_glow(c, FONT_UI_L, W / 2, 144, st, stc, glow, 2, 1, true);

    if (info.bat_present) {
        snprintf(buf, sizeof(buf), "电池电压 %.2fV", (double)info.bat_v);
    } else {
        snprintf(buf, sizeof(buf), "未检测到电池");
    }
    gfx::text_centered(c, FONT_UI, W / 2, 172, buf, C(C_DIM), 255);

    if (info.net_mode == 1) {
        snprintf(buf, sizeof(buf), "信号强度 %ddBm", info.rssi);
    } else if (info.net_mode == 0) {
        snprintf(buf, sizeof(buf), "配网模式 · %s", info.ap_name ? info.ap_name : "");
    } else {
        snprintf(buf, sizeof(buf), "网络已关闭");
    }
    gfx::text_centered(c, FONT_UI, W / 2, 190, buf, C(C_DIM), 255);

    // 音量滑块（点/拖动或电量页 PLUS 键调节）
    const int vol = info.volume < 0 ? 0 : info.volume > 100 ? 100 : info.volume;
    snprintf(buf, sizeof(buf), "音量 %d%%", vol);
    gfx::text_draw(c, FONT_UI, 20, 213, buf, C(C_DIM), 255);
    gfx::fill_rect(c, kVolX0, kVolY, kVolX1 - kVolX0, kVolBH, C(0x0e3438));
    const int fw = (kVolX1 - kVolX0) * vol / 100;
    if (fw > 0) gfx::fill_rect(c, kVolX0, kVolY, fw, kVolBH, C(C_FRAME_HI));
    int kx = kVolX0 + fw - 2;
    if (kx < kVolX0) kx = kVolX0;
    gfx::fill_rect(c, kx, kVolY - 4, 4, kVolBH + 8, C(C_BRIGHT));
}

int rssi_bars(int rssi) {
    if (rssi >= -55) return 4;
    if (rssi >= -67) return 3;
    if (rssi >= -78) return 2;
    return 1;
}

void draw_signal_bars(gfx::Canvas &c, int x, int base_y, int q, uint16_t col) {
    constexpr int kBarH[4] = {4, 7, 10, 13};
    for (int i = 0; i < 4; i++) {
        const int h = kBarH[i];
        gfx::fill_rect(c, x + i * 7, base_y - h, 4, h, i < q ? col : C(0x0f3438));
    }
}

void render_net(gfx::Canvas &c, const SystemInfo &info, float t) {
    draw_chrome(c);
    draw_title(c, "网络", "NETWORK");
    draw_ticks(c, PAGE_NET);

    const bool sta = info.net_mode == 1;
    const bool ap = info.net_mode == 0;
    const bool conn = sta && info.net_connected;

    // 网络状态 + 状态灯
    const char *st = "网络已关闭";
    uint16_t st_col = C(C_DIM), st_glow = C(0x243c3e);
    if (sta) {
        if (conn) {
            st = "已连接";
            st_col = C(C_GREEN);
            st_glow = C(G_GREEN);
        } else {
            st = "正在连接网络…";
            st_col = C(C_WARN);
            st_glow = C(G_WARM);
        }
    } else if (ap) {
        st = "配网模式";
        st_col = C(C_WARN);
        st_glow = C(G_WARM);
    }
    if (info.net_mode != 2) {
        uint8_t da = 255;
        if (!conn) da = (uint8_t)(150.0f + 105.0f * (0.5f + 0.5f * sinf(t * 5.0f)));
        const int stw = gfx::text_width(FONT_UI_L, st, 1);
        gfx::fill_ellipse_alpha(c, W / 2 - stw / 2 - 12, 60 + FONT_UI_L.line_h / 2 - 1, 4, 4,
                                st_col, da);
    }
    gfx::text_glow(c, FONT_UI_L, W / 2, 60, st, st_col, st_glow, 1, 1, true);

    gfx::hline(c, 22, 217, 96, C(C_FRAME), 100);

    const int lx = 24;
    char buf[80];

    // WiFi 名称：STA 显示目标/已连网络，AP 显示配网热点
    const char *ssid = sta ? (info.net_ssid ? info.net_ssid : "")
                           : (info.ap_name ? info.ap_name : "");
    if (!ssid[0]) ssid = "--";
    gfx::text_draw(c, FONT_UI, lx, 102, sta ? "WiFi" : "配网热点", C(C_DIM), 255);
    const int maxw = W - 2 * lx;
    const BmpFont *sf = &FONT_UI_L;
    int sy = 118;
    if (gfx::text_width(*sf, ssid, 0) > maxw) {
        sf = &FONT_UI;
        sy = 122;
    }
    char cut[40];
    if (gfx::text_width(*sf, ssid, 0) > maxw) {
        const int ellw = gfx::text_width(*sf, "…", 0);
        const char *p = ssid;
        size_t keep = 0;
        char tmp[40];
        while (*p) {
            const char *start = p;
            gfx::utf8_next(p);
            const size_t len = (size_t)(p - ssid);
            if (len >= sizeof(cut) - 4) break;
            memcpy(tmp, ssid, len);
            tmp[len] = 0;
            if (gfx::text_width(*sf, tmp, 0) + ellw > maxw) {
                p = start;
                break;
            }
            keep = len;
        }
        memcpy(cut, ssid, keep);
        strcpy(cut + keep, "…");
        ssid = cut;
    }
    gfx::text_glow(c, *sf, lx, sy, ssid, C(C_BRIGHT), C(G_CYAN), 0, 1, false);

    // IP 地址
    const char *ip = info.ip ? info.ip : "";
    const bool ip_ok = ip[0] != 0;
    gfx::text_draw(c, FONT_UI, lx, 155, "IP 地址", C(C_DIM), 255);
    if (ip_ok) {
        gfx::text_glow(c, FONT_TITLE, W / 2, 171, ip, C(C_MAIN), C(G_CYAN), 1, 1, true);
    } else {
        gfx::text_centered(c, FONT_TITLE, W / 2, 171, "--", C(C_DIM), 255, 1);
    }

    gfx::hline(c, 22, 217, 201, C(C_FRAME), 100);

    // 底部：信号强度 / 配网提示 / 连接中提示
    if (conn) {
        const int q = rssi_bars(info.rssi);
        uint16_t col = C(C_BRIGHT);
        if (q == 2) col = C(C_WARN);
        else if (q == 1) col = C(C_ALARM);
        snprintf(buf, sizeof(buf), "信号强度 %ddBm", info.rssi);
        const int tw = gfx::text_width(FONT_UI, buf, 0);
        const int total = 25 + 7 + tw;
        const int x = (W - total) / 2;
        draw_signal_bars(c, x, 222, q, col);
        gfx::text_draw(c, FONT_UI, x + 32, 209, buf, col, 255);
    } else if (ap) {
        gfx::text_centered(c, FONT_UI, W / 2, 209, "密码 12345678", C(C_BRIGHT), 255);
    } else if (sta) {
        gfx::text_centered(c, FONT_UI, W / 2, 209, "连接成功后自动获取 IP", C(C_DIM), 255);
    }
}

}  // namespace

const char *page_key(int page) {
    switch (page) {
        case PAGE_TANK: return "tank";
        case PAGE_STATUS: return "status";
        case PAGE_WEATHER: return "weather";
        case PAGE_CLOCK: return "clock";
        case PAGE_BATTERY: return "battery";
        case PAGE_NET: return "net";
        default: return "tank";
    }
}

const char *page_title(int page) {
    switch (page) {
        case PAGE_TANK: return "鱼缸";
        case PAGE_STATUS: return "状态";
        case PAGE_WEATHER: return "天气";
        case PAGE_CLOCK: return "时间";
        case PAGE_BATTERY: return "电量";
        case PAGE_NET: return "网络";
        default: return "";
    }
}

int status_btn_hit(int x, int y) {
    if (y < kStHitTop) return 0;
    return x < W / 2 ? -1 : 1;
}

bool battery_volume_hit(int x, int y) {
    (void)x;
    return y >= kVolHitTop && y < H;
}

uint8_t battery_volume_from_px(int x) {
    int v = (x - kVolX0) * 100 / (kVolX1 - kVolX0);
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    return (uint8_t)v;
}

void render_page(gfx::Canvas &c, PageId page, tank::Tank &tk, const SystemInfo &info, float t) {
    switch (page) {
        case PAGE_TANK:
            tk.render(c);
            draw_tank_hud(c, tk);
            break;
        case PAGE_STATUS: render_status(c, tk, info, t); break;
        case PAGE_WEATHER: render_weather(c, info, t); break;
        case PAGE_CLOCK: render_clock(c, info, t); break;
        case PAGE_BATTERY: render_battery(c, info, t); break;
        case PAGE_NET: render_net(c, info, t); break;
        default: break;
    }
}

void render_page_wipe(gfx::Canvas &c, PageId from, PageId to, int split, tank::Tank &tk,
                      const SystemInfo &info, float t) {
    c.reset_clip();
    if (split <= 0) {
        render_page(c, from, tk, info, t);
        return;
    }
    if (split >= W) {
        render_page(c, to, tk, info, t);
        return;
    }
    c.set_clip(0, 0, split, H);
    render_page(c, from, tk, info, t);
    c.set_clip(split, 0, W, H);
    render_page(c, to, tk, info, t);
    c.reset_clip();

    // 分界光带
    for (int d = 0; d < 10; d++) {
        const uint8_t a = (uint8_t)(72 - d * 6);
        gfx::vline(c, split - 1 - d, 0, H - 1, C(0x2ee6d6), a);
        gfx::vline(c, split + d, 0, H - 1, C(0x2ee6d6), a);
    }
    gfx::vline(c, split - 1, 0, H - 1, C(0x9ffff9), 255);
    gfx::vline(c, split, 0, H - 1, C(0x63f7e8), 190);
}

void render_toast(gfx::Canvas &c, const char *text, int alpha) {
    if (!text || alpha <= 0) return;
    if (alpha > 255) alpha = 255;
    const uint8_t a = (uint8_t)alpha;
    const BmpFont &f = gfx::text_width(FONT_UI_L, text, 1) + 44 <= W - 8 ? FONT_UI_L : FONT_UI;
    const int tw = gfx::text_width(f, text, 1);
    const int w = tw + 44;
    const int x = (W - w) / 2, y = 92, h = 48;
    gfx::blend_rect(c, x, y, w, h, C(0x04161b), (uint8_t)(a * 220 / 255));
    gfx::blend_rect(c, x, y, w, 2, C(C_FRAME_HI), (uint8_t)(a * 48 / 255));
    gfx::round_rect_stroke(c, x, y, w, h, 14, C(C_FRAME_HI), (uint8_t)(a * 170 / 255));
    gfx::text_centered(c, f, W / 2, y + (h - f.line_h) / 2, text, C(C_BRIGHT), a, 1);
}

}  // namespace pages
