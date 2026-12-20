// 赛博鱼缸 · 主程序
// 双击棱镜喂食；左右倾斜切页（鱼缸 / 状态 / 天气 / 时间 / 电量 / 网络）；按住鱼缸可摸鱼逗螃蟹；
// PLUS 短按撒一把 / 长按切换棱镜画面方向；MINUS(BOOT) 短按下一页（循环）/ 长按声音开关；PWR 长按关机。
// 触摸左右滑动切页；状态页 < / > 按钮切换查看每条小鱼的饱食度；音量：电量页底部滑块拖动、电量页 PLUS 短按 +5%，或网页滑块、串口 +/-（步进 5%）。
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "board/audio.h"
#include "board/buttons.h"
#include "board/display.h"
#include "board/imu.h"
#include "board/net.h"
#include "board/power.h"
#include "board/settings.h"
#include "board/touch.h"
#include "board_pins.h"
#include "config.h"
#include "core/ascii_tank.h"
#include "core/gfx.h"
#include "core/pages.h"

namespace {

constexpr uint32_t kWipeMs = 420;
constexpr uint32_t kToastMs = 1400;
constexpr uint32_t kPlusLongMs = 1200;
constexpr uint32_t kMinusLongMs = 1200;
constexpr uint32_t kPwrLongMs = 1500;
constexpr uint32_t kTapMaxMs = cfg::kTapMaxMs;
constexpr uint32_t kCursorDelayMs = 110;  // 按住多久后开始驱动鱼缸光标
constexpr int kSwipeMinPx = 36;           // 左右滑动切页的最小水平位移
constexpr uint32_t kSwipeMaxMs = 600;     // 超过这个时长视为拖动而非滑动

uint16_t *s_fb = nullptr;     // 渲染目标
uint16_t *s_fb_tx = nullptr;  // 棱镜方向变换后的推屏缓冲
gfx::Canvas s_canvas;

tank::Tank s_tank;
Settings s_cfg;
pages::PageId s_page = pages::PAGE_TANK;
int s_transform = cfg::kDefaultTransform;
float s_animT = 0;

// 鱼缸存档
tank::TankSave s_saved;
uint32_t s_saved_epoch = 0;
bool s_have_save = false;
uint32_t s_last_epoch = 0;
bool s_starve_done = false;

// 网络与系统信息
NetStatus s_net;
pages::SystemInfo s_info;
uint32_t s_last_info_t = 0;
int s_reset_reason = 0;

// 电池
float s_bat_v = -1;
int s_bat_pct = 0;
bool s_bat_present = false;
bool s_charging = false;
uint32_t s_bat_t = 0;
bool s_night = false;
uint32_t s_night_t = 0;

// 切页过渡
struct Wipe {
    bool active = false;
    pages::PageId from = pages::PAGE_TANK, to = pages::PAGE_TANK;
    int dir = 1;
    uint32_t t0 = 0;
} s_wipe;

// 浮层提示
struct Toast {
    bool active = false;
    char text[48] = {0};
    uint32_t t0 = 0;
} s_toast;

// IMU 调试
bool s_imu_dbg = false;

void show_toast(const char *text) {
    strlcpy(s_toast.text, text, sizeof(s_toast.text));
    s_toast.t0 = millis();
    s_toast.active = true;
}

const char *transform_toast(int m) {
    switch (m & 3) {
        case 0: return "画面翻转 · 正常";
        case 1: return "画面翻转 · 左右镜像";
        case 2: return "画面翻转 · 上下翻转";
        default: return "画面翻转 · 旋转180°";
    }
}

void goto_page(int p, bool animate, int dir) {
    p = ((p % pages::PAGE_COUNT) + pages::PAGE_COUNT) % pages::PAGE_COUNT;
    if (p == (int)s_page) return;
    s_wipe.active = animate;
    s_wipe.from = s_page;
    s_wipe.to = (pages::PageId)p;
    s_wipe.dir = dir >= 0 ? 1 : -1;
    s_wipe.t0 = millis();
    s_page = (pages::PageId)p;
    s_tank.stir(0.9f);
    sfx_chime(dir >= 0);
    show_toast(pages::page_title(p));
    if (s_page != pages::PAGE_TANK) s_tank.clear_cursor();
}

void apply_brightness() {
    uint8_t target = s_cfg.brightness;
    if (s_night) target = (uint8_t)(target * cfg::kNightDimK);
    if (s_cfg.brightness > 0 && target < 3) target = 3;
    display_set_backlight(target);
}

void cycle_transform() {
    s_cfg.transform = (s_cfg.transform + 1) & 3;
    s_transform = s_cfg.transform;
    settings_save(s_cfg);
    show_toast(transform_toast(s_transform));
    sfx_heart();
}

void toggle_sound() {
    s_cfg.sound_on = !s_cfg.sound_on;
    audio_set_enabled(s_cfg.sound_on);
    settings_save(s_cfg);
    show_toast(s_cfg.sound_on ? "声音已打开" : "声音已关闭");
}

void volume_apply(int v, bool save, bool toast) {
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    s_cfg.volume = (uint8_t)v;
    s_info.volume = s_cfg.volume;
    audio_set_volume(s_cfg.volume);
    if (save) settings_save(s_cfg);
    if (toast) {
        char buf[24];
        snprintf(buf, sizeof(buf), "音量 %d%%", (int)s_cfg.volume);
        show_toast(buf);
    }
}

void style_apply(int style, bool save, bool toast) {
    s_cfg.style = style ? 1 : 0;
    s_tank.set_cartoon(s_cfg.style != 0);
    s_info.style = s_cfg.style;
    if (save) settings_save(s_cfg);
    if (toast) show_toast(s_cfg.style ? "画面风格 · 卡通精灵" : "画面风格 · ASCII 字符画");
}

void save_tank_now() {
    tank::TankSave ts;
    s_tank.snapshot(ts);
    tank_store_save(ts, s_last_epoch);
    s_have_save = true;
}

[[noreturn]] void power_down() {
    save_tank_now();
    settings_save(s_cfg);
    display_set_backlight(0);
    audio_set_enabled(false);
    power_off();
    Serial.println("[pwr] 已关机");
    Serial.flush();
    while (true) delay(1000);
}

// ---------------------------------------------------------------- 电池 / 信息

void update_battery(uint32_t now) {
    if (s_bat_t != 0 && now - s_bat_t < 2000) return;
    s_bat_t = now;
    const float v = power_battery_voltage();
    if (s_bat_v < 0) s_bat_v = v;
    else s_bat_v += 0.25f * (v - s_bat_v);
    s_charging = power_is_charging();
    s_bat_present = s_bat_v >= 3.0f && s_bat_v <= 4.45f;
    int pct = (int)lroundf((s_bat_v - 3.45f) / (4.18f - 3.45f) * 100.0f);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    s_bat_pct = pct;
}

void update_info(uint32_t now) {
    if (s_last_info_t != 0 && now - s_last_info_t < 200) return;
    s_last_info_t = now;
    s_net = net_status();

    s_info.time_ok = s_net.time_ok;
    if (s_info.time_ok) {
        const time_t t = time(nullptr);
        struct tm tmv;
        localtime_r(&t, &tmv);
        s_info.year = tmv.tm_year + 1900;
        s_info.mon = tmv.tm_mon + 1;
        s_info.day = tmv.tm_mday;
        s_info.hour = tmv.tm_hour;
        s_info.min = tmv.tm_min;
        s_info.sec = tmv.tm_sec;
        s_info.wday = tmv.tm_wday;
        if (t > 1700000000) s_last_epoch = (uint32_t)t;
    }

    s_info.wx_ok = s_net.wx_ok;
    if (s_info.wx_ok) {
        s_info.wx_temp = s_net.wx_temp;
        s_info.wx_feels = s_net.wx_feels;
        s_info.wx_wind = s_net.wx_wind;
        s_info.wx_humidity = s_net.wx_humidity;
        s_info.wx_code = s_net.wx_code;
        s_info.wx_is_day = s_net.wx_is_day != 0;
        s_info.wx_text = s_net.wx_text;
        s_info.city = s_net.city;
        s_info.wx_age_min = (s_net.wx_ms && now > s_net.wx_ms) ? (int)((now - s_net.wx_ms) / 60000) : 0;
    }

    s_info.bat_present = s_bat_present;
    s_info.charging = s_charging;
    s_info.bat_v = s_bat_v;
    s_info.bat_pct = s_bat_pct;

    s_info.net_mode = s_net.mode;
    s_info.net_connected = s_net.connected;
    s_info.net_ssid = s_net.ssid;
    s_info.ip = s_net.ip;
    s_info.ap_name = s_net.ap_name;
    s_info.rssi = s_net.rssi;

    s_info.sound_on = s_cfg.sound_on;
    s_info.volume = s_cfg.volume;
    s_info.brightness = s_cfg.brightness;
    s_info.style = s_cfg.style;

    const int n = s_tank.fish_count();
    if (s_info.status_fish >= n || s_info.status_fish < 0) s_info.status_fish = n > 0 ? n - 1 : 0;
}

// NTP 首次同步后：按上次保存时间做离线饱食度扣减（离线速率 0.1）
void handle_ntp_sync() {
    if (s_starve_done) return;
    if (!s_net.time_ok || s_net.sync_ms == 0) return;
    s_starve_done = true;
    if (!s_have_save || s_saved_epoch < 1700000000u) return;
    const uint32_t now_ep = (uint32_t)time(nullptr);
    if (now_ep <= s_saved_epoch) return;
    float hours = (float)(now_ep - s_saved_epoch) / 3600.0f;
    if (hours > 24.0f * 14.0f) hours = 24.0f * 14.0f;
    // 正常速率 100% / 5 小时，离线按 0.1 倍 → 每小时 2%
    float starve = hours * 2.0f;
    if (starve > 60.0f) starve = 60.0f;
    s_tank.starve(starve);
    Serial.printf("[tank] 离线 %.1f 小时，饱食度 -%.1f%%\n", hours, starve);
}

// ---------------------------------------------------------------- 网络命令（来自网页）

void publish_snapshot() {
    ApiSnapshot sn;
    sn.page = (int)s_page;
    sn.fish = s_tank.fish_count();
    sn.sat = (int)lroundf(s_tank.sat_avg());
    sn.sat_low = (int)lroundf(s_tank.sat_low());
    sn.bright = s_cfg.brightness;
    sn.vol = s_cfg.volume;
    sn.sound_on = s_cfg.sound_on ? 1 : 0;
    sn.transform = s_transform;
    sn.style = s_cfg.style;
    sn.bat_pct = s_bat_pct;
    sn.charging = s_charging ? 1 : 0;
    sn.bat_present = s_bat_present ? 1 : 0;
    sn.bat_v = s_bat_v;
    sn.uptime_s = millis() / 1000;
    sn.heap_kb = ESP.getFreeHeap() / 1024;
    sn.psram_free_kb = ESP.getFreePsram() / 1024;
    sn.psram_total_kb = ESP.getPsramSize() / 1024;
    sn.reset_reason = s_reset_reason;
    for (int i = 0; i < sn.fish && i < tank::Tank::MAX_FISH; i++) {
        sn.fish_sp[i] = s_tank.fish_species(i);
        float sat = s_tank.fish_satiety(i);
        sn.fish_sat[i] = (uint8_t)(sat < 0 ? 0 : sat > 100 ? 100 : lroundf(sat));
    }
    net_set_snapshot(sn);
}

void handle_net_cmds() {
    NetCmdMsg m;
    bool any = false;
    while (net_poll_cmd(m)) {
        any = true;
        switch (m.cmd) {
            case NCMD_FEED:
                s_tank.feed_handful();
                if (s_page != pages::PAGE_TANK) goto_page(pages::PAGE_TANK, true, -1);
                show_toast("已投喂");
                break;
            case NCMD_PAGE_NEXT: goto_page(s_page + 1, true, +1); break;
            case NCMD_PAGE_PREV: goto_page(s_page - 1, true, -1); break;
            case NCMD_PAGE_SET:
                goto_page(m.v, true, m.v >= (int)s_page ? +1 : -1);
                break;
            case NCMD_FISH_PLUS:
                if (s_tank.add_fish()) {
                    show_toast("新鱼加入");
                    sfx_bubble(2.5f);
                } else {
                    show_toast("鱼缸已满");
                }
                break;
            case NCMD_FISH_MINUS:
                if (s_tank.remove_fish()) show_toast("已移除一条");
                break;
            case NCMD_FISH_ADD: {
                const int sp = (m.v >= 0 && m.v < tank::SP_COUNT) ? m.v : -1;
                const int cnt = m.v2 > 0 ? m.v2 : 1;
                const int added = s_tank.add_fish_many(sp, cnt);
                if (added > 0) {
                    if (added == 1) {
                        show_toast("新鱼加入");
                    } else {
                        char buf[32];
                        snprintf(buf, sizeof(buf), "新鱼加入 ×%d", added);
                        show_toast(buf);
                    }
                    sfx_bubble(2.5f);
                    save_tank_now();
                } else {
                    show_toast("鱼缸已满");
                }
                break;
            }
            case NCMD_FISH_RELEASE: {
                const int sp = (m.v >= 0 && m.v < tank::SP_COUNT) ? m.v : -1;
                const int cnt = m.v2 > 0 ? m.v2 : 1;
                const int gone = s_tank.release_fish(sp, cnt);
                if (gone > 0) {
                    if (gone == 1) {
                        show_toast("已移除一条");
                    } else {
                        char buf[32];
                        snprintf(buf, sizeof(buf), "已移除 ×%d", gone);
                        show_toast(buf);
                    }
                    save_tank_now();
                }
                break;
            }
            case NCMD_CLEAR_WATER:
                s_tank.clear_water();
                show_toast("换水完成");
                break;
            case NCMD_RESCAPE:
                s_tank.rescape();
                show_toast("换景完成");
                break;
            case NCMD_STIR: s_tank.stir(1.0f); break;
            case NCMD_BRIGHT:
                s_cfg.brightness = (uint8_t)(m.v < 5 ? 5 : m.v > 100 ? 100 : m.v);
                apply_brightness();
                settings_save(s_cfg);
                break;
            case NCMD_VOL: volume_apply(m.v, true, false); break;
            case NCMD_SOUND_TOGGLE: toggle_sound(); break;
            case NCMD_SOUND_SET:
                s_cfg.sound_on = m.v != 0;
                audio_set_enabled(s_cfg.sound_on);
                settings_save(s_cfg);
                show_toast(s_cfg.sound_on ? "声音已打开" : "声音已关闭");
                break;
            case NCMD_TRANSFORM_NEXT: cycle_transform(); break;
            case NCMD_TRANSFORM_SET:
                s_cfg.transform = (uint8_t)(m.v & 3);
                s_transform = s_cfg.transform;
                settings_save(s_cfg);
                show_toast(transform_toast(s_transform));
                break;
            case NCMD_STYLE_SET: style_apply(m.v, true, true); break;
            default: break;
        }
    }
    if (any) publish_snapshot();
}

// ---------------------------------------------------------------- 触摸手势

struct TouchState {
    bool down = false;
    bool moved = false;
    bool cursorActive = false;
    bool volDrag = false;
    bool statusBtn = false;
    int16_t x0 = 0, y0 = 0, x = 0, y = 0;
    uint32_t t0 = 0;
    // 等待判定为单击的第一次点击
    bool pend = false;
    int16_t px = 0, py = 0;
    uint32_t pt = 0;
} s_touch;

// 帧间等待时高频采样到的按下事件，供下一帧处理，避免轻点落在两帧之间被漏掉
struct TouchLatch {
    bool have = false;
    int16_t x = 0, y = 0;
} s_touch_latch;

void status_fish_step(int dir) {
    const int n = s_tank.fish_count();
    if (n <= 0) return;
    int sel = s_info.status_fish + dir;
    sel = ((sel % n) + n) % n;
    s_info.status_fish = sel;
    sfx_chime(dir > 0);
}

// 连续按住一小段时间才算有效按下：分光棱镜压在电容屏上会改变感应基线，
// CST816 偶发报出极短的虚假触摸，不确认会被一帧采样当成点击甚至凑成双击喂食。
bool touch_confirm(int16_t *x, int16_t *y) {
    int16_t cx = 0, cy = 0;
    if (!touch_poll(&cx, &cy)) return false;
    const uint32_t t0 = millis();
    uint32_t last_ok = t0;
    while (millis() - t0 < (uint32_t)cfg::kTouchConfirmMs) {
        delay(1);
        int16_t tx = 0, ty = 0;
        if (touch_poll(&tx, &ty)) {
            cx = tx;
            cy = ty;
            last_ok = millis();
        } else if (millis() - last_ok > (uint32_t)cfg::kTouchConfirmGapMs) {
            Serial.printf("[touch] 忽略瞬态误触（%lums）\n", (unsigned long)(last_ok - t0));
            return false;
        }
    }
    if (millis() - last_ok > (uint32_t)cfg::kTouchConfirmGapMs) {
        Serial.printf("[touch] 忽略瞬态误触（%lums）\n", (unsigned long)(last_ok - t0));
        return false;
    }
    *x = cx;
    *y = cy;
    return true;
}

void handle_touch(uint32_t now) {
    int16_t rx = 0, ry = 0;
    bool pressed = false;
    bool confirmed = false;
    if (s_touch_latch.have && !s_touch.down) {
        pressed = true;
        confirmed = true;
        rx = s_touch_latch.x;
        ry = s_touch_latch.y;
        s_touch_latch.have = false;
    } else {
        s_touch_latch.have = false;
        pressed = touch_poll(&rx, &ry);
    }
    if (pressed && !s_touch.down && !confirmed && !touch_confirm(&rx, &ry)) pressed = false;
    int lx = rx, ly = ry;
    if (pressed) gfx::transform_point(lx, ly, s_transform);

    if (pressed) {
        if (!s_touch.down) {
            s_touch.down = true;
            s_touch.x0 = s_touch.x = lx;
            s_touch.y0 = s_touch.y = ly;
            s_touch.t0 = now;
            s_touch.moved = false;
            s_touch.cursorActive = false;
            s_touch.volDrag = false;
            s_touch.statusBtn = false;
            if (s_page == pages::PAGE_BATTERY && pages::battery_volume_hit(lx, ly)) {
                s_touch.volDrag = true;
                s_touch.pend = false;
                volume_apply(pages::battery_volume_from_px(lx), false, false);
            } else if (s_page == pages::PAGE_STATUS) {
                const int h = pages::status_btn_hit(lx, ly);
                if (h != 0) {
                    s_touch.statusBtn = true;
                    s_touch.pend = false;
                    status_fish_step(h);
                }
            }
        } else {
            s_touch.x = lx;
            s_touch.y = ly;
            const int dx = lx - s_touch.x0, dy = ly - s_touch.y0;
            if (dx * dx + dy * dy > 12 * 12) s_touch.moved = true;
            if (s_touch.volDrag) {
                volume_apply(pages::battery_volume_from_px(lx), false, false);
            } else if (s_page == pages::PAGE_TANK &&
                       (s_touch.moved || now - s_touch.t0 > kCursorDelayMs)) {
                s_tank.cursor_px(lx, ly, true, s_touch.moved);
                s_touch.cursorActive = true;
            }
        }
    } else if (s_touch.down) {
        s_touch.down = false;
        const uint32_t dur = now - s_touch.t0;
        if (s_touch.volDrag) {
            s_touch.volDrag = false;
            volume_apply(s_cfg.volume, true, true);
            return;
        }
        if (s_touch.statusBtn) {
            s_touch.statusBtn = false;
            return;
        }
        if (s_touch.cursorActive) {
            s_tank.clear_cursor();
            s_touch.cursorActive = false;
        }
        // 左右滑动切页：左滑下一页，右滑上一页
        const int adx = s_touch.x - s_touch.x0, ady = s_touch.y - s_touch.y0;
        const int sx = adx < 0 ? -adx : adx, sy = ady < 0 ? -ady : ady;
        if (s_touch.moved && dur <= kSwipeMaxMs && sx >= kSwipeMinPx && sx > sy) {
            s_touch.pend = false;
            const int dir = adx < 0 ? 1 : -1;
            goto_page(s_page + dir, true, dir);
            return;
        }
        if (!s_touch.moved && dur <= kTapMaxMs) {
            if (s_page != pages::PAGE_TANK) {
                // 信息页单击：回到鱼缸
                s_touch.pend = false;
                goto_page(pages::PAGE_TANK, true, -1);
            } else {
                const bool dbl = s_touch.pend && now - s_touch.pt <= (uint32_t)cfg::kDoubleTapMs;
                const int ddx = s_touch.x - s_touch.px, ddy = s_touch.y - s_touch.py;
                if (dbl && ddx * ddx + ddy * ddy <= cfg::kDoubleTapDistPx * cfg::kDoubleTapDistPx) {
                    // 双击：在点到的位置撒食
                    s_touch.pend = false;
                    s_tank.feed_at_px(s_touch.x, s_touch.y);
                    show_toast("已投喂");
                } else {
                    s_touch.pend = true;
                    s_touch.px = s_touch.x;
                    s_touch.py = s_touch.y;
                    s_touch.pt = now;
                }
            }
        }
    }

    // 单击超时：判定为单击（鱼缸页里用于吓鱼 / 逗螃蟹）
    if (s_touch.pend && !s_touch.down && now - s_touch.pt > (uint32_t)cfg::kDoubleTapMs) {
        s_touch.pend = false;
        if (s_page == pages::PAGE_TANK) s_tank.click_at_px(s_touch.px, s_touch.py);
    }
}

// ---------------------------------------------------------------- 按键

void handle_buttons(uint32_t now) {
    static uint8_t s_prev = 0;
    static uint32_t s_t_plus = 0, s_t_minus = 0, s_t_pwr = 0;
    static bool s_plus_long = false, s_minus_long = false;

    const uint8_t keys = buttons_read();
    const uint8_t down = keys & ~s_prev;
    const uint8_t up = s_prev & ~keys;

    // PLUS：短按撒一把食物；长按切换棱镜画面方向
    if (down & BTN_PLUS) {
        s_t_plus = now;
        s_plus_long = false;
    }
    if ((keys & BTN_PLUS) && !s_plus_long && now - s_t_plus >= kPlusLongMs) {
        s_plus_long = true;
        cycle_transform();
    }
    if ((up & BTN_PLUS) && !s_plus_long) {
        if (s_page == pages::PAGE_BATTERY) {
            volume_apply((int)s_cfg.volume + 5, true, true);
        } else {
            s_tank.feed_handful();
            if (s_page != pages::PAGE_TANK) goto_page(pages::PAGE_TANK, true, -1);
            show_toast("已投喂");
        }
    }

    // MINUS (BOOT)：短按下一页（循环，电量页也切页回鱼缸）；长按声音开关
    if (down & BTN_MINUS) {
        s_t_minus = now;
        s_minus_long = false;
    }
    if ((keys & BTN_MINUS) && !s_minus_long && now - s_t_minus >= kMinusLongMs) {
        s_minus_long = true;
        toggle_sound();
    }
    if ((up & BTN_MINUS) && !s_minus_long) {
        goto_page(s_page + 1, true, +1);
    }

    // PWR：长按关机
    if (keys & BTN_PWR) {
        if (s_t_pwr == 0) s_t_pwr = now;
        if (now - s_t_pwr >= kPwrLongMs) power_down();
    } else {
        s_t_pwr = 0;
    }
    s_prev = keys;
}

// ---------------------------------------------------------------- 倾斜切页

struct TiltState {
    bool init = false;
    bool has_base = false;
    bool armed = false;
    float ang = 0, base = 0;
    uint32_t stable_since = 0;
    uint32_t last_switch = 0;
    uint32_t last_read = 0;
} s_tilt;

void handle_tilt(uint32_t now) {
    if (now - s_tilt.last_read < 25) return;
    s_tilt.last_read = now;
    float ax = 0, ay = 0, az = 0;
    if (!imu_read(ax, ay, az)) return;

    float tx = cfg::kImuSwapXY ? ay : ax;
    float ty = cfg::kImuSwapXY ? ax : ay;
    tx *= cfg::kImuTiltSign;
    const float mag = sqrtf(tx * tx + ty * ty);
    const float ang = atan2f(tx, fmaxf(fabsf(ty), 0.20f)) * 57.29578f;
    if (!s_tilt.init) {
        s_tilt.ang = ang;
        s_tilt.init = true;
    } else {
        s_tilt.ang += 0.35f * (ang - s_tilt.ang);
    }

    if (s_imu_dbg && (now % 1000) < 30) {
        Serial.printf("[imu] ax=%.2f ay=%.2f az=%.2f | mag=%.2f ang=%.1f base=%.1f armed=%d\n", ax,
                      ay, az, mag, s_tilt.ang, s_tilt.base, s_tilt.armed ? 1 : 0);
    }

    if (mag < cfg::kTiltMinG) {
        // 平放（屏幕朝上）：不触发切页；基准留给立起来之后采
        return;
    }
    if (!s_tilt.has_base) {
        if (s_tilt.stable_since == 0) s_tilt.stable_since = now;
        if (now - s_tilt.stable_since >= 400) {
            s_tilt.has_base = true;
            s_tilt.armed = true;
            s_tilt.base = s_tilt.ang;
            Serial.printf("[imu] 倾斜基准 %.1f°（左右倾斜超过 %.0f° 切页）\n", s_tilt.base,
                          (double)cfg::kTiltEnterDeg);
        }
        return;
    }

    const float rel = s_tilt.ang - s_tilt.base;
    if (s_tilt.armed && now - s_tilt.last_switch >= cfg::kTiltCooldownMs) {
        if (rel > cfg::kTiltEnterDeg) {
            s_tilt.armed = false;
            s_tilt.last_switch = now;
            Serial.printf("[tilt] 右倾 %.1f° → 下一页\n", rel);
            goto_page(s_page + 1, true, +1);
        } else if (rel < -cfg::kTiltEnterDeg) {
            s_tilt.armed = false;
            s_tilt.last_switch = now;
            Serial.printf("[tilt] 左倾 %.1f° → 上一页\n", rel);
            goto_page(s_page - 1, true, -1);
        }
    }
    if (!s_tilt.armed && fabsf(rel) < cfg::kTiltExitDeg) s_tilt.armed = true;
}

// ---------------------------------------------------------------- 串口调试

void print_status(uint32_t now) {
    s_net = net_status();
    Serial.printf(
        "[stat] page=%s fish=%d sat=%.0f%% xf=%d bright=%d vol=%d snd=%d | bat=%.2fV %d%%%s | "
        "mode=%d ip=%s rssi=%d time_ok=%d wx=%d %.1f℃ %s | heap=%uKB psram=%uKB up=%lus\n",
        pages::page_key(s_page), s_tank.fish_count(), (double)s_tank.sat_avg(), s_transform,
        s_cfg.brightness, s_cfg.volume, s_cfg.sound_on ? 1 : 0, s_bat_v, s_bat_pct,
        s_charging ? " CHG" : "", s_net.mode, s_net.ip, s_net.rssi, s_net.time_ok ? 1 : 0,
        s_net.wx_ok ? 1 : 0, s_net.wx_ok ? (double)s_net.wx_temp : 0.0, s_net.wx_text,
        (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getFreePsram() / 1024),
        (unsigned long)(now / 1000));
}

void handle_serial() {
    while (Serial.available()) {
        const int ch = Serial.read();
        switch (ch) {
            case '1': goto_page(pages::PAGE_TANK, true, -1); break;
            case '2': goto_page(pages::PAGE_STATUS, true, +1); break;
            case '3': goto_page(pages::PAGE_WEATHER, true, +1); break;
            case '4': goto_page(pages::PAGE_CLOCK, true, +1); break;
            case '5': goto_page(pages::PAGE_BATTERY, true, +1); break;
            case '6': goto_page(pages::PAGE_NET, true, +1); break;
            case 'n': goto_page(s_page + 1, true, +1); break;
            case 'p': goto_page(s_page - 1, true, -1); break;
            case 'f':
                s_tank.feed_handful();
                show_toast("已投喂");
                break;
            case 'x': cycle_transform(); break;
            case 'k': style_apply(s_cfg.style ? 0 : 1, true, true); break;
            case 's': toggle_sound(); break;
            case '+':
            case '=': volume_apply((int)s_cfg.volume + 5, true, true); break;
            case '-': volume_apply((int)s_cfg.volume - 5, true, true); break;
            case 'v': Serial.printf("[vol] 当前音量 %d%%\n", (int)s_cfg.volume); break;
            case 'w': s_tank.stir(1.0f); break;
            case 'c': s_tank.click_at_px(120, 120); break;
            case 'a':
                if (s_tank.add_fish()) show_toast("新鱼加入");
                break;
            case 'r':
                if (s_tank.remove_fish()) show_toast("已移除一条");
                break;
            case 'q': s_tank.clear_water(); show_toast("换水完成"); break;
            case 'e': s_tank.rescape(); show_toast("换景完成"); break;
            case 't':
                s_imu_dbg = !s_imu_dbg;
                Serial.printf("[imu] 调试输出 %s\n", s_imu_dbg ? "开" : "关");
                break;
            case 'i': print_status(millis()); break;
            case 'h':
            case '?':
                Serial.println(
                    "命令: 1-6 切页 | n/p 下/上一页 | f 撒食 | x 画面翻转 | k 切换画面风格 | s 声音 | +/- 音量 | "
                    "v 音量查询 | w 搅水 | c 单击中间 | a/r 加/减鱼 | q 换水 | e 换景 | t IMU 调试 | "
                    "i 状态 | h 帮助");
                break;
            default: break;
        }
    }
}

}  // namespace

void setup() {
    power_init();
    Serial.begin(115200);
    delay(300);
    Serial.println("\n=== 赛博鱼缸 CyberAquarium ===");
    const esp_reset_reason_t rr = esp_reset_reason();
    const char *rrs = "UNKNOWN";
    switch (rr) {
        case ESP_RST_POWERON: rrs = "POWERON"; break;
        case ESP_RST_SW: rrs = "SW_RESTART"; break;
        case ESP_RST_PANIC: rrs = "PANIC"; break;
        case ESP_RST_INT_WDT: rrs = "INT_WDT"; break;
        case ESP_RST_TASK_WDT: rrs = "TASK_WDT"; break;
        case ESP_RST_WDT: rrs = "WDT"; break;
        case ESP_RST_BROWNOUT: rrs = "BROWNOUT"; break;
        case ESP_RST_DEEPSLEEP: rrs = "DEEPSLEEP"; break;
        case ESP_RST_EXT: rrs = "EXT_RESET"; break;
        default: break;
    }
    Serial.printf("[sys] reset reason: %s (%d)\n", rrs, (int)rr);
    s_reset_reason = (int)rr;

    settings_load(s_cfg);
    s_tank.set_cartoon(s_cfg.style != 0);

    if (!display_init()) {
        Serial.println("[fatal] 屏幕初始化失败");
        while (true) delay(1000);
    }
    display_backlight_init();
    display_set_backlight(s_cfg.brightness);
    touch_init();
    buttons_init();
    imu_init();

    s_fb = (uint16_t *)heap_caps_malloc(gfx::W * gfx::H * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!s_fb) s_fb = (uint16_t *)heap_caps_malloc(gfx::W * gfx::H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_fb_tx = (uint16_t *)heap_caps_malloc(gfx::W * gfx::H * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!s_fb_tx) s_fb_tx = (uint16_t *)heap_caps_malloc(gfx::W * gfx::H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_fb || !s_fb_tx) {
        Serial.println("[fatal] 帧缓冲分配失败");
        while (true) delay(1000);
    }
    s_canvas.px = s_fb;
    s_canvas.reset_clip();
    Serial.printf("[mem] PSRAM %u KB / 空闲 %u KB | 内部空闲 %u KB\n",
                  (unsigned)(ESP.getPsramSize() / 1024), (unsigned)(ESP.getFreePsram() / 1024),
                  (unsigned)(ESP.getFreeHeap() / 1024));

    // 恢复鱼缸存档；没有存档则生成默认 1 小丑 + 2 随机鱼
    s_have_save = tank_store_load(s_saved, &s_saved_epoch);
    s_last_epoch = s_saved_epoch;
    s_tank.begin(millis(), s_have_save ? &s_saved : nullptr, 0.0f);
    Serial.printf("[tank] 鱼 %d 条%s\n", s_tank.fish_count(), s_have_save ? "（已从存档恢复）" : "（新建）");

    s_transform = s_cfg.transform & 3;

    audio_init();
    audio_set_enabled(s_cfg.sound_on);
    audio_set_volume(s_cfg.volume);
    sfx_boot();

    update_battery(millis());
    update_info(millis());
    Serial.printf("[sys] reset reason: %s (%d)\n", rrs, (int)rr);
    net_init();

    Serial.println("[sys] 就绪");
    Serial.println("命令: 1-6 切页 | n/p 下/上一页 | f 撒食 | x 画面翻转 | k 切换画面风格 | s 声音 | +/- 音量 | v 音量查询 | w 搅水 | c 单击中间 | a/r 加/减鱼 | q 换水 | e 换景 | t IMU 调试 | i 状态 | h 帮助");
}

void loop() {
    static uint32_t last_frame = 0;
    static uint32_t last_save = 0;
    static uint32_t last_snap = 0;
    static uint32_t stat_t0 = 0, frames = 0, push_acc = 0, push_max = 0;
    static uint32_t last_epoch_get = 0;

    const uint32_t now = millis();
    float dt = last_frame ? (float)(now - last_frame) / 1000.0f : 1.0f / cfg::kFps;
    last_frame = now;
    if (dt > 0.12f) dt = 0.12f;
    if (dt < 0.001f) dt = 0.001f;
    s_animT += dt;

    update_battery(now);
    update_info(now);
    handle_ntp_sync();
    handle_net_cmds();
    handle_serial();
    handle_touch(now);
    handle_buttons(now);
    handle_tilt(now);

    // 模拟推进
    s_tank.step(dt);

    // 渲染
    const uint32_t rnow = millis();
    if (s_wipe.active) {
        const float k = (float)(rnow - s_wipe.t0) / (float)kWipeMs;
        if (k >= 1.0f) {
            s_wipe.active = false;
            pages::render_page(s_canvas, s_page, s_tank, s_info, s_animT);
        } else {
            int split = (int)(k * (float)gfx::W);
            if (s_wipe.dir < 0) split = gfx::W - split;
            pages::render_page_wipe(s_canvas, s_wipe.from, s_wipe.to, split, s_tank, s_info,
                                    s_animT);
        }
    } else {
        pages::render_page(s_canvas, s_page, s_tank, s_info, s_animT);
    }
    if (s_toast.active) {
        const uint32_t age = rnow - s_toast.t0;
        if (age >= kToastMs) {
            s_toast.active = false;
        } else {
            int a = 255;
            if (age < 120) a = (int)(age * 255 / 120);
            else if (age > kToastMs - 280) a = (int)((kToastMs - age) * 255 / 280);
            pages::render_toast(s_canvas, s_toast.text, a);
        }
    }
    s_canvas.reset_clip();

    // 棱镜方向变换后推屏
    const uint16_t *push_buf = s_fb;
    if (s_transform != 0) {
        gfx::transform_frame(s_fb, s_fb_tx, s_transform);
        push_buf = s_fb_tx;
    }
    const uint32_t us = display_push_frame(push_buf);
    push_acc += us;
    if (us > push_max) push_max = us;

    // 鱼缸事件 → 音效
    const tank::Events ev = s_tank.consume_events();
    static uint32_t sfx_rng = 0x5EED1234u;
    auto rnd01 = [&]() {
        sfx_rng ^= sfx_rng << 13;
        sfx_rng ^= sfx_rng >> 17;
        sfx_rng ^= sfx_rng << 5;
        return (float)(sfx_rng & 0xFFFF) / 65535.0f;
    };
    auto cap = [](uint16_t n) { return n > 4 ? 4 : (int)n; };
    for (int i = 0; i < cap(ev.bubble_pop); i++) sfx_bubble(1.5f + 2.5f * rnd01());
    for (int i = 0; i < cap(ev.splash); i++) sfx_splash();
    for (int i = 0; i < cap(ev.nibble); i++) sfx_nibble();
    for (int i = 0; i < cap(ev.whoosh); i++) sfx_whoosh(0.9f + 0.3f * rnd01());
    for (int i = 0; i < cap(ev.pinch); i++) sfx_pinch();
    for (int i = 0; i < cap(ev.heart); i++) sfx_heart();

    // 每秒记一次时间戳，供存档
    if (s_info.time_ok && now - last_epoch_get > 1000) {
        last_epoch_get = now;
        const time_t t = time(nullptr);
        if (t > 1700000000) s_last_epoch = (uint32_t)t;
    }

    // 夜间自动调暗（22:00–7:00）
    if (now - s_night_t > 30000) {
        s_night_t = now;
        if (s_info.time_ok) {
            const int h = s_info.hour;
            const bool night = h >= cfg::kNightStartHour || h < cfg::kNightEndHour;
            if (night != s_night) {
                s_night = night;
                apply_brightness();
                Serial.printf("[sys] %s模式，背光 %u%%\n", night ? "夜间" : "白天",
                              display_get_backlight());
            }
        }
    }

    // 网页控制台状态快照
    if (now - last_snap > 300) {
        last_snap = now;
        publish_snapshot();
    }

    // 每 60 秒保存一次鱼缸存档
    if (now - last_save > 60000) {
        last_save = now;
        save_tank_now();
    }

    // 串口统计
    frames++;
    if (stat_t0 == 0) stat_t0 = now;
    if (now - stat_t0 >= 5000) {
        Serial.printf("[stat] %u fps | 推屏 avg %u us / max %u us | 堆 %u KB | 鱼 %d 条 %.0f%%\n",
                      (unsigned)(frames * 1000 / (now - stat_t0)), (unsigned)(push_acc / frames),
                      (unsigned)push_max, (unsigned)(ESP.getFreeHeap() / 1024),
                      s_tank.fish_count(), (double)s_tank.sat_avg());
        frames = 0;
        push_acc = 0;
        push_max = 0;
        stat_t0 = now;
    }

    // 帧率节拍：等待期间高频轮询触摸，轻点立即唤醒下一帧处理
    static uint32_t next_frame = 0;
    const uint32_t frame_ms = 1000 / cfg::kFps;
    if (next_frame == 0) next_frame = now;
    next_frame += frame_ms;
    for (;;) {
        const uint32_t t = millis();
        const int32_t left = (int32_t)(next_frame - t);
        if (left <= 0) {
            next_frame = t;
            break;
        }
        if (!s_touch.down) {
            int16_t tx = 0, ty = 0;
            if (touch_poll(&tx, &ty) && touch_confirm(&tx, &ty)) {
                s_touch_latch.have = true;
                s_touch_latch.x = tx;
                s_touch_latch.y = ty;
                break;
            }
        }
        if (left > 1) delay(1);
    }
}
