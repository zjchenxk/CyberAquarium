// 宿主机预览：把核心渲染输出成 RGB565 原始帧，由 tools/preview.py 转成 PNG/GIF。
// 编译（在项目根目录）：
//   g++ -O2 -std=gnu++17 -Iinclude -Isrc tools/preview/main.cpp \
//       src/core/gfx.cpp src/core/ascii_tank.cpp src/core/pages.cpp src/core/font_gen.c \
//       -o build/preview.exe
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/ascii_tank.h"
#include "core/gfx.h"
#include "core/pages.h"

static uint16_t fb[gfx::W * gfx::H];

static void dump_frame(const char *prefix, int idx) {
    char path[512];
    snprintf(path, sizeof(path), "%s_%03d.raw", prefix, idx);
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(1);
    }
    fwrite(fb, sizeof(uint16_t), gfx::W * gfx::H, f);
    fclose(f);
}

static pages::SystemInfo fake_info() {
    pages::SystemInfo s = pages::SystemInfo();
    s.time_ok = true;
    s.year = 2026;
    s.mon = 12;
    s.day = 18;
    s.hour = 21;
    s.min = 36;
    s.sec = 45;
    s.wday = 4;  // 周四
    s.wx_ok = true;
    s.wx_temp = 7.4f;
    s.wx_feels = 4.8f;
    s.wx_humidity = 56;
    s.wx_wind = 12.6f;
    s.wx_code = 2;
    s.wx_is_day = false;
    s.wx_text = "多云";
    s.city = "北京";
    s.wx_age_min = 3;
    s.bat_present = true;
    s.bat_v = 3.92f;
    s.bat_pct = 65;
    s.charging = false;
    s.net_mode = 1;  // STA
    s.net_connected = true;
    s.net_ssid = "HomeWiFi-5G";
    s.ip = "192.168.1.23";
    s.ap_name = "CyberTank-3F2A";
    s.rssi = -58;
    s.sound_on = true;
    s.volume = 20;
    s.brightness = 85;
    return s;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <out_prefix> <scenario>\n", argv[0]);
        return 1;
    }
    const char *prefix = argv[1];
    const char *scenario = argv[2];

    gfx::Canvas c;
    c.px = fb;
    c.reset_clip();

    if (!strcmp(scenario, "tank")) {
        static tank::Tank tk;
        tk.begin(12345);
        const float dt = 1.0f / 15.0f;
        int dumped = 0;
        auto maybe_dump = [&](int i) {
            if (i == 0 || i == 24 || i == 60 || i == 75 || i == 100 || i == 150 || i == 200) {
                tk.render(c);
                dump_frame(prefix, dumped++);
            }
        };
        for (int i = 0; i < 210; i++) {
            if (i == 20) tk.feed_handful();
            if (i == 70) tk.click_at_px(120, 110);
            if (i == 110) tk.stir(1.0f);
            if (i == 30) tk.cursor_px(110, 96, true, true);
            if (i == 40) tk.clear_cursor();
            tk.step(dt);
            maybe_dump(i);
        }
        printf("wrote %d tank frames\n", dumped);
        return 0;
    }

    if (!strcmp(scenario, "anim")) {
        // 连续鱼缸动画帧，供 preview.py 合成 GIF
        static tank::Tank tk;
        tk.begin(12345);
        const float dt = 1.0f / 15.0f;
        const int total = 75;
        for (int i = 0; i < total; i++) {
            if (i == 10) tk.feed_handful();
            if (i == 26) tk.cursor_px(110, 96, true, true);
            if (i == 36) tk.clear_cursor();
            if (i == 44) tk.click_at_px(120, 110);
            if (i == 56) tk.stir(1.0f);
            tk.step(dt);
            pages::render_page(c, pages::PAGE_TANK, tk, pages::SystemInfo(), 0.0f);
            dump_frame(prefix, i);
        }
        printf("wrote %d anim frames\n", total);
        return 0;
    }

    if (!strcmp(scenario, "cartoon")) {
        // 卡通风格：同 tank 场景
        static tank::Tank tk;
        tk.begin(12345);
        tk.set_cartoon(true);
        const float dt = 1.0f / 15.0f;
        int dumped = 0;
        auto maybe_dump = [&](int i) {
            if (i == 0 || i == 24 || i == 60 || i == 75 || i == 100 || i == 150 || i == 200) {
                tk.render(c);
                dump_frame(prefix, dumped++);
            }
        };
        for (int i = 0; i < 210; i++) {
            if (i == 20) tk.feed_handful();
            if (i == 70) tk.click_at_px(120, 110);
            if (i == 110) tk.stir(1.0f);
            if (i == 30) tk.cursor_px(110, 96, true, true);
            if (i == 40) tk.clear_cursor();
            tk.step(dt);
            maybe_dump(i);
        }
        printf("wrote %d cartoon frames\n", dumped);
        return 0;
    }

    if (!strcmp(scenario, "cartoonanim")) {
        // 卡通风格连续动画帧：代表品种 + 水草螃蟹
        static tank::Tank tk;
        tk.begin(12345);
        tk.set_cartoon(true);
        tk.release_fish(-1, 2);
        tk.add_fish(tank::SP_GREEN, 72);
        tk.add_fish(tank::SP_ANGEL, 72);
        tk.add_fish(tank::SP_WRASSE, 72);
        tk.add_fish(tank::SP_GLIDER, 72);
        tk.add_fish(tank::SP_JELLY, 72);
        tk.add_fish(tank::SP_SEAHORSE, 72);
        tk.add_fish(tank::SP_BUTTERFLY, 72);
        const float dt = 1.0f / 15.0f;
        const int total = 80;
        for (int i = 0; i < total; i++) {
            if (i == 12) tk.feed_handful();
            if (i == 30) tk.cursor_px(110, 96, true, true);
            if (i == 40) tk.clear_cursor();
            if (i == 52) tk.click_at_px(120, 110);
            tk.step(dt);
            pages::render_page(c, pages::PAGE_TANK, tk, pages::SystemInfo(), 0.0f);
            dump_frame(prefix, i);
        }
        printf("wrote %d cartoon anim frames\n", total);
        return 0;
    }

    if (!strcmp(scenario, "cartoonfish")) {
        // 卡通品种一览：每帧一批 8 条
        static tank::Tank tk;
        tk.begin(999);
        tk.set_cartoon(true);
        tk.release_fish(-1, 7);
        static const int sps[8] = {tank::SP_PUFF, tank::SP_EMPEROR, tank::SP_DART,
                                   tank::SP_VIOLET, tank::SP_INDIGO, tank::SP_LANTERN,
                                   tank::SP_TETRA, tank::SP_MINNOW};
        for (int i = 0; i < 7; i++) tk.add_fish(sps[i], 72);
        const float dt = 1.0f / 15.0f;
        for (int i = 0; i < 24; i++) tk.step(dt);
        tk.render(c);
        dump_frame(prefix, 0);
        printf("wrote cartoon fish frame\n");
        return 0;
    }

    if (!strcmp(scenario, "pages")) {
        static tank::Tank tk;
        tk.begin(777);
        pages::SystemInfo info = fake_info();
        // 各页各一帧
        for (int p = 0; p < pages::PAGE_COUNT; p++) {
            pages::render_page(c, (pages::PageId)p, tk, info, 12.3f);
            dump_frame(prefix, p);
        }
        const int base = pages::PAGE_COUNT;
        // 状态页：卡通风格下查看小丑鱼（品种名随风格切换）
        pages::SystemInfo st = fake_info();
        st.status_fish = 0;
        tk.set_cartoon(true);
        pages::render_page(c, pages::PAGE_STATUS, tk, st, 12.3f);
        tk.set_cartoon(false);
        dump_frame(prefix, base + 0);
        // 卡通风格鱼缸页（同一鱼缸、带 HUD）
        tk.set_cartoon(true);
        pages::render_page(c, pages::PAGE_TANK, tk, st, 12.3f);
        dump_frame(prefix, base + 11);
        tk.set_cartoon(false);
        // 天气：无网络（配网提示）
        pages::SystemInfo off = fake_info();
        off.time_ok = false;
        off.wx_ok = false;
        off.net_mode = 0;
        pages::render_page(c, pages::PAGE_WEATHER, tk, off, 3.0f);
        dump_frame(prefix, base + 1);
        // 电量：充电中 + 外接
        pages::SystemInfo chg = fake_info();
        chg.charging = true;
        chg.bat_pct = 42;
        chg.bat_v = 3.74f;
        pages::render_page(c, pages::PAGE_BATTERY, tk, chg, 5.0f);
        dump_frame(prefix, base + 2);
        // 过渡中
        pages::render_page(c, pages::PAGE_TANK, tk, info, 1.0f);
        pages::render_page_wipe(c, pages::PAGE_TANK, pages::PAGE_WEATHER, 96, tk, info, 1.0f);
        dump_frame(prefix, base + 3);
        // toast
        pages::render_page(c, pages::PAGE_TANK, tk, info, 1.0f);
        pages::render_toast(c, "画面翻转 · 上下", 125);
        dump_frame(prefix, base + 4);
        // 时间：未同步
        pages::SystemInfo nt = fake_info();
        nt.time_ok = false;
        nt.net_mode = 1;
        pages::render_page(c, pages::PAGE_CLOCK, tk, nt, 1.0f);
        dump_frame(prefix, base + 5);
        // 低电量告警
        pages::SystemInfo lo = fake_info();
        lo.bat_pct = 12;
        lo.bat_v = 3.42f;
        pages::render_page(c, pages::PAGE_BATTERY, tk, lo, 1.0f);
        dump_frame(prefix, base + 6);
        // 雨雪图标
        pages::SystemInfo rn = fake_info();
        rn.wx_code = 63;
        rn.wx_text = "中雨";
        rn.wx_temp = -2.4f;
        rn.wx_feels = -6.1f;
        rn.wx_wind = 23.4f;
        rn.city = "哈尔滨";
        pages::render_page(c, pages::PAGE_WEATHER, tk, rn, 1.0f);
        dump_frame(prefix, base + 7);
        // 天气：ASCII 风格保留字符画图标
        pages::SystemInfo aw = fake_info();
        aw.style = 0;
        pages::render_page(c, pages::PAGE_WEATHER, tk, aw, 1.0f);
        dump_frame(prefix, base + 10);
        // 网络：配网模式
        pages::SystemInfo ap = fake_info();
        ap.net_mode = 0;
        ap.net_connected = false;
        ap.ip = "192.168.4.1";
        ap.rssi = 0;
        pages::render_page(c, pages::PAGE_NET, tk, ap, 1.0f);
        dump_frame(prefix, base + 8);
        // 网络：正在连接
        pages::SystemInfo cn = fake_info();
        cn.net_connected = false;
        cn.net_ssid = "VeryLongWiFiName-Company-Guest";
        cn.ip = "";
        pages::render_page(c, pages::PAGE_NET, tk, cn, 1.0f);
        dump_frame(prefix, base + 9);
        printf("wrote %d page frames\n", base + 10);
        return 0;
    }

    if (!strcmp(scenario, "wipe")) {
        static tank::Tank tk;
        tk.begin(4242);
        pages::SystemInfo info = fake_info();
        const float dt = 1.0f / 15.0f;
        for (int i = 0; i < 60; i++) tk.step(dt);
        int dumped = 0;
        for (int k = 0; k <= 8; k++) {
            int split = (k == 8) ? 240 : k * 30;
            pages::render_page(c, pages::PAGE_TANK, tk, info, 12.3f);
            pages::render_page_wipe(c, pages::PAGE_TANK, pages::PAGE_WEATHER, split, tk, info, 12.3f);
            dump_frame(prefix, dumped++);
        }
        printf("wrote %d wipe frames\n", dumped);
        return 0;
    }

    if (!strcmp(scenario, "fish")) {
        // 各类鱼 / 配色 / 螃蟹近景：多存几帧
        static tank::Tank tk;
        tk.begin(999);
        tk.add_fish(tank::SP_GREEN, 72);
        tk.add_fish(tank::SP_DART, 30);
        tk.add_fish(tank::SP_PUFF, 8);
        tk.add_fish(tank::SP_EMPEROR, 0.005f);
        tk.add_fish(tank::SP_VIOLET, 60);
        tk.add_fish(tank::SP_SNAPPER, 60);
        tk.add_fish(tank::SP_WRASSE, 60);
        tk.add_fish(tank::SP_INDIGO, 60);
        const float dt = 1.0f / 15.0f;
        for (int i = 0; i < 30; i++) tk.step(dt);
        tk.render(c);
        dump_frame(prefix, 0);
        printf("wrote fish frame\n");
        return 0;
    }

    if (!strcmp(scenario, "newfish")) {
        static tank::Tank tk;
        tk.begin(999);
        tk.release_fish(-1, 7);
        tk.add_fish(tank::SP_JELLY, 72);
        tk.add_fish(tank::SP_ANGEL, 72);
        tk.add_fish(tank::SP_LANTERN, 72);
        tk.add_fish(tank::SP_BUTTERFLY, 72);
        tk.add_fish(tank::SP_SEAHORSE, 72);
        const float dt = 1.0f / 15.0f;
        for (int i = 0; i < 30; i++) tk.step(dt);
        tk.render(c);
        dump_frame(prefix, 0);
        printf("wrote newfish frame\n");
        return 0;
    }

    fprintf(stderr, "unknown scenario\n");
    return 1;
}
