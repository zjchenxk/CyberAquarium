#include "settings.h"

#include <Arduino.h>
#include <Preferences.h>

#include "config.h"

namespace {
const char *kNs = "cfg";
const char *kNsTank = "tank";
}

void settings_load(Settings &s) {
    Preferences p;
    p.begin(kNs, true);
    s.brightness = p.getUChar("bright", cfg::kDefaultBrightness);
    // 用新键名 vol4：默认音量从 20 再降到 15（开发板喇叭小声些更耐听），升级后直接采用新默认值
    s.volume = p.getUChar("vol4", cfg::kDefaultVolume);
    s.sound_on = p.getUChar("snd", 1) != 0;
    // 用新键名 rot（旧固件的 xf 默认值与现在不同，避免沿用旧值）
    s.transform = p.getUChar("rot", cfg::kDefaultTransform);
    s.style = p.getUChar("style", cfg::kDefaultStyle);
    p.end();

    if (s.brightness < 5 || s.brightness > 100) s.brightness = cfg::kDefaultBrightness;
    if (s.volume > 100) s.volume = cfg::kDefaultVolume;
    if (s.transform > 3) s.transform = cfg::kDefaultTransform;
    if (s.style > 1) s.style = cfg::kDefaultStyle;
}

void settings_save(const Settings &s) {
    Preferences p;
    p.begin(kNs, false);
    p.putUChar("bright", s.brightness);
    p.putUChar("vol4", s.volume);
    p.putUChar("snd", s.sound_on ? 1 : 0);
    p.putUChar("rot", s.transform);
    p.putUChar("style", s.style);
    p.end();
}

void tank_store_save(const tank::TankSave &ts, uint32_t epoch) {
    Preferences p;
    p.begin(kNsTank, false);
    p.putBytes("state", &ts, sizeof(ts));
    p.putUInt("epoch", epoch);
    p.end();
}

bool tank_store_load(tank::TankSave &ts, uint32_t *epoch) {
    Preferences p;
    p.begin(kNsTank, true);
    const size_t n = p.getBytesLength("state");
    bool ok = false;
    if (n == sizeof(ts)) {
        ok = p.getBytes("state", &ts, sizeof(ts)) == sizeof(ts);
    }
    if (epoch) *epoch = p.getUInt("epoch", 0);
    p.end();
    if (ok && (ts.fish_count < 0 || ts.fish_count > 8)) ok = false;
    if (ok && (ts.plant_count < 0 || ts.plant_count > 10)) ok = false;
    return ok;
}
