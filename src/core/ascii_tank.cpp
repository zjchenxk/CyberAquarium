#include "ascii_tank.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "font_gen.h"
#include "cartoon.h"

namespace tank {

namespace {

constexpr float FISH_SPEED = 0.85f;
constexpr float FISH_SWIM_WAVE_SPEED = 5.6f;
constexpr float FISH_SWIM_WAVE_SPACING = 0.85f;
constexpr float FISH_SWIM_WAVE_AMPLITUDE = 1.9f;
constexpr float APPETITE_FULL = 99.0f;
constexpr float DIGEST_LO = 6.0f, DIGEST_HI = 12.0f;
constexpr float HUNGER_HUNGRY = 40.0f, HUNGER_STARVING = 15.0f, HUNGER_EMPTY = 0.01f;
constexpr float HUNGER_SPEED[4] = {1.0f, 0.9f, 0.65f, 0.45f};
constexpr float HUNGER_GREY[4] = {0.0f, 0.18f, 0.46f, 0.72f};
constexpr float CHASE_SPEED[4] = {1.9f, 2.2f, 2.6f, 3.0f};
constexpr float HUNGER_GAP_LO[4] = {6.0f, 9.0f, 2.5f, 1.6f};
constexpr float HUNGER_GAP_HI[4] = {10.0f, 18.0f, 4.5f, 3.0f};
constexpr float SAT_DRAIN = 100.0f / (5.0f * 3600.0f);
constexpr float SAT_MOVE_DRAIN = 0.0018f;
constexpr float SAT_SCARE_COST = 0.35f;
constexpr float SAT_MAX_SPEED = 14.0f;
constexpr float EXCITE_TIME = 4.5f;
constexpr float EXCITE_HOT = 1.5f;
constexpr float PET_MAX_TIME = 2.5f;
constexpr float PET_COOL = 10.0f;
constexpr float PET_MIN_SAT = 15.0f;
constexpr float HEART_LIFE = 1.15f;
constexpr float HEART_RISE = 1.7f;
constexpr int HEART_CAP = 8;
constexpr float WAKE_ENERGY = 1.6f;

constexpr int CRAB_W = 5;
constexpr float CRAB_Y = SEABED_ROW - 2;
constexpr float CRAB_MIN_X = 1.5f;
constexpr float CRAB_MAX_X = COLS - 2.5f - CRAB_W;
// 鱼体字形放大倍率（256=1x）：240 屏上默认 9x12 格鱼偏小，整体放大 1.5 倍
constexpr int FISH_SCALE = 384;
constexpr int FISH_Y_OFF = -((((12 * FISH_SCALE) >> 8) - CELL_H) / 2);
// 鱼可活动的最上层（行坐标），贴近画面顶部
constexpr float FISH_TOP = WATER_TOP + 0.6f;

// 背景色（各页共用，见 pages.cpp 宏保持一致）
constexpr uint16_t BG_OUTER = gfx::rgb(0x02080b);

// 调色板
constexpr uint16_t C_PELLET = gfx::rgb(0xffb347);
constexpr uint16_t C_BUBBLE = gfx::rgb(0x8fd8ff);
constexpr uint16_t C_DUST = gfx::rgb(0x2d7f86);
constexpr uint16_t C_GREY_TO = gfx::rgb(0x6b8f8f);
constexpr uint16_t C_WHITE = 0xFFFF;

// 参考 ASCII-Aquarium：约 1/5 的鱼使用随机色相
constexpr uint16_t C_ALT_FISH[8] = {
    gfx::rgb(0x4fe8ff), gfx::rgb(0xff5fd2), gfx::rgb(0xfff4e0), gfx::rgb(0x7ec8ff),
    gfx::rgb(0xffd24a), gfx::rgb(0xff9a3c), gfx::rgb(0xc8f04a), gfx::rgb(0xa8bcc4),
};

struct PlantTone {
    uint16_t dark, mid, tip;
};
constexpr PlantTone C_PLANT_TONES[4] = {
    {gfx::rgb(0x0f5c3f), gfx::rgb(0x2fbf7f), gfx::rgb(0x9be86a)},
    {gfx::rgb(0x1b5a4a), gfx::rgb(0x38b89a), gfx::rgb(0x9ff0c0)},
    {gfx::rgb(0x1e5e35), gfx::rgb(0x55c96a), gfx::rgb(0xc8ee72)},
    {gfx::rgb(0x124f55), gfx::rgb(0x2fa8b0), gfx::rgb(0x86e6cf)},
};

enum Arch : uint8_t { ARCH_CLOWN = 0, ARCH_SHY, ARCH_STILL, ARCH_CALM };

// 卡通模式：品种 -> 卡通精灵（按 SP_* 顺序）
constexpr uint8_t kCartoonSprite[SP_COUNT] = {
    cartoon::SPR_ZEBRA,        // green 绿宝石
    cartoon::SPR_BLUE_ANGEL,   // dart 蓝飞镖
    cartoon::SPR_GOLDFISH,     // puff 粉河豚
    cartoon::SPR_YELLOW_ANGEL, // emperor 皇帝鱼
    cartoon::SPR_PURPLE_TETRA, // violet 紫罗兰
    cartoon::SPR_CLOWN,        // snapper 红鲷（小丑鱼）
    cartoon::SPR_GOLDFISH,     // wrasse 橙隆头
    cartoon::SPR_MANTA,        // glider 青滑翔（魔鬼鱼）
    cartoon::SPR_ANGELFISH,    // indigo 靛蓝鱼
    cartoon::SPR_PURPLE_TETRA, // lilac 紫丁香
    cartoon::SPR_PURPLE_TETRA, // tetra 霓虹灯
    cartoon::SPR_BLUE_TETRA,   // minnow 黄金鲦
    cartoon::SPR_JELLY,        // jelly 发光水母
    cartoon::SPR_ANGELFISH,    // angel 热带神仙鱼
    cartoon::SPR_CYAN_ANGEL,   // lantern 发光灯笼鱼
    cartoon::SPR_BUTTERFLY,    // butterfly 蝴蝶鱼
    cartoon::SPR_SEAHORSE,     // seahorse 小海马
};

// 品种中文名：ASCII 字符画 17 种 / 卡通精灵 13 种（与卡通精灵下标一致）
const char *const kSpeciesZh[SP_COUNT] = {
    "绿宝石", "蓝飞镖", "粉河豚", "皇帝鱼", "紫罗兰", "红鲷",   "橙隆头", "青滑翔", "靛蓝鱼",
    "紫丁香", "霓虹灯", "黄金鲦", "发光水母", "热带神仙鱼", "发光灯笼鱼", "蝴蝶鱼", "小海马",
};
const char *const kCartoonZh[cartoon::SPR_CRAB] = {
    "小丑鱼", "斑马鱼", "黄天使", "蓝天使", "青天使", "神仙鱼", "紫灯鱼",
    "蓝灯鱼", "蝴蝶鱼", "金鱼", "魔鬼鱼", "水母", "海马",
};

struct BodySizeDef {
    float food_lo, food_hi;
    float sleepK, dropK, glowK, waterK;
};
constexpr BodySizeDef kBodySize[11] = {
    {2, 3, 0.6f, 0.5f, 0.61f, 1.05f},   // 0 占位
    {2, 3, 0.6f, 0.5f, 0.61f, 1.05f},   // 1 占位
    {2, 3, 0.6f, 0.5f, 0.61f, 1.05f},   // 2
    {4, 5, 0.7f, 0.55f, 0.69f, 1.0f},   // 3
    {4, 5, 0.8f, 0.68f, 0.77f, 0.9f},   // 4
    {3, 4, 0.9f, 0.81f, 0.85f, 0.8f},   // 5
    {3, 4, 1.0f, 0.94f, 0.93f, 0.72f},  // 6
    {2, 3, 1.1f, 1.07f, 1.01f, 0.64f},  // 7
    {2, 3, 1.2f, 1.15f, 1.05f, 0.56f},  // 8
    {2, 3, 1.3f, 1.15f, 1.05f, 0.5f},   // 9
    {2, 3, 1.3f, 1.15f, 1.05f, 0.46f},  // 10
};
const BodySizeDef &body_size(int len) {
    return (len >= 2 && len <= 10) ? kBodySize[len] : kBodySize[7];
}

// 一个 8 邻域 + 4 方向远端的光晕
void glyph_glow(gfx::Canvas &c, int px, int py, uint8_t code, uint16_t color, int strength,
                int scale256) {
    if (strength <= 0) return;
    static const int8_t d1[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    for (const auto &o : d1)
        gfx::grid_glyph_add_scaled(c, px + o[0], py + o[1], code, color, (uint8_t)strength, scale256);
    static const int8_t d2[4][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}};
    const uint8_t s2 = (uint8_t)(strength / 3);
    for (const auto &o : d2)
        gfx::grid_glyph_add_scaled(c, px + o[0], py + o[1], code, color, s2, scale256);
}

}  // namespace

// ---------------------------------------------------------------- 品种 / 外形表

const Tank::SpeciesDef &Tank::species_def(uint8_t sp) const {
    static const SpeciesDef defs[SP_COUNT] = {
        {"green", "><>", gfx::rgb(0x50c878), 2.1f, 0.95f, ARCH_CALM},
        {"dart", ">))'>", gfx::rgb(0x2aa8ff), 2.7f, 0.85f, ARCH_SHY},
        {"puff", "oO0", gfx::rgb(0xff7fc0), 1.6f, 1.10f, ARCH_STILL},
        {"emperor", "><(('>", gfx::rgb(0xffb800), 1.9f, 1.00f, ARCH_CALM},
        {"violet", "~~{o}", gfx::rgb(0xb06cff), 1.7f, 0.90f, ARCH_CALM},
        {"snapper", "><((o>", gfx::rgb(0xff4a3c), 2.2f, 1.25f, ARCH_CLOWN},
        {"wrasse", "><(((>`", gfx::rgb(0xff8c1a), 2.0f, 1.15f, ARCH_CLOWN},
        {"glider", "><(('>", gfx::rgb(0x18c9b8), 2.4f, 1.00f, ARCH_CLOWN},
        {"indigo", "}>{{{*>", gfx::rgb(0x8f7cff), 1.9f, 0.95f, ARCH_CALM},
        {"lilac", "><((*>", gfx::rgb(0xc878ff), 1.8f, 1.00f, ARCH_STILL},
        {"tetra", ">(')>", gfx::rgb(0xff9ec8), 2.3f, 0.90f, ARCH_CALM},
        {"minnow", ">'>", gfx::rgb(0xffe14a), 2.5f, 0.85f, ARCH_SHY},
        {"jelly", "{~o~}", gfx::rgb(0x7df9ff), 1.1f, 0.80f, ARCH_STILL, 3.0f},
        {"angel", "><{o}>", gfx::rgb(0xffd166), 1.8f, 1.00f, ARCH_CALM, 1.0f, gfx::rgb(0x3f7bff)},
        {"lantern", "*~o>", gfx::rgb(0xb8ff5c), 2.4f, 0.90f, ARCH_SHY, 2.5f},
        {"butterfly", "><}o}>", gfx::rgb(0xff80b5), 2.0f, 1.05f, ARCH_CALM},
        {"seahorse", "~@>", gfx::rgb(0xffb86b), 1.3f, 0.95f, ARCH_STILL},
    };
    return defs[sp < SP_COUNT ? sp : SP_SNAPPER];
}

uint8_t Tank::archetype(uint8_t sp) {
    static const uint8_t arch[SP_COUNT] = {ARCH_CALM, ARCH_SHY, ARCH_STILL, ARCH_CALM,
                                          ARCH_CALM, ARCH_CLOWN, ARCH_CLOWN, ARCH_CLOWN,
                                          ARCH_CALM, ARCH_STILL, ARCH_CALM, ARCH_SHY,
                                          ARCH_STILL, ARCH_CALM, ARCH_SHY, ARCH_CALM,
                                          ARCH_STILL};
    return arch[sp < SP_COUNT ? sp : SP_SNAPPER];
}

const char *species_key(uint8_t sp) {
    static const char *keys[SP_COUNT] = {"green", "dart", "puff", "emperor", "violet", "snapper",
                                         "wrasse", "glider", "indigo", "lilac", "tetra", "minnow",
                                         "jelly", "angel", "lantern", "butterfly", "seahorse"};
    return keys[sp < SP_COUNT ? sp : 0];
}

int species_from_key(const char *s) {
    if (!s) return -1;
    for (int i = 0; i < SP_COUNT; i++)
        if (!strcmp(s, species_key((uint8_t)i))) return i;
    return -1;
}

const char *paint_key(uint8_t p) {
    static const char *keys[4] = {"clown", "duo", "rainbow", "mono"};
    return keys[p < 4 ? p : 0];
}

int paint_from_key(const char *s) {
    if (!s) return -1;
    for (int i = 0; i < 4; i++)
        if (!strcmp(s, paint_key((uint8_t)i))) return i;
    return -1;
}

// ---------------------------------------------------------------- RNG / 工具

uint32_t Tank::rng_next() {
    uint32_t x = rng_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_ = x;
    return x;
}

float Tank::rnd(float lo, float hi) {
    return lo + (float)(rng_next() >> 8) * (1.0f / 16777216.0f) * (hi - lo);
}

uint8_t Tank::mirror_code(uint8_t ch) {
    switch (ch) {
        case '<': return '>';
        case '>': return '<';
        case '(': return ')';
        case ')': return '(';
        case '{': return '}';
        case '}': return '{';
        case '[': return ']';
        case ']': return '[';
        case '/': return '\\';
        case '\\': return '/';
        default: return ch;
    }
}

namespace {

struct GlyphInk {
    int8_t minX, maxX;
};

// 每个字形实际墨迹的左右边界（格内 x 0..8），用于按比例紧凑排布鱼身
const GlyphInk &glyph_ink(uint8_t ch) {
    static GlyphInk table[256];
    static bool init = false;
    if (!init) {
        for (int c = 0; c < 256; c++) {
            int mn = 99, mx = -1;
            for (int r = 0; r < 12; r++) {
                const uint16_t bits = GRID_FONT[c][r];
                for (int x = 0; x < 9; x++) {
                    if (bits & (1u << x)) {
                        if (x < mn) mn = x;
                        if (x > mx) mx = x;
                    }
                }
            }
            table[c].minX = (int8_t)mn;
            table[c].maxX = (int8_t)mx;
        }
        init = true;
    }
    return table[ch];
}

constexpr int GLYPH_GAP = 1;  // 相邻字符墨迹间距（像素）

}  // namespace

uint8_t Tank::draw_char(const Fish &f, int i) {
    return f.dir > 0 ? f.body[i] : mirror_code(f.body[f.body_len - 1 - i]);
}

int Tank::glyph_advance(uint8_t ch) {
    if (ch == ' ') return 3;
    const GlyphInk &ik = glyph_ink(ch);
    if (ik.maxX < ik.minX) return 3;
    return (int)ik.maxX - (int)ik.minX + 1 + GLYPH_GAP;
}

float Tank::fish_span_px(const Fish &f) const {
    float total = 0;
    for (int i = 0; i < f.body_len; i++)
        total += (float)((glyph_advance(draw_char(f, i)) * FISH_SCALE) >> 8);
    return total;
}

namespace {
constexpr uint8_t kSleepWeight[4] = {12, 8, 18, 22};  // ×10：亲人 1.2 / 胆小 0.8 / 绕圈 1.8 / 温吞 2.2
}

uint8_t Tank::sat_tier(float sat) {
    if (sat <= HUNGER_EMPTY) return 3;
    if (sat < HUNGER_STARVING) return 2;
    if (sat < HUNGER_HUNGRY) return 1;
    return 0;
}

uint8_t Tank::hunger_tier(const Fish &f) const { return sat_tier(f.satiety); }

float Tank::sat_avg() const {
    if (!fish_n_) return 0;
    float s = 0;
    for (int i = 0; i < fish_n_; i++) s += fish_[i].satiety;
    return s / fish_n_;
}

float Tank::sat_low() const {
    if (!fish_n_) return 100;
    float m = 100;
    for (int i = 0; i < fish_n_; i++)
        if (fish_[i].satiety < m) m = fish_[i].satiety;
    return m;
}

const char *Tank::fish_name(int i) const {
    if (i < 0 || i >= fish_n_) return "";
    const uint8_t sp = fish_[i].species < SP_COUNT ? fish_[i].species : 0;
    if (!cartoon_) return kSpeciesZh[sp];
    const uint8_t spr = kCartoonSprite[sp];
    return kCartoonZh[spr < cartoon::SPR_CRAB ? spr : 0];
}

uint16_t Tank::fish_color(int i, int char_idx) const {
    if (i < 0 || i >= fish_n_) return C_WHITE;
    (void)char_idx;
    return fish_look_color(fish_[i], 0, fish_[i].body_len);
}

// ---------------------------------------------------------------- 初始化 / 存档

void Tank::init_crab() {
    crab_ = Crab();
    crab_.x = rnd(2.5f, CRAB_MAX_X - 1.0f);
    crab_.y = crab_.yTarget = CRAB_Y;
    crab_.rowT = rnd(20, 40);
    crab_.dir = rnd(0, 1) < 0.5f ? -1 : 1;
    crab_.mode = CRAB_WANDER;
    crab_.modeT = rnd(2, 3);
}

void Tank::seed_dust() {
    for (int i = 0; i < 10; i++) {
        dust_[i].x = rnd(1.2f, COLS - 2);
        dust_[i].y = rnd(WATER_TOP + 0.4f, WATER_BOTTOM - 0.2f);
        dust_[i].drift = rnd(-0.16f, 0.16f);
        dust_[i].bob = rnd(0, 6.28f);
        dust_[i].speed = rnd(0.3f, 1.0f);
    }
}

void Tank::seed_plants() {
    plant_n_ = 0;
    const int want = 10;
    int guard = 0;
    while (plant_n_ < want && guard++ < 300) {
        float x = rnd(0.8f, COLS - 0.8f);
        bool tooClose = false;
        for (int i = 0; i < plant_n_; i++)
            if (fabsf(plants_[i].x - x) < 1.35f) tooClose = true;
        if (tooClose) continue;
        Plant &p = plants_[plant_n_++];
        p = Plant();
        p.x = x;
        p.h = (float)(3 + rnd_int(7));  // 3..9 行 -> 21..63px 叶高
        p.phase = rnd(0, 6.28f);
        p.tone = (uint8_t)rnd_int(4);
        p.amp = rnd(2.2f, 4.2f);
        p.rate = rnd(0.34f, 0.6f);
        p.bud = rnd(0, 1) < 0.45f;
    }
}

bool Tank::add_fish_internal(const FishSave *profile, uint8_t forcedSpecies, float *initSat) {
    if (fish_n_ >= 8) return false;
    uint8_t sp;
    if (profile && profile->species < SP_COUNT) {
        sp = profile->species;
    } else if (forcedSpecies < SP_COUNT) {
        sp = forcedSpecies;
    } else {
        sp = (uint8_t)rnd_int(SP_COUNT);
    }
    const SpeciesDef &sd = species_def(sp);
    const uint8_t glen = (uint8_t)strlen(sd.glyph);

    Fish &f = fish_[fish_n_];
    f = Fish();
    f.species = sp;
    f.body_id = sp;
    f.body_len = glen < sizeof(f.body) ? glen : (uint8_t)(sizeof(f.body) - 1);
    memcpy(f.body, sd.glyph, f.body_len);
    f.body[f.body_len] = 0;
    f.span = fish_span_px(f) / (float)CELL_W;
    if (profile && profile->color) {
        f.color = profile->color;
    } else if (rnd(0, 1) < 0.2f) {
        f.color = C_ALT_FISH[rnd_int(8)];
    } else {
        f.color = sd.color;
    }
    // 参考实现的景深明暗：部分鱼略暗，营造前后层次
    {
        const float roll = rnd(0, 1);
        if (roll < 0.25f) f.depthK = rnd(0.62f, 0.76f);
        else if (roll < 0.70f) f.depthK = rnd(0.78f, 0.90f);
        else f.depthK = rnd(0.92f, 1.0f);
    }
    f.greed = profile ? clampf(profile->greed, 0.5f, 2.0f) : sd.greed * rnd(0.85f, 1.2f);
    f.satiety = profile ? clampf(profile->satiety, 0, 100) : (initSat ? clampf(*initSat, 0, 100) : 72.0f);
    f.rest = profile ? profile->rest : (rnd(0, 1) < 0.35f);
    f.base = sd.base * FISH_SPEED;

    // 分配编号：默认鱼优先 1，其余 2..8
    bool used[9] = {false};
    for (int i = 0; i < fish_n_; i++) used[fish_[i].id] = true;
    if (profile && profile->id >= 1 && profile->id <= 8 && !used[profile->id] &&
        (profile->id != 1 || sp == SP_SNAPPER)) {
        f.id = profile->id;
    } else if (sp == SP_SNAPPER && !used[1]) {
        f.id = 1;
    } else {
        f.id = 1;
        for (uint8_t id = 2; id <= 8; id++) {
            if (!used[id]) {
                f.id = id;
                break;
            }
        }
    }

    f.x = rnd(3.0f, (float)(COLS - 4) - f.span);
    f.y = rnd(WATER_TOP + 1.0f, WATER_BOTTOM - 0.4f);
    f.targetY = f.y;
    f.dir = rnd(0, 1) < 0.5f ? -1 : 1;
    f.think = rnd(0.3f, 2.2f);
    f.seed = rnd(0, 6.28f);
    f.emoteT = rnd(2, 5);
    f.bite = rnd(-1.2f, 1.2f);
    f.mode = MODE_CRUISE;
    f.modeT = rnd(2, 6);
    f.sleepY = f.y;
    f.exciteMax = EXCITE_TIME;
    fish_n_++;
    return true;
}

bool Tank::add_fish(int species, float satiety) {
    uint8_t sp = (species >= 0 && species < SP_COUNT) ? (uint8_t)species : 0xFF;
    float sat = satiety;
    return add_fish_internal(nullptr, sp, satiety >= 0 ? &sat : nullptr);
}

bool Tank::remove_fish() {
    for (int i = fish_n_ - 1; i >= 0; i--) {
        if (fish_[i].species != SP_SNAPPER) {
            for (int j = i; j < fish_n_ - 1; j++) fish_[j] = fish_[j + 1];
            fish_n_--;
            petFish_ = -1;
            return true;
        }
    }
    return false;
}

int Tank::add_fish_many(int species, int count) {
    if (count < 1) count = 1;
    int added = 0;
    for (int i = 0; i < count; i++) {
        if (!add_fish(species)) break;
        added++;
    }
    return added;
}

int Tank::release_fish(int species, int count) {
    if (count < 1) count = 1;
    int removed = 0;
    for (int k = 0; k < count && fish_n_ > 1; k++) {
        int idx = -1;
        if (species >= 0 && species < SP_COUNT) {
            for (int i = fish_n_ - 1; i >= 0; i--)
                if (fish_[i].species == (uint8_t)species) {
                    idx = i;
                    break;
                }
        } else {
            for (int i = fish_n_ - 1; i >= 0; i--)
                if (fish_[i].species != SP_SNAPPER) {
                    idx = i;
                    break;
                }
        }
        if (idx < 0) break;
        for (int j = idx; j < fish_n_ - 1; j++) fish_[j] = fish_[j + 1];
        fish_n_--;
        petFish_ = -1;
        removed++;
    }
    return removed;
}

void Tank::begin(uint32_t now_ms, const TankSave *save, float offline_starve) {
    rng_ = (now_ms * 2654435761u) ^ 0x5bd1e995u;
    if (!rng_) rng_ = 1;

    t_ = 0;
    freshT_ = surfaceKick_ = pearlT_ = pearlAcc_ = 0;
    surfaceCenter_ = COLS / 2.0f;
    surfaceTilt_ = surfaceHeave_ = 0;
    waterVx_ = waterVy_ = 0;
    cursorInside_ = false;
    cursorX_ = cursorY_ = -1;
    cursorStamp_ = -100;
    petFish_ = -1;
    petTime_ = 0;
    pelletSeq_ = 0;
    fish_n_ = pellet_n_ = bubble_n_ = plant_n_ = puff_n_ = heart_n_ = 0;
    ev_ = Events();

    if (save && save->fish_count > 0) {
        sandSeed_ = save->sand_seed ? save->sand_seed : (uint16_t)(1 + rnd_int(999));
        // 第一条必须是招牌红鲷：有就把红鲷挪到最前，没有就补一条
        int order[8], n = 0, defaultIdx = -1;
        for (int i = 0; i < save->fish_count && i < 8; i++) {
            if (save->fish[i].species == SP_SNAPPER && defaultIdx < 0) defaultIdx = i;
        }
        if (defaultIdx >= 0) order[n++] = defaultIdx;
        for (int i = 0; i < save->fish_count && i < 8; i++)
            if (i != defaultIdx) order[n++] = i;
        if (defaultIdx < 0) add_fish_internal(nullptr, SP_SNAPPER, nullptr);
        for (int k = 0; k < n && fish_n_ < 8; k++) {
            FishSave p = save->fish[order[k]];
            p.satiety = clampf(p.satiety - offline_starve, 0, 100);
            add_fish_internal(&p, p.species, nullptr);
        }
        if (save->plant_count > 0) {
            for (int i = 0; i < save->plant_count && plant_n_ < 10; i++) {
                const PlantSave &ps = save->plants[i];
                Plant &pl = plants_[plant_n_++];
                pl = Plant();
                pl.x = clampf(ps.x, 1.0f, COLS - 2.0f);
                pl.h = clampf((float)(ps.h ? ps.h : 3), 2, 10);
                pl.phase = rnd(0, 6.28f);
                pl.tone = ps.tone < 4 ? ps.tone : 0;
                pl.amp = clampf(ps.amp > 0.1f ? ps.amp : 2.0f, 0.5f, 5.0f);
                pl.rate = clampf(ps.rate > 0.01f ? ps.rate : 0.45f, 0.1f, 2.0f);
                pl.bud = ps.bud;
            }
        } else {
            seed_plants();
        }
    } else {
        sandSeed_ = (uint16_t)(1 + rnd_int(999));
        add_fish_internal(nullptr, SP_SNAPPER, nullptr);
        while (fish_n_ < 3) add_fish_internal(nullptr, 0xFF, nullptr);
        seed_plants();
    }
    if (plant_n_ == 0) seed_plants();
    if (!sandSeed_) sandSeed_ = 1;

    seed_dust();
    init_crab();
    for (int i = 0; i < 3; i++)
        spawn_bubble(rnd(3, COLS - 4), rnd(WATER_TOP + 2, WATER_BOTTOM));
}

void Tank::snapshot(TankSave &out) const {
    out = TankSave();
    out.fish_count = fish_n_;
    for (int i = 0; i < fish_n_; i++) {
        const Fish &f = fish_[i];
        FishSave &s = out.fish[i];
        s.id = f.id;
        s.species = f.species;
        s.body_id = f.species;
        s.paint = 0;
        s.hue = 0;
        s.color = f.color;
        s.accent = 0;
        s.greed = f.greed;
        s.satiety = floorf(f.satiety * 10.0f + 0.5f) / 10.0f;
        s.rest = f.rest;
    }
    out.plant_count = plant_n_ < 10 ? plant_n_ : 10;
    for (int i = 0; i < out.plant_count; i++) {
        const Plant &p = plants_[i];
        PlantSave &s = out.plants[i];
        s.x = p.x;
        s.amp = p.amp;
        s.rate = p.rate;
        s.h = (uint8_t)lroundf(p.h);
        s.tone = p.tone;
        s.bud = p.bud;
    }
    out.sand_seed = sandSeed_;
    out.avg_satiety = sat_avg();
}

Events Tank::consume_events() {
    Events e = ev_;
    ev_ = Events();
    return e;
}

// ---------------------------------------------------------------- 生成物

void Tank::spawn_pellet(float x, float y) {
    if (pellet_n_ >= 16) {
        for (int i = 0; i < pellet_n_ - 1; i++) pellets_[i] = pellets_[i + 1];
        pellet_n_--;
    }
    Pellet &p = pellets_[pellet_n_++];
    p.id = ++pelletSeq_;
    p.x = clampf(x, 1.4f, COLS - 2.6f);
    p.y = clampf(y, WATER_TOP + 0.2f, (float)WATER_BOTTOM);
    p.vy = 1.6f;
    p.sway = rnd(0, 6.28f);
    p.age = 0;
    p.settled = false;
}

void Tank::spawn_bubble(float x, float y, float up) {
    if (bubble_n_ >= 20) {
        for (int i = 0; i < bubble_n_ - 1; i++) bubbles_[i] = bubbles_[i + 1];
        bubble_n_--;
    }
    Bubble &b = bubbles_[bubble_n_++];
    b.x = x;
    b.y = y;
    b.v = rnd(1.2f, 2.4f) * up;
    b.ph = rnd(0, 6.28f);
}

void Tank::spawn_heart(const Fish &f) {
    if (heart_n_ >= HEART_CAP) {
        for (int i = 0; i < heart_n_ - 1; i++) hearts_[i] = hearts_[i + 1];
        heart_n_--;
    }
    Heart &h = hearts_[heart_n_++];
    h.x = f.x + f.span / 2.0f + rnd(-0.5f, 0.5f);
    h.y = f.y - 0.6f;
    h.vy = HEART_RISE * rnd(0.85f, 1.2f);
    h.sway = rnd(0, 6.28f);
    h.age = 0;
    h.life = HEART_LIFE * rnd(0.85f, 1.15f);
}

void Tank::clamp_fish(Fish &f) {
    f.x = clampf(f.x, 0, (float)COLS - f.span);
    f.y = clampf(f.y, FISH_TOP, fish_y_bottom());
}

void Tank::wrap_fish(Fish &f) {
    f.y = clampf(f.y, FISH_TOP, fish_y_bottom());
    const float out = 0.4f;
    const float pad = f.span + out;
    if (f.x > COLS + out) {
        f.x = -pad;
        f.think = rnd(0.5f, 1.6f);
        f.targetY = rnd(FISH_TOP + 0.8f, WATER_BOTTOM - 1.6f);
    } else if (f.x < -pad) {
        f.x = (float)COLS + out;
        f.think = rnd(0.5f, 1.6f);
        f.targetY = rnd(FISH_TOP + 0.8f, WATER_BOTTOM - 1.6f);
    }
}

void Tank::pour_all() {
    const float cx = rnd(5.0f, COLS - 5.0f);
    const int n = fish_n_;
    if (n <= 0) return;
    float slots[8];
    for (int i = 0; i < n; i++) slots[i] = 4.0f + (i + 0.5f) * ((COLS - 8.0f) / n);
    for (int i = n - 1; i > 0; i--) {
        int j = rnd_int(i + 1);
        float tmp = slots[i];
        slots[i] = slots[j];
        slots[j] = tmp;
    }
    for (int i = 0; i < n; i++) {
        Fish &f = fish_[i];
        f.x = clampf(cx + rnd(-4, 4), 1.5f, (float)(COLS - 3) - f.span);
        f.y = WATER_TOP + rnd(0.2f, 1.2f);
        f.returning = false;
        f.dropY = rnd(5, 15);
        const float sizeK = body_size(f.body_len).dropK;
        f.dropVy = rnd(6, 8.6f) * sizeK;
        f.falling = true;
        f.scatterX = slots[i];
        f.scatterY = rnd(WATER_TOP + 1.2f, WATER_BOTTOM - 2.0f);
        f.hasScatter = true;
        f.scatterDir = slots[i] >= f.x ? 1 : -1;
        f.dir = f.scatterDir;
        f.mode = MODE_CRUISE;
        f.modeT = rnd(0.8f, 1.6f);
        f.outT = 0;
        f.exciteT = EXCITE_TIME;
        f.exciteMax = EXCITE_TIME;
        f.scare = 0;
        f.petT = 0;
        f.petCool = 1.5f;
        f.bumpT = 0;
        f.bumpCool = 0;
        f.fullT = 0;
        f.think = rnd(0.2f, 0.8f);
        f.chasing = false;
    }
    surfaceKick_ = 2.0f;
    surfaceCenter_ = cx;
    if (freshT_ < 9.0f) freshT_ = 9.0f;
    crab_.x = rnd(2.5f, CRAB_MAX_X - 1.0f);
    crab_.mode = CRAB_WANDER;
    crab_.modeT = rnd(2, 3);
    crab_.pinch = 0;
    crab_.exciteT = 0;
    crab_.y = crab_.yTarget = CRAB_Y;
    crab_.rowT = rnd(20, 40);
    crab_.escapeRow = false;
    crab_.dir = rnd(0, 1) < 0.5f ? -1 : 1;
    petFish_ = -1;
    petTime_ = 0;
}

void Tank::clear_water() {
    pellet_n_ = 0;
    bubble_n_ = 0;
    pour_all();
    stir(1.0f);
    freshT_ = 8.0f;
}

void Tank::rescape() {
    pellet_n_ = 0;
    bubble_n_ = 0;
    seed_plants();
    sandSeed_ = (uint16_t)(1 + rnd_int(999));
    pour_all();
    pearlT_ = rnd(6, 10);
    pearlAcc_ = 0;
    freshT_ = 8.0f;
}

// ---------------------------------------------------------------- 模拟

void Tank::step(float dt) {
    if (dt <= 0) return;
    if (dt > 0.12f) dt = 0.12f;
    t_ += dt;
    freshT_ = freshT_ > dt ? freshT_ - dt : 0;
    surfaceKick_ = surfaceKick_ > dt ? surfaceKick_ - dt : 0;
    pearlT_ = pearlT_ > dt ? pearlT_ - dt : 0;

    step_pellets(dt);
    step_petting(dt);
    step_bumps(dt);
    for (int i = 0; i < fish_n_; i++) {
        Fish &f = fish_[i];
        const float x0 = f.x, y0 = f.y;
        step_fish(f, dt);
        float speed = hypotf(f.x - x0, f.y - y0) / dt;
        if (speed > SAT_MAX_SPEED) speed = SAT_MAX_SPEED;
        f.satiety = clampf(f.satiety - (SAT_DRAIN + speed * SAT_MOVE_DRAIN) * dt, 0, 100);
    }
    step_hearts(dt);
    step_crab(dt);
    step_puffs(dt);
    step_bubbles(dt);
    step_dust(dt);
    step_pearls(dt);
    step_plants(dt);
    step_water(dt);
}

void Tank::step_pellets(float dt) {
    for (int i = pellet_n_ - 1; i >= 0; i--) {
        Pellet &p = pellets_[i];
        p.age += dt;
        if (!p.settled) {
            p.y += p.vy * dt;
            p.x += sinf(t_ * 1.3f + p.sway) * 0.35f * dt;
            if (p.y >= pellet_rest_y()) {
                p.y = pellet_rest_y();
                p.settled = true;
            }
        }
        if (p.age > 45.0f) {
            pellets_[i] = pellets_[--pellet_n_];
        }
    }
}

void Tank::step_petting(float dt) {
    if (!cursorInside_) {
        petFish_ = -1;
        petTime_ = 0;
        return;
    }
    int fi = fish_at_cell(cursorX_, cursorY_);
    if (fi < 0 || fish_[fi].mode == MODE_SLEEP || fish_[fi].scare > 0 || fish_[fi].petCool > 0) {
        petFish_ = -1;
        petTime_ = 0;
        return;
    }
    Fish &f = fish_[fi];
    static const float dwell[4] = {0.45f, 0.85f, 0.6f, 0.55f};
    static const float heartGap[4] = {0.62f, 0.95f, 0.78f, 0.85f};
    const uint8_t arch = archetype(f.species);
    if (t_ - cursorStamp_ < dwell[arch]) {
        petFish_ = -1;
        petTime_ = 0;
        return;
    }
    if (petFish_ != fi) {
        petFish_ = fi;
        petTime_ = 0;
        f.petHeart = 0;
    }
    petTime_ += dt;
    f.petT = 0.25f;
    const float cx = f.x + f.span / 2.0f;
    const int toward = cursorX_ > cx ? 1 : (cursorX_ < cx ? -1 : 0);

    if (f.satiety < PET_MIN_SAT) {
        f.petHeart -= dt;
        if (f.petHeart <= 0) {
            f.petHeart = 0.9f;
            f.emote = CH_ELLIP;
            f.emoteLife = 1.2f;
        }
    } else {
        f.petHeart -= dt;
        if (f.petHeart <= 0) {
            f.petHeart = heartGap[arch] * rnd(0.8f, 1.55f);
            spawn_heart(f);
            ev_.heart++;
            if (arch == ARCH_CLOWN && toward) f.x += toward * 0.2f;
        }
    }

    if (petTime_ >= PET_MAX_TIME) {
        f.petCool = PET_COOL;
        petFish_ = -1;
        petTime_ = 0;
        f.petT = 0;
        f.dir = toward ? -toward : 1;
        f.mode = MODE_CRUISE;
        f.modeT = rnd(2, 4);
        f.think = 0.2f;
    }
}

void Tank::step_bumps(float dt) {
    for (int i = 0; i < fish_n_; i++) {
        if (fish_[i].bumpCool > 0) fish_[i].bumpCool -= dt;
        if (fish_[i].bumpT > 0) fish_[i].bumpT -= dt;
    }
    for (int i = 0; i < fish_n_; i++) {
        Fish &a = fish_[i];
        if (a.bumpCool > 0 || a.scare > 0 || a.petT > 0 || a.mode == MODE_SLEEP) continue;
        const float ax = a.x + a.span / 2.0f;
        for (int j = i + 1; j < fish_n_; j++) {
            Fish &b = fish_[j];
            if (b.bumpCool > 0 || b.scare > 0 || b.petT > 0 || b.mode == MODE_SLEEP) continue;
            if (fabsf(a.y - b.y) > 0.9f) continue;
            const float bx = b.x + b.span / 2.0f;
            const float reach = (a.span + b.span) / 4.0f;
            if (fabsf(ax - bx) > reach) continue;
            if (rnd(0, 1) > dt * 5.0f) continue;
            const int up = a.y <= b.y ? -1 : 1;
            a.bumpT = 0.55f;
            a.bumpDir = up;
            a.bumpCool = 3;
            b.bumpT = 0.55f;
            b.bumpDir = -up;
            b.bumpCool = 3;
            spawn_bubble(ax, a.y - 0.25f);
            break;
        }
        if (a.bumpCool > 0) continue;
        const float crabCx = crab_.x + CRAB_W / 2.0f;
        if (a.y > crab_.y - 1.8f && fabsf(ax - crabCx) < CRAB_W / 2.0f + 1.2f) {
            if (rnd(0, 1) < dt * 4.0f) {
                a.bumpT = 0.6f;
                a.bumpDir = -1;
                a.bumpCool = 3;
                spawn_bubble(ax, a.y - 0.25f);
            }
        }
    }
}

void Tank::step_hearts(float dt) {
    for (int i = heart_n_ - 1; i >= 0; i--) {
        Heart &h = hearts_[i];
        h.age += dt;
        h.y -= h.vy * dt;
        h.x += sinf(t_ * 3.0f + h.sway) * 0.6f * dt;
        if (h.age >= h.life) {
            for (int j = i; j < heart_n_ - 1; j++) hearts_[j] = hearts_[j + 1];
            heart_n_--;
        }
    }
}

uint8_t Tank::pick_mode(const Fish &f) {
    float total = 5 + 3 + 2 + kSleepWeight[archetype(f.species)] / 10.0f;
    float r = rnd(0, total);
    r -= 5;
    if (r <= 0) return MODE_CRUISE;
    r -= 3;
    if (r <= 0) return MODE_IDLE;
    r -= 2;
    if (r <= 0) return MODE_BURST;
    return MODE_SLEEP;
}

void Tank::step_fish(Fish &f, float dt) {
    f.think -= dt;
    f.modeT -= dt;
    if (f.glowT > 0) f.glowT = fmaxf(0, f.glowT - dt);
    f.petCool = fmaxf(0, f.petCool - dt);
    if (f.exciteT > 0) f.exciteT -= dt;
    if (f.emoteLife > 0) f.emoteLife -= dt;
    const float cx = f.x + f.span / 2.0f;

    // 刚被倒进水里：直着往下砸
    if (f.falling) {
        f.y += f.dropVy * dt;
        f.x += f.scatterDir * f.base * 0.6f * dt;
        f.dir = f.scatterDir;
        clamp_fish(f);
        if (f.y >= f.dropY) {
            f.falling = false;
            f.outT = 2.2f;
            spawn_bubble(mouth_of(f), f.y - 0.2f);
        }
        return;
    }

    // 胆小鱼受惊穿出缸外后游回来
    if (f.returning) {
        const float minX = 0, maxX = (float)COLS - f.span;
        f.dir = f.x < minX ? 1 : -1;
        f.x += f.dir * f.base * 2.6f * dt;
        f.y += sinf(t_ * 3.2f + f.seed) * 0.25f * dt;
        f.y = clampf(f.y, FISH_TOP, fish_y_bottom());
        if (f.x >= minX && f.x <= maxX) {
            f.returning = false;
            f.mode = MODE_CRUISE;
            f.modeT = rnd(2, 4);
            f.think = 0;
        }
        return;
    }

    // 被撞了一下：慢慢换个深度错开
    if (f.bumpT > 0) {
        f.y += (f.bumpDir ? f.bumpDir : 1) * 1.15f * dt;
        f.x += f.dir * f.base * 0.55f * dt;
        clamp_fish(f);
        return;
    }

    // 被摸：安静下来，只轻轻上下浮
    if (f.petT > 0) {
        f.petT -= dt;
        f.y += sinf(t_ * 2.4f + f.seed) * 0.4f * dt;
        clamp_fish(f);
        return;
    }

    // 饿出来的情绪符号
    f.emoteT -= dt;
    if (f.emoteT <= 0 && f.mode != MODE_SLEEP) {
        const uint8_t tier = hunger_tier(f);
        f.emoteT = rnd(HUNGER_GAP_LO[tier], HUNGER_GAP_HI[tier]);
        if (tier > 0) {
            f.emote = f.satiety < 5.0f ? '!' : CH_ELLIP;
            f.emoteLife = tier >= 2 ? 2.4f : 1.8f;
        }
    }

    // 受惊：顺着当前朝向往前冲
    if (f.scare > 0) {
        f.scare -= dt;
        f.x += f.dir * f.base * 3.2f * dt;
        f.y += sinf(t_ * 9.0f + f.seed) * 1.4f * dt;
        f.trail -= dt;
        if (f.trail <= 0) {
            f.trail = 0.06f;
            spawn_bubble(mouth_of(f), f.y - 0.2f);
        }
        if (archetype(f.species) == ARCH_SHY) {
            f.y = clampf(f.y, FISH_TOP, fish_y_bottom());
            if (f.scare <= 0 && (f.x < 0 || f.x > COLS - f.span)) f.returning = true;
        } else {
            const float minX = 0, maxX = (float)COLS - f.span;
            if (f.x <= minX) {
                f.x = minX;
                f.dir = 1;
            } else if (f.x >= maxX) {
                f.x = maxX;
                f.dir = -1;
            }
            clamp_fish(f);
        }
        return;
    }

    if (f.fullT > 0) f.fullT -= dt;
    int pi = -1;
    if (f.fullT <= 0 && f.satiety < APPETITE_FULL) pi = nearest_pellet(f);
    if (pi >= 0) {
        if (!f.chasing) {
            f.chasing = true;
            ev_.whoosh++;
        }
        if (f.mode == MODE_SLEEP) {
            f.mode = MODE_CRUISE;
            f.modeT = rnd(3, 6);
        }
        const Pellet &pellet = pellets_[pi];
        const float targetX = pellet.x + f.bite;
        const float dx = targetX - cx;
        const float dy = pellet.y - f.y;
        if (dx != 0) f.dir = dx > 0 ? 1 : -1;
        const float sp = f.base * CHASE_SPEED[hunger_tier(f)];
        const float sx = dx > 0 ? 1.0f : (dx < 0 ? -1.0f : 0.0f);
        const float sy = dy > 0 ? 1.0f : (dy < 0 ? -1.0f : 0.0f);
        f.x += sx * fminf(fabsf(dx), sp * dt);
        f.y += sy * fminf(fabsf(dy), sp * 0.85f * dt);
        if (fabsf(pellet.x - cx) < 1.6f && fabsf(dy) < 1.15f) eat(f, pi);
        clamp_fish(f);
        return;
    }
    f.chasing = false;

    if (step_cursor_pull(f, dt)) return;

    // 状态切换
    if (f.modeT <= 0 && f.exciteT > 0) f.modeT = 0;
    if (f.modeT <= 0) {
        const float pBurst = f.exciteT > 0 ? ((f.exciteMax - f.exciteT < EXCITE_HOT) ? 0.55f : 0.35f) : 0;
        const uint8_t oldMode = f.mode;
        f.mode = f.exciteT > 0 ? (rnd(0, 1) < pBurst ? MODE_BURST : MODE_CRUISE) : pick_mode(f);
        float minT = 4, maxT = 10;
        switch (f.mode) {
            case MODE_IDLE: minT = 1.6f; maxT = 4.2f; break;
            case MODE_BURST: minT = 0.9f; maxT = 2.2f; break;
            case MODE_SLEEP: minT = 7.0f; maxT = 16.0f; break;
            default: break;
        }
        const float baseT = rnd(minT, maxT);
        f.modeT = f.mode == MODE_SLEEP ? baseT * body_size(f.body_len).sleepK : baseT;
        if (f.mode == MODE_SLEEP) {
            f.sleepY = f.rest ? SEABED_ROW - 1.2f : clampf(f.y, FISH_TOP + 0.4f, WATER_BOTTOM - 0.6f);
        }
        if (f.mode == MODE_CRUISE || f.mode == MODE_BURST) {
            f.targetY = rnd(WATER_TOP + 0.8f, WATER_BOTTOM - 1.5f);
            f.think = rnd(1.5f, 4.0f);
            if (rnd(0, 1) < 0.5f) f.dir = rnd(0, 1) < 0.5f ? -1 : 1;
            if (f.mode == MODE_BURST && oldMode != MODE_BURST) ev_.whoosh++;
        }
    }

    if (f.mode == MODE_IDLE) {
        f.y += sinf(t_ * 1.7f + f.seed) * 0.35f * dt;
        // 偶尔原地小幅摆尾挪动
        f.x += f.dir * f.base * 0.18f * fmaxf(0.0f, sinf(t_ * 0.9f + f.seed)) * dt;
        clamp_fish(f);
        return;
    }
    if (f.mode == MODE_SLEEP) {
        const float dy = f.sleepY - f.y;
        if (fabsf(dy) > 0.12f) {
            f.y += (dy > 0 ? 1 : -1) * fminf(fabsf(dy), (f.rest ? 0.42f : 0.2f) * dt);
        } else {
            f.y += sinf(t_ * 0.7f + f.seed) * 0.1f * dt;
        }
        clamp_fish(f);
        return;
    }

    // 落水后朝自己的落点冲一段
    if (f.outT > 0) {
        f.outT -= dt;
        const float goal = f.hasScatter ? f.scatterX : f.x;
        const float gap = goal - (f.x + f.span / 2.0f);
        if (fabsf(gap) > 2.0f) f.dir = gap > 0 ? 1 : -1;
        f.x += f.dir * f.base * 3.2f * dt;
        if (f.hasScatter) {
            const float dy = f.scatterY - f.y;
            if (fabsf(dy) > 0.3f) f.y += (dy > 0 ? 1 : -1) * fminf(fabsf(dy), 2.2f * dt);
        }
        clamp_fish(f);
        return;
    }

    // 闲游 / 加速
    if (f.think <= 0) {
        f.think = rnd(1.6f, 3.8f);
        if (rnd(0, 1) < 0.35f) f.dir = -f.dir;
        if (f.mode == MODE_CRUISE || f.mode == MODE_BURST)
            f.targetY = rnd(WATER_TOP + 0.8f, WATER_BOTTOM - 1.6f);
    }
    const float freshK = freshT_ > 0 ? 1.15f : 1.0f;
    const float hungerK = HUNGER_SPEED[hunger_tier(f)] * freshK;
    float exciteK = 1.0f;
    if (f.exciteT > 0) {
        const float age = f.exciteMax - f.exciteT;
        exciteK = age < EXCITE_HOT ? 1.6f : 1.15f - 0.15f * ((age - EXCITE_HOT) / (f.exciteMax - EXCITE_HOT));
    }
    const float speed =
        (f.mode == MODE_BURST ? f.base * 2.9f : f.base) * hungerK * exciteK * 1.15f;
    // 摆尾脉冲：快速摆尾加速—滑行交替，不再是匀速直线
    const float beat = 0.5f + 0.5f * sinf(t_ * 3.4f + f.seed * 1.7f);
    const float glide = 0.68f + 0.42f * beat * beat;
    f.x += f.dir * speed * glide * dt;
    // 参考实现：水平方向流畅穿出画面，再从另一侧游回来
    wrap_fish(f);
    if (hunger_tier(f) == 3 && f.targetY < WATER_BOTTOM - 2.5f) f.targetY = WATER_BOTTOM - 2.5f;
    {
        // 柔和趋近目标深度 + 持续上下起伏，速度平滑变化形成自然弧线
        const float bob = sinf(t_ * 1.6f + f.seed * 0.7f) * 0.80f + sinf(t_ * 0.85f + f.seed * 1.3f) * 0.35f;
        const float desiredVy = clampf((f.targetY + bob - f.y) * 0.85f, -0.95f, 0.95f);
        f.vy += (desiredVy - f.vy) * fminf(1.0f, dt * 2.8f);
        f.y += f.vy * dt;
    }
    if (rnd(0, 1) < dt * (f.mode == MODE_BURST ? 0.6f : 0.1f)) {
        spawn_bubble(mouth_of(f), f.y - 0.2f);
    }
    f.y = clampf(f.y, FISH_TOP, fish_y_bottom());
}

bool Tank::teasing_crab() const {
    if (crab_.pinch > 0) return true;
    if (!cursorInside_) return false;
    const float cx = crab_.x + CRAB_W / 2.0f;
    return fabsf(cursorX_ - cx) <= 7.0f && cursorY_ >= crab_.y - 3.0f;
}

bool Tank::step_cursor_pull(Fish &f, float dt) {
    if (!cursorInside_) {
        f.orbit = 0;
        return false;
    }
    if (f.mode == MODE_SLEEP) {
        f.orbit = 0;
        return false;
    }
    const float cx = f.x + f.span / 2.0f;
    const float vx = cx - cursorX_;
    const float vy = f.y - cursorY_;
    const float dist = hypotf(vx, vy);
    const float since = t_ - cursorStamp_;

    if (archetype(f.species) == ARCH_SHY) {
        if (dist > 5.5f) {
            f.orbit = 0;
            return false;
        }
        f.orbit = 0;
        f.dir = vx > 0 ? 1 : -1;
        f.x += f.dir * f.base * 2.1f * dt;
        f.y += (vy > 0 ? 1 : -1) * 0.7f * dt;
        if (rnd(0, 1) < dt * 3.0f) spawn_bubble(mouth_of(f), f.y - 0.2f);
        f.mode = MODE_CRUISE;
        if (f.modeT < 1.0f) f.modeT = 1.0f;
        clamp_fish(f);
        return true;
    }

    if (archetype(f.species) == ARCH_STILL) {
        if (since < 1.8f || dist > 11.0f) {
            f.orbit = 0;
            return false;
        }
        if (f.orbit == 0) f.orbit = rnd(0, 1) < 0.5f ? 1.0f : -1.0f;
        const float r = dist > 0.001f ? dist : 0.001f;
        const float ux = vx / r, uy = vy / r;
        const float tx = -uy * f.orbit, ty = ux * f.orbit;
        const float err = clampf((r - 3.4f) * 0.8f, -1.2f, 1.2f);
        f.x += (tx * f.base * 0.9f - ux * err * 2.2f) * dt;
        f.y += (ty * f.base * 0.5f - uy * err * 1.6f) * dt;
        f.dir = tx >= 0 ? 1 : -1;
        f.mode = MODE_CRUISE;
        if (f.modeT < 1.0f) f.modeT = 1.0f;
        clamp_fish(f);
        return true;
    }

    if (archetype(f.species) == ARCH_CLOWN) {
        if (teasing_crab()) {
            f.orbit = 0;
            if (dist < 6.0f) {
                f.dir = vx > 0 ? 1 : -1;
                f.x += f.dir * f.base * 1.1f * dt;
                f.y += (vy > 0 ? 1 : -1) * 0.4f * dt;
                f.mode = MODE_CRUISE;
                if (f.modeT < 1.0f) f.modeT = 1.0f;
                clamp_fish(f);
                return true;
            }
            return false;
        }
        if (dist > 14.0f) {
            f.orbit = 0;
            return false;
        }
        if (f.orbit == 0) f.orbit = rnd(0, 1) < 0.5f ? 1.0f : -1.0f;
        const float r = dist > 0.001f ? dist : 0.001f;
        const float ux = vx / r, uy = vy / r;
        const float tx = -uy * f.orbit, ty = ux * f.orbit;
        const float err = clampf((r - 2.2f) * 1.0f, -1.6f, 1.6f);
        f.x += (tx * f.base * 1.3f - ux * err * 3.0f) * dt;
        f.y += (ty * f.base * 0.7f - uy * err * 2.2f) * dt;
        f.x = clampf(f.x, 0, (float)COLS - f.span);
        f.dir = tx >= 0 ? 1 : -1;
        f.mode = MODE_CRUISE;
        if (f.modeT < 2.0f) f.modeT = 2.0f;
        clamp_fish(f);
        return true;
    }

    // calm：只对正在移动的光标有反应
    f.orbit = 0;
    if (since > 0.7f || dist > 6.5f) return false;
    f.dir = cursorX_ > cx ? 1 : -1;
    const float gap = cursorX_ - f.span / 2.0f - f.x;
    if (fabsf(gap) > 3.0f) f.x += (gap > 0 ? 1 : -1) * f.base * 0.4f * dt;
    if (fabsf(vy) > 1.0f) f.y += (vy > 0 ? -1 : 1) * 0.6f * dt;
    f.mode = MODE_CRUISE;
    if (f.modeT < 1.5f) f.modeT = 1.5f;
    clamp_fish(f);
    return true;
}

void Tank::step_bubbles(float dt) {
    for (int i = bubble_n_ - 1; i >= 0; i--) {
        Bubble &b = bubbles_[i];
        b.y -= b.v * dt;
        b.x += sinf(t_ * 2.4f + b.ph) * 1.1f * dt;
        b.x = clampf(b.x, 1.2f, COLS - 2.2f);
        if (b.y < SURFACE_ROW + 0.2f) {
            ev_.bubble_pop++;
            for (int j = i; j < bubble_n_ - 1; j++) bubbles_[j] = bubbles_[j + 1];
            bubble_n_--;
        }
    }
    if (rnd(0, 1) < dt * 1.4f) spawn_bubble(rnd(2, COLS - 3), SEABED_ROW - 0.6f);
}

void Tank::step_dust(float dt) {
    for (int i = 0; i < 10; i++) {
        Dust &d = dust_[i];
        d.x += d.drift * dt;
        d.y += sinf(t_ * 0.6f + d.bob) * 0.22f * d.speed * dt;
        if (d.x < 1.2f) d.x = COLS - 2.0f;
        if (d.x > COLS - 2.0f) d.x = 1.2f;
        d.y = clampf(d.y, WATER_TOP + 0.4f, WATER_BOTTOM - 0.1f);
    }
}

void Tank::step_pearls(float dt) {
    if (pearlT_ <= 0 || plant_n_ == 0) return;
    pearlAcc_ -= dt;
    if (pearlAcc_ > 0) return;
    pearlAcc_ = rnd(0.16f, 0.36f);
    const Plant &pl = plants_[rnd_int(plant_n_)];
    spawn_bubble(pl.x + rnd(-0.5f, 0.5f), SEABED_ROW - 1.0f - pl.h * rnd(0.55f, 1.0f), 0.5f);
}

void Tank::step_plants(float dt) {
    for (int i = 0; i < plant_n_; i++) {
        Plant &pl = plants_[i];
        if (pl.waveLife > 0) {
            pl.waveT += dt;
            const float k = 1.0f - pl.waveT / pl.waveLife;
            if (k <= 0) {
                pl.waveLife = 0;
                pl.waveAmp = 0;
                pl.push = 0;
            } else {
                pl.push = pl.waveAmp * sinf(pl.waveT * 6.2f) * k;
            }
            continue;
        }
        float target = 0;
        for (int j = 0; j < fish_n_; j++) {
            const Fish &f = fish_[j];
            if (f.mode == MODE_SLEEP || f.mode == MODE_IDLE) continue;
            const float d = f.x + f.span / 2.0f - pl.x;
            if (fabsf(d) < 5.0f) target += f.dir * (1.0f - fabsf(d) / 5.0f) * 2.0f;
        }
        pl.push += (target - pl.push) * fminf(1.0f, dt * 3.5f);
    }
}

void Tank::starve(float amount) {
    if (amount <= 0) return;
    for (int i = 0; i < fish_n_; i++) {
        fish_[i].satiety = clampf(fish_[i].satiety - amount, 0.0f, 100.0f);
    }
}

void Tank::stir(float power) {
    const int dir = rnd(0, 1) < 0.5f ? -1 : 1;
    waterVx_ = dir * rnd(3.5f, 6.0f) * power;
    waterVy_ = rnd(-1.2f, 1.2f) * power;
    surfaceKick_ = 1.6f;
    for (int i = 0; i < plant_n_; i++) {
        Plant &pl = plants_[i];
        pl.waveAmp = dir * rnd(3.6f, 5.2f) * power;
        pl.waveT = 0;
        pl.waveLife = rnd(1.0f, 1.35f);
        pl.push = pl.waveAmp * 0.6f;
    }
    ev_.stir++;
}

void Tank::step_water(float dt) {
    waterVx_ *= expf(-2.6f * dt);
    waterVy_ *= expf(-3.2f * dt);
    if (fabsf(waterVx_) < 0.005f) waterVx_ = 0;
    if (fabsf(waterVy_) < 0.005f) waterVy_ = 0;
    const float wvx = waterVx_, wvy = waterVy_;
    const float energy = hypotf(wvx, wvy);
    const bool wake = energy >= WAKE_ENERGY;

    // 鱼
    for (int i = 0; i < fish_n_; i++) {
        Fish &f = fish_[i];
        if (!f.returning) {
            const float waterK = body_size(f.body_len).waterK;
            const float resist = f.mode == MODE_SLEEP ? 1.15f : 0.9f;
            f.x += wvx * dt * 1.8f * waterK * resist;
            f.y += wvy * dt * 1.05f * waterK * resist;
            wrap_fish(f);
            if (wake && f.mode == MODE_SLEEP) {
                f.mode = MODE_CRUISE;
                f.modeT = rnd(3, 6);
                f.think = rnd(0.5f, 1.5f);
            }
        }
    }
    // 水草
    for (int i = 0; i < plant_n_; i++) {
        Plant &pl = plants_[i];
        const float flex = clampf(pl.h / 5.0f, 0.6f, 1.8f);
        pl.push = clampf(pl.push + wvx * dt * (1.4f + flex), -8.0f, 8.0f);
        const float targetY = clampf(wvy * 0.45f * flex, -2.0f, 2.0f);
        pl.flowY += (targetY - pl.flowY) * fminf(1.0f, dt * 4.0f);
    }
    // 气泡
    for (int i = 0; i < bubble_n_; i++) {
        Bubble &b = bubbles_[i];
        b.x = clampf(b.x + wvx * dt * 0.8f, 1.2f, COLS - 2.2f);
        b.y = clampf(b.y + wvy * dt * 0.4f, WATER_TOP + 0.2f, (float)SEABED_ROW);
    }
    // 沙尘
    for (int i = 0; i < 10; i++) {
        Dust &d = dust_[i];
        d.x = clampf(d.x + wvx * dt * 0.5f, 1.2f, COLS - 2.0f);
        d.y = clampf(d.y + wvy * dt * 0.3f, WATER_TOP + 0.4f, WATER_BOTTOM - 0.1f);
    }
    // 鱼食
    for (int i = 0; i < pellet_n_; i++) {
        Pellet &p = pellets_[i];
        p.x = clampf(p.x + wvx * dt * 0.9f, 1.4f, COLS - 2.6f);
        if (p.settled && -wvy > 1.2f) {
            p.settled = false;
            p.vy = -0.4f;
        }
        if (!p.settled) p.y = clampf(p.y + wvy * dt * 0.5f, WATER_TOP + 0.2f, pellet_rest_y());
    }
    // 螃蟹
    crab_.x = clampf(crab_.x + wvx * dt * 0.8f, 2.0f, CRAB_MAX_X);
    {
        const float liftTarget = clampf(-wvy * 0.9f, 0.0f, 4.0f);
        crab_.air += (liftTarget - crab_.air) * fminf(1.0f, dt * 8.0f);
        if (crab_.air < 0.01f) crab_.air = 0;
        if (wake && crab_.mode == CRAB_SLEEP) {
            crab_.mode = CRAB_WANDER;
            crab_.modeT = rnd(2, 4);
        }
    }
    // 水面
    {
        const float targetTilt = clampf(wvx * 0.35f, -2.0f, 2.0f);
        const float targetHeave = clampf(wvy * 0.35f, -1.5f, 1.5f);
        surfaceTilt_ += (targetTilt - surfaceTilt_) * fminf(1.0f, dt * 6.0f);
        surfaceHeave_ += (targetHeave - surfaceHeave_) * fminf(1.0f, dt * 6.0f);
    }
}

// ---------------------------------------------------------------- 螃蟹

void Tank::pick_crab_mode(uint8_t &mode, float &modeT) {
    const float cx = crab_.x + CRAB_W / 2.0f;
    const bool near = cursorInside_ && fabsf(cursorX_ - cx) <= 12.0f;
    const float r = rnd(0, 1);
    if (crab_.exciteT > 0) {
        mode = near ? CRAB_CHASE : CRAB_WANDER;
        modeT = near ? rnd(1.0f, 2.0f) : rnd(2, 4);
        return;
    }
    if (r < 0.32f) {
        mode = CRAB_SLEEP;
        modeT = rnd(7, 16);
    } else if (r < 0.76f) {
        mode = CRAB_WANDER;
        modeT = rnd(5, 11);
    } else if (near && r < 0.91f) {
        mode = CRAB_CHASE;
        modeT = rnd(1.2f, 2.4f);
    } else if (near) {
        mode = CRAB_FLEE;
        modeT = rnd(0.8f, 1.6f);
    } else {
        mode = CRAB_WANDER;
        modeT = rnd(3, 6);
    }
}

void Tank::yield_to_fish(float dt, float cx) {
    if (crab_.mode == CRAB_DODGE || crab_.pinch > 0) return;
    for (int i = 0; i < fish_n_; i++) {
        const Fish &f = fish_[i];
        if (f.mode == MODE_SLEEP) continue;
        if (f.y < crab_.y - 2.2f) continue;
        const float dx = f.x + f.span / 2.0f - cx;
        if (fabsf(dx) > 5.5f) continue;
        const float p = crab_.mode == CRAB_SLEEP ? dt * 0.18f : dt * 2.2f;
        if (rnd(0, 1) >= p) continue;
        crab_.mode = CRAB_DODGE;
        crab_.modeT = rnd(0.6f, 1.2f);
        crab_.dodgeDir = dx > 0 ? -1 : 1;
        return;
    }
}

void Tank::step_crab(float dt) {
    Crab &crab = crab_;
    const float cx = crab.x + CRAB_W / 2.0f;
    crab.modeT -= dt;
    if (crab.exciteT > 0) crab.exciteT = crab.exciteT > dt ? crab.exciteT - dt : 0;
    if (crab.pinch > 0) crab.pinch = crab.pinch > dt ? crab.pinch - dt : 0;

    if (crab.escapeRow && crab.mode != CRAB_FLEE) {
        crab.escapeRow = false;
        crab.yTarget = crab.y;
        crab.rowT = rnd(20, 40);
    }
    if (crab.escapeRow && crab.pinch <= 0) {
        const float dy = crab.yTarget - crab.y;
        crab.y += (dy > 0 ? 1 : (dy < 0 ? -1 : 0)) * fminf(fabsf(dy), 1.8f * dt);
        crab.y = clampf(crab.y, CRAB_Y, CRAB_Y + 1.0f);
        if (fabsf(crab.yTarget - crab.y) <= 0.01f) {
            crab.y = crab.yTarget;
            crab.escapeRow = false;
            crab.rowT = rnd(20, 40);
        }
    } else if (crab.mode != CRAB_SLEEP && crab.pinch <= 0) {
        crab.rowT -= dt;
        if (crab.rowT <= 0) {
            crab.rowT = rnd(20, 40);
            crab.yTarget = crab.yTarget == CRAB_Y ? CRAB_Y + 1.0f : CRAB_Y;
        }
        const float dy = crab.yTarget - crab.y;
        if (fabsf(dy) > 0.01f) crab.y += (dy > 0 ? 1 : -1) * fminf(fabsf(dy), 0.25f * dt);
        crab.y = clampf(crab.y, CRAB_Y, CRAB_Y + 1.0f);
    }

    if (crab.modeT <= 0) pick_crab_mode(crab.mode, crab.modeT);
    yield_to_fish(dt, cx);

    float vx = 0;
    if (crab.mode == CRAB_SLEEP) {
        vx = 0;
    } else if (crab.mode == CRAB_CHASE && cursorInside_) {
        const float d = cursorX_ - cx;
        if (fabsf(d) > 1.4f) vx = (d > 0 ? 1 : -1) * 2.0f;
    } else if (crab.mode == CRAB_FLEE) {
        const float d = cursorInside_ ? cx - cursorX_ : cosf(t_ * 0.8f) * 4.0f;
        vx = (d == 0 ? 1 : (d > 0 ? 1 : -1)) * 3.4f;
    } else if (crab.mode == CRAB_DODGE) {
        vx = (crab.dodgeDir ? crab.dodgeDir : 1.0f) * 2.6f;
    } else {
        const float sway = sinf(t_ * 0.75f + crab.x * 0.4f);
        const float wanderSpeed = crab.exciteT > 0 ? 1.25f : 0.75f;
        vx = (fabsf(sway) < 0.6f && crab.exciteT <= 0) ? 0.0f : (sway > 0 ? 1 : -1) * wanderSpeed;
    }

    if (vx != 0) {
        crab.dir = vx > 0 ? 1 : -1;
        crab.walk += fabsf(vx) * dt;
        crab.stride += fabsf(vx) * dt * 2.4f;
        crab.puffs -= fabsf(vx) * dt;
        if (crab.puffs <= 0) {
            crab.puffs = rnd(0.35f, 0.6f);
            for (int k = 0; k < 2; k++) {
                if (puff_n_ >= 18) {
                    for (int i = 0; i < puff_n_ - 1; i++) puffs_[i] = puffs_[i + 1];
                    puff_n_--;
                }
                SandPuff &p = puffs_[puff_n_++];
                p.x = cx + rnd(-2.4f, 2.4f);
                p.y = fminf(crab.y + 1.5f, SEABED_ROW - 0.5f);
                p.vx = rnd(-1.0f, 1.0f);
                p.age = 0;
            }
        }
    }
    crab.speed = vx;

    const float next = crab.x + vx * dt;
    if (next < CRAB_MIN_X || next > CRAB_MAX_X) {
        crab.x = clampf(next, CRAB_MIN_X, CRAB_MAX_X);
        crab.mode = CRAB_WANDER;
        crab.modeT = rnd(0.8f, 1.8f);
    } else {
        crab.x = next;
    }
}

void Tank::step_puffs(float dt) {
    for (int i = puff_n_ - 1; i >= 0; i--) {
        SandPuff &p = puffs_[i];
        p.age += dt;
        p.y -= dt * 0.3f;
        p.x += p.vx * dt;
        if (p.age > 1.3f) {
            for (int j = i; j < puff_n_ - 1; j++) puffs_[j] = puffs_[j + 1];
            puff_n_--;
        }
    }
}

bool Tank::crab_at_cell(float c, float r) const {
    const int y = lroundf(crab_.y - crab_.air);
    const int rr = (int)r;
    const int rMax = y + (cartoon_ ? 2 : 1);
    if (rr < y - 1 || rr > rMax) return false;
    const int x0 = lroundf(crab_.x);
    return c >= x0 - 0.4f && c <= x0 + CRAB_W - 0.6f;
}

void Tank::pinch_crab(float cellC) {
    Crab &crab = crab_;
    crab.pinch = 0.75f;
    crab.pinchFrom = cellC;
    crab.mode = CRAB_FLEE;
    crab.modeT = rnd(1.8f, 2.4f);
    crab.dir = cellC < crab.x + CRAB_W / 2.0f ? 1 : -1;
    crab.escapeRow = rnd(0, 1) < 0.85f;
    if (crab.escapeRow) {
        crab.yTarget = crab.y < CRAB_Y + 0.5f ? CRAB_Y + 1.0f : CRAB_Y;
        crab.rowT = 999;
    }
    for (int i = 0; i < 8; i++) {
        if (puff_n_ >= 18) {
            for (int j = 0; j < puff_n_ - 1; j++) puffs_[j] = puffs_[j + 1];
            puff_n_--;
        }
        SandPuff &p = puffs_[puff_n_++];
        p.x = crab.x + CRAB_W / 2.0f + rnd(-1.6f, 1.6f);
        p.y = fminf(crab.y + 1.5f, SEABED_ROW - 0.5f);
        p.vx = rnd(-1.2f, 1.2f);
        p.age = 0;
    }
    ev_.pinch++;
}

// ---------------------------------------------------------------- 喂食 / 点击 / 光标

bool Tank::wants_pellet(Fish &f, const Pellet &p) {
    if (f.satiety >= APPETITE_FULL) return false;
    const uint8_t tier = hunger_tier(f);
    if (tier >= 2) return true;
    if (f.want == p.id) return f.want_yes;
    const float appetite = 1.0f - f.satiety / 100.0f;
    const float eager = tier == 1 ? 1.35f : 1.0f;
    f.want = p.id;
    f.want_yes = rnd(0, 1) < clampf(appetite * f.greed * eager, 0.02f, 0.99f);
    return f.want_yes;
}

int Tank::nearest_pellet(Fish &f) {
    const float cx = f.x + f.span / 2.0f;
    int best = -1;
    float bestD = 1e9f;
    for (int i = 0; i < pellet_n_; i++) {
        const float dx = pellets_[i].x - cx;
        const float dy = pellets_[i].y - f.y;
        const float d = dx * dx + dy * dy * 2.4f;
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    if (best < 0) return -1;
    if (!wants_pellet(f, pellets_[best])) return -1;
    return best;
}

void Tank::eat(Fish &f, int pelletIdx) {
    const Pellet pellet = pellets_[pelletIdx];
    for (int i = pelletIdx; i < pellet_n_ - 1; i++) pellets_[i] = pellets_[i + 1];
    pellet_n_--;
    const uint8_t wasTier = hunger_tier(f);
    const BodySizeDef &bs = body_size(f.body_len);
    const int lo = (int)bs.food_lo, hi = (int)bs.food_hi;
    f.satiety = clampf(f.satiety + lo + (float)rnd_int(hi - lo + 1), 0, 100);
    spawn_bubble(pellet.x, pellet.y);
    f.think = 0.2f;
    if (wasTier >= 2) f.fullT = rnd(0.12f, 0.35f);
    else if (wasTier == 1) f.fullT = rnd(0.7f, 1.4f);
    else f.fullT = rnd(DIGEST_LO, DIGEST_HI);
    f.want = -1;
    f.chasing = false;
    ev_.nibble++;
}

int Tank::fish_at_cell(float c, float r) const {
    for (int i = 0; i < fish_n_; i++) {
        const Fish &f = fish_[i];
        const int c0 = lroundf(f.x);
        if (fabsf(f.y - r) <= 0.8f && c >= c0 - 1 && c <= c0 + ceilf(f.span)) return i;
    }
    return -1;
}

void Tank::scare_fish(Fish &f) {
    f.scare = 1.1f;
    f.think = 0.2f;
    f.returning = false;
    f.chasing = false;
    f.satiety = clampf(f.satiety - SAT_SCARE_COST, 0, 100);
    if (f.mode == MODE_SLEEP) {
        f.mode = MODE_CRUISE;
        f.modeT = rnd(3, 6);
    }
    ev_.scare++;
    ev_.whoosh++;
    for (int i = 0; i < 3; i++) spawn_bubble(mouth_of(f) + rnd(-0.6f, 0.6f), f.y - 0.2f);
}

bool Tank::feed_cell(float c, float r) {
    if (r < WATER_TOP || r > WATER_BOTTOM || c < 1 || c > COLS - 2) return false;
    const int n = 1 + rnd_int(3);
    for (int i = 0; i < n; i++) spawn_pellet(c + rnd(-2.2f, 2.2f), r + rnd(-1.2f, 1.2f));
    ev_.splash++;
    return true;
}

bool Tank::feed_at_px(int x, int y) {
    const int c = px_to_col(x), r = px_to_row(y);
    if (feed_cell((float)c, (float)r)) return true;
    return feed_cell(COLS / 2.0f, WATER_TOP + 3.0f);
}

void Tank::feed_handful() {
    const int n = 12;
    for (int i = 0; i < n; i++) spawn_pellet(rnd(2.0f, COLS - 3.0f), rnd(WATER_TOP + 0.3f, WATER_TOP + 3.0f));
    ev_.splash++;
}

int Tank::click_at_px(int x, int y) {
    const float c = (float)px_to_col(x), r = (float)px_to_row(y);
    if (crab_at_cell(c, r)) {
        pinch_crab(c);
        return 1;
    }
    const int fi = fish_at_cell(c, r);
    if (fi >= 0) {
        scare_fish(fish_[fi]);
        return 2;
    }
    return 0;
}

void Tank::cursor_px(int x, int y, bool down, bool moved) {
    (void)moved;
    if (!down) {
        clear_cursor();
        return;
    }
    const float c = (float)px_to_col(x);
    const float r = (float)px_to_row(y);
    const bool inside = c >= 0 && c <= COLS - 1 && r >= WATER_TOP && r <= WATER_BOTTOM;
    const bool changed = (c != cursorX_ || r != cursorY_ || inside != cursorInside_);
    cursorX_ = c;
    cursorY_ = r;
    cursorInside_ = inside;
    if (changed) cursorStamp_ = t_;
}

void Tank::clear_cursor() {
    cursorInside_ = false;
    cursorX_ = cursorY_ = -1;
}

// ---------------------------------------------------------------- 绘制：字符缓冲

void Tank::put(float c, float r, uint8_t ch, uint16_t color, bool outline) {
    const int ci = lroundf(c), ri = lroundf(r);
    if (ci < 0 || ci >= COLS || ri < 0 || ri >= ROWS) return;
    const int i = ri * COLS + ci;
    bufCh_[i] = ch;
    bufCo_[i] = color;
    bufOutline_[i] = outline ? 1 : 0;
}

uint16_t Tank::fish_look_color(const Fish &f, int i, int len) const {
    // 参考实现：整条鱼统一本色，按深度层做亮度衰减
    const SpeciesDef &sd = species_def(f.species);
    uint16_t base = f.color;
    const int bi = f.dir > 0 ? i : len - 1 - i;
    if (sd.accent && bi > 0 && bi < len - 1 && (bi & 1) == 0) base = sd.accent;
    float k = f.depthK;
    if (sd.glow > 1.2f) {
        if (k < 0.9f) k = 0.9f;
        k *= 0.86f + 0.14f * sinf(t_ * 2.2f + f.seed);
    }
    return gfx::scale565(base, (int)(k * 256.0f));
}

uint16_t Tank::fish_char_color(const Fish &f, int i, int len) const {
    if (f.scare > 0) return C_WHITE;
    uint16_t c = fish_look_color(f, i, len);
    const float grey = HUNGER_GREY[hunger_tier(f)];
    return grey > 0 ? gfx::mix565(c, C_GREY_TO, (int)(grey * 256.0f)) : c;
}

int Tank::fish_wave_px(const Fish &f, int i, int len) const {
    if (len <= 1) return 0;
    // 参考实现：整条鱼身按绘制顺序传播的行进正弦波
    const int drawIdx = f.dir > 0 ? i : len - 1 - i;
    float amp = 1.0f;
    if (f.mode == MODE_SLEEP) amp = 0.35f;
    else if (f.mode == MODE_IDLE) amp = 0.65f;
    else if (f.mode == MODE_BURST) amp = 1.25f;
    const float wave =
        sinf(t_ * FISH_SWIM_WAVE_SPEED + f.seed - (float)drawIdx * FISH_SWIM_WAVE_SPACING);
    return lroundf(wave * FISH_SWIM_WAVE_AMPLITUDE * amp);
}

void Tank::compose() {
    for (int i = 0; i < COLS * ROWS; i++) {
        bufCh_[i] = 0;
        bufOutline_[i] = 1;
    }
    draw_dust();

    if (!cartoon_) {
        for (int i = 0; i < pellet_n_; i++) {
            const Pellet &p = pellets_[i];
            const bool fade = p.age > 42.0f && ((int)(t_ * 4.0f) % 2 == 0);
            put(p.x, p.y, fade ? CH_DOT : '*', C_PELLET);
        }
    }
    for (int i = 0; i < bubble_n_; i++) {
        const Bubble &b = bubbles_[i];
        put(b.x, b.y, b.y < WATER_TOP + 2.0f ? 'o' : CH_DEG, C_BUBBLE);
    }

    // 鱼（鱼身由 render_grid 带上下摆动绘制，这里只放睡眠/情绪符号）
    for (int fi = 0; fi < fish_n_; fi++) {
        const Fish &f = fish_[fi];
        const int c0 = lroundf(f.x), r = lroundf(f.y);
        const int len = f.body_len;
        if (f.mode == MODE_SLEEP) {
            put((float)(c0 + lroundf(f.span) + 1), (float)(r - 1), ((int)(t_ * 0.8f) % 2 == 0) ? 'z' : 'Z',
                gfx::rgb(0x2f8e89));
        }
        if (f.emote && f.emoteLife > 0) {
            const float k = fminf(1.0f, f.emoteLife / 1.2f);
            put((float)(c0 + lroundf(f.span) / 2), (float)(r - 1), f.emote,
                gfx::mix565(gfx::rgb(0x2b4a4a), gfx::rgb(0xc9f7f2), (int)(k * 256.0f)));
        }
    }

    // 爱心
    for (int i = 0; i < heart_n_; i++) {
        const Heart &h = hearts_[i];
        const float k = fminf(0.85f, h.age / h.life);
        put(h.x, h.y, CH_HEART, gfx::mix565(gfx::rgb(0xff8ada), gfx::rgb(0x3a2230), (int)(k * 256.0f)),
            false);
    }

    // 螃蟹踢起的沙
    for (int i = 0; i < puff_n_; i++) put(puffs_[i].x, puffs_[i].y, CH_DOT, gfx::rgb(0xb07a5e));

    if (!cartoon_) draw_crab();
}

void Tank::draw_dust() {
    for (int i = 0; i < 10; i++) put(dust_[i].x, dust_[i].y, CH_DOT, C_DUST);
}

void Tank::render_plants(gfx::Canvas &c) {
    // 参考 ASCII-Aquarium 的水草：双线像素叶片 + 渐变三段色 + 2~5 根侧枝
    const int y0 = PAD_Y + (SEABED_ROW - 1) * CELL_H + 4;
    for (int i = 0; i < plant_n_; i++) {
        const Plant &pl = plants_[i];
        const PlantTone &tone = C_PLANT_TONES[pl.tone < 4 ? pl.tone : 0];
        const float bx = clampf(pl.x * CELL_W, 6.0f, (float)gfx::W - 6.0f);
        const float bladeH = clampf(pl.h * 7.0f, 20.0f, 66.0f);
        const float swaySpeed = pl.rate * 1.6f;
        const float sway =
            sinf(t_ * (0.8f + 0.09f * i) * swaySpeed + i * 0.7f) * pl.amp * 2.2f;

        auto pointAt = [&](float u, float &ox, float &oy) {
            const float bodyWave =
                sinf(t_ * (1.05f + i * 0.025f) * swaySpeed - u * 5.1f + i * 0.72f);
            const float ripple = sinf(t_ * 0.72f * swaySpeed + u * 9.0f + i * 1.31f);
            const float bend = sway * u * (0.20f + 0.80f * u);
            const float travel = bodyWave * (1.0f + bladeH * 0.055f) * u * u;
            const float detail = ripple * 1.2f * u;
            ox = bx + bend + travel + detail + pl.push * 3.0f * u;
            oy = (float)y0 - u * bladeH + pl.flowY * u;
        };

        // 阴影线（双线效果）
        int sxPrev = 0, syPrev = 0;
        for (int s = 0; s <= 8; s++) {
            const float u = (float)s / 8.0f;
            float ox, oy;
            pointAt(u, ox, oy);
            const int px = lroundf(ox) + 1, py = lroundf(oy) + 1;
            if (s > 0 && u < 0.78f) gfx::line(c, sxPrev, syPrev, px, py, tone.dark, 150);
            sxPrev = px;
            syPrev = py;
        }
        // 主叶片：根深、身中、尖亮
        int pxPrev = 0, pyPrev = 0;
        for (int s = 0; s <= 8; s++) {
            const float u = (float)s / 8.0f;
            float ox, oy;
            pointAt(u, ox, oy);
            const int px = lroundf(ox), py = lroundf(oy);
            const uint16_t col = u < 0.38f ? tone.dark : (u < 0.76f ? tone.mid : tone.tip);
            if (s > 0) gfx::line(c, pxPrev, pyPrev, px, py, col, 235);
            pxPrev = px;
            pyPrev = py;
        }
        // 侧枝
        const int branches = clampi((int)(bladeH / 14.0f), 2, 5);
        for (int b = 0; b < branches; b++) {
            const float u = clampf(0.30f + b * 0.14f + ((i + b) % 3) * 0.018f, 0.0f, 0.88f);
            float ox, oy;
            pointAt(u, ox, oy);
            const float branchLen = 5.5f + (float)((i * 3 + b * 5) % 5);
            const float side = ((i + b) & 1) ? 1.0f : -1.0f;
            const float wiggle = sinf(t_ * 1.8f + i * 0.9f + b * 1.7f) * 1.2f;
            const int ex = lroundf(ox + side * (branchLen * 0.58f + fabsf(sway) * 0.05f) + wiggle);
            const int ey = lroundf(oy - branchLen * 0.78f);
            gfx::line(c, lroundf(ox), lroundf(oy), ex, ey, (b & 1) ? tone.dark : tone.mid, 220);
        }
    }
}

void Tank::draw_crab() {
    crabGlyph_n_ = 0;
    const Crab &crab = crab_;
    const int x = lroundf(crab.x);
    const int y = lroundf(crab.y - crab.air);
    const bool asleep = crab.mode == CRAB_SLEEP && crab.pinch <= 0;
    const int by = asleep ? y + 1 : y;
    const bool pinching = crab.pinch > 0;
    const bool snap = ((int)(crab.pinch * 16.0f)) % 2 == 1;
    const bool blink = !pinching && ((int)(t_ * 3.2f + 2.0f)) % 9 == 3;
    const bool flail = ((int)(t_ * 8.0f)) % 2 == 0;
    const uint16_t crabBody = gfx::rgb(0xff7a45);
    const uint16_t crabLeg = gfx::mix565(gfx::rgb(0xc2643c), crabBody, 0.3f * 256.0f);
    const uint16_t crabClaw = gfx::mix565(gfx::rgb(0xffb36b), crabBody, 0.3f * 256.0f);
    const uint16_t crabClawFlash = gfx::mix565(gfx::rgb(0xffd166), crabBody, 0.2f * 256.0f);
    const uint16_t crabEye = gfx::mix565(gfx::rgb(0xffe9a8), crabBody, 0.15f * 256.0f);
    const uint16_t crabEyeDim = gfx::mix565(gfx::rgb(0xc9a06a), crabBody, 0.2f * 256.0f);

    uint8_t left = 'V', right = 'V';
    if (asleep) {
        left = '>';
        right = '<';
    } else if (pinching) {
        left = snap ? '>' : 'V';
        right = snap ? '<' : 'V';
    } else if (crab.mode == CRAB_CHASE) {
        const bool towardLeft = cursorInside_ && cursorX_ < x + CRAB_W / 2.0f;
        left = towardLeft ? '<' : 'V';
        right = towardLeft ? 'V' : '>';
    } else if (crab.mode == CRAB_FLEE) {
        left = flail ? '\\' : '/';
        right = flail ? '/' : '\\';
    }
    const uint16_t clawCo = pinching ? crabClawFlash : crabClaw;

    auto putRec = [&](int gx, int gy, uint8_t ch, uint16_t color) {
        put((float)gx, (float)gy, ch, color);
        if (crabGlyph_n_ < 20) {
            crabGlyphs_[crabGlyph_n_].c = (int8_t)lroundf((float)gx);
            crabGlyphs_[crabGlyph_n_].r = (int8_t)lroundf((float)gy);
            crabGlyphs_[crabGlyph_n_].ch = ch;
            crabGlyphs_[crabGlyph_n_].color = color;
            crabGlyph_n_++;
        }
    };

    const bool stepping = fabsf(crab.speed) > 0.15f;
    const bool stepPhase = ((int)crab.stride) % 2 == 0;
    putRec(x, by, '(', crabBody);
    putRec(x + 4, by, ')', crabBody);
    putRec(x + 1, by, stepping && stepPhase ? '\'' : '_', crabBody);
    putRec(x + 2, by, '^', crabBody);
    putRec(x + 3, by, stepping && !stepPhase ? '\'' : '_', crabBody);

    putRec(x, by - 1, left, clawCo);
    putRec(x + 4, by - 1, right, clawCo);

    if (asleep) {
        putRec(x + 1, by - 1, '-', crabEyeDim);
        putRec(x + 3, by - 1, '-', crabEyeDim);
    } else if (!blink) {
        putRec(x + 1, by - 1, '.', crabEye);
        putRec(x + 3, by - 1, '.', crabEye);
    }
}

// ---------------------------------------------------------------- 绘制：像素层

void Tank::render_backdrop(gfx::Canvas &c) {
    gfx::fill(c, BG_OUTER);

    // 整屏水体：无水面线，水和鱼铺满整个画面
    gfx::vgradient(c, 0, 0, gfx::W, gfx::H, gfx::rgb(0x061a20), 255, gfx::rgb(0x031116), 255);
    gfx::vgradient(c, 0, 0, gfx::W, gfx::H, gfx::rgb(0x0b343c), 44, gfx::rgb(0x07222b), 96);
}

void Tank::render_sand(gfx::Canvas &c) {
    const int x0 = 0;
    const int x1 = gfx::W - 1;
    const float baseY = (float)(PAD_Y + (SEABED_ROW - 1) * CELL_H);
    const int bottom = gfx::H;

    const int seed = sandSeed_ ? sandSeed_ : 1;
    const float ph1 = (seed % 97) * 0.13f;
    const float ph2 = (seed % 53) * 0.21f;

    float topY[gfx::W + 4];
    for (int x = x0; x <= x1; x++) {
        const float t = (float)(x - x0) / (float)(x1 - x0);
        topY[x - x0] = baseY + sinf(t * 11.0f + 1.3f + ph1) * CELL_H * 0.22f +
                       sinf(t * 27.0f + ph2) * CELL_H * 0.10f;
    }

    // 三停渐变填充沙面：rgb(58,196,176) 30% → rgb(34,130,122) 22% → rgb(10,60,60) 6%
    const float yStart = baseY - CELL_H;
    const float yEnd = (float)bottom;
    for (int y = (int)yStart; y < bottom; y++) {
        const float tt = ((float)y - yStart) / (yEnd - yStart);
        int r, g, b, a;
        if (tt < 0.55f) {
            const float k = tt / 0.55f;
            r = (int)(58 + (34 - 58) * k);
            g = (int)(196 + (130 - 196) * k);
            b = (int)(176 + (122 - 176) * k);
            a = (int)(77 + (56 - 77) * k);
        } else {
            const float k = (tt - 0.55f) / 0.45f;
            r = (int)(34 + (10 - 34) * k);
            g = (int)(130 + (60 - 130) * k);
            b = (int)(122 + (60 - 122) * k);
            a = (int)(56 + (15 - 56) * k);
        }
        uint16_t col = gfx::rgb((r << 16) | (g << 8) | b);
        for (int x = x0; x <= x1; x++)
            if (y + 0.5f >= topY[x - x0]) gfx::blend_px(c, x, y, col, (uint8_t)a);
    }

    // 石子
    const int sw = 31;
    for (int i = 0; i < 5; i++) {
        auto fr = [](float v) { return v - floorf(v); };
        const float r1 = fr(sinf(seed * 12.9898f + i * 78.233f) * 43758.5453f);
        const float r2 = fr(sinf(seed * 39.3467f + i * 11.135f) * 24634.6345f);
        const float tx = 0.12f + r1 * 0.78f;
        const float ty = 0.48f + r2 * 0.42f;
        const int px = (int)(x0 + (x1 - x0) * tx);
        const int py = (int)(baseY + (bottom - baseY) * ty);
        gfx::fill_ellipse_alpha(c, px, py, 3, 2, gfx::rgb(0x1c6a64), 92);
    }
}

void Tank::render_glow(gfx::Canvas &c) {
    // 鱼：各鱼本色的加色光晕
    for (int fi = 0; fi < fish_n_; fi++) {
        const Fish &f = fish_[fi];
        const int baseX = PAD_X + lroundf(f.x * CELL_W);
        const int baseY = PAD_Y + lroundf(f.y * CELL_H) + FISH_Y_OFF;
        const int len = f.body_len;
        const SpeciesDef &sd = species_def(f.species);
        const float glowK = clampf(body_size(len).glowK, 0.6f, 1.05f);
        const float breath = f.glowT > 0 ? 1.0f : 0.0f;
        float glow = sd.glow;
        if (glow > 1.2f) glow *= 0.82f + 0.26f * sinf(t_ * 2.1f + f.seed);
        int strength = (int)((24 + 12 * breath) * glowK * glow);
        if (strength > 130) strength = 130;
        if (f.mode == MODE_SLEEP) strength = strength * 6 / 10;
        int cursor = 0;
        for (int i = 0; i < len; i++) {
            const uint8_t ch = draw_char(f, i);
            const GlyphInk &ik = glyph_ink(ch);
            const int off = cursor - (ik.maxX >= ik.minX ? ((ik.minX * FISH_SCALE) >> 8) : 0);
            const uint16_t col = fish_char_color(f, i, len);
            glyph_glow(c, baseX + off, baseY + fish_wave_px(f, i, len), ch, col, strength,
                       FISH_SCALE);
            cursor += (glyph_advance(ch) * FISH_SCALE) >> 8;
        }
    }
    // 螃蟹：统一暖橙
    for (int i = 0; i < crabGlyph_n_; i++) {
        const CrabGlyph &g = crabGlyphs_[i];
        glyph_glow(c, PAD_X + g.c * CELL_W, PAD_Y + g.r * CELL_H, g.ch, gfx::rgb(0xff8a4a), 36, 256);
    }
}

void Tank::render_grid(gfx::Canvas &c) {
    // 描边（向下偏 1px 的深色影子）
    for (int r = 0; r < ROWS; r++) {
        for (int col = 0; col < COLS; col++) {
            const int i = r * COLS + col;
            const uint8_t ch = bufCh_[i];
            if (!ch || !bufOutline_[i]) continue;
            gfx::grid_glyph(c, PAD_X + col * CELL_W, PAD_Y + r * CELL_H + 1, ch, gfx::rgb(0x02080b), 110);
        }
    }
    for (int r = 0; r < ROWS; r++) {
        for (int col = 0; col < COLS; col++) {
            const int i = r * COLS + col;
            const uint8_t ch = bufCh_[i];
            if (!ch) continue;
            gfx::grid_glyph(c, PAD_X + col * CELL_W, PAD_Y + r * CELL_H, ch, bufCo_[i], 255);
        }
    }
    // 鱼：按字形墨迹宽度紧凑排布，逐字符上下偏移做摆尾游动，画在网格之上
    if (!cartoon_)
    for (int fi = 0; fi < fish_n_; fi++) {
        const Fish &f = fish_[fi];
        const int baseX = PAD_X + lroundf(f.x * CELL_W);
        const int baseY = PAD_Y + lroundf(f.y * CELL_H) + FISH_Y_OFF;
        const int len = f.body_len;
        int cursor = 0;
        for (int i = 0; i < len; i++) {
            const uint8_t ch = draw_char(f, i);
            const GlyphInk &ik = glyph_ink(ch);
            const int off = cursor - (ik.maxX >= ik.minX ? ((ik.minX * FISH_SCALE) >> 8) : 0);
            gfx::grid_glyph_scaled(c, baseX + off, baseY + fish_wave_px(f, i, len) + 1, ch,
                                   gfx::rgb(0x02080b), 110, FISH_SCALE);
            cursor += (glyph_advance(ch) * FISH_SCALE) >> 8;
        }
        cursor = 0;
        for (int i = 0; i < len; i++) {
            const uint8_t ch = draw_char(f, i);
            const GlyphInk &ik = glyph_ink(ch);
            const int off = cursor - (ik.maxX >= ik.minX ? ((ik.minX * FISH_SCALE) >> 8) : 0);
            gfx::grid_glyph_scaled(c, baseX + off, baseY + fish_wave_px(f, i, len), ch,
                                   fish_char_color(f, i, len), 255, FISH_SCALE);
            cursor += (glyph_advance(ch) * FISH_SCALE) >> 8;
        }
    }
}

void Tank::render_cartoon_plants(gfx::Canvas &c) {
    constexpr int MARGIN = 7;  // 与 tools/build_cartoon.py 的画布留白一致
    const int groundY = gfx::H - 4;  // 水草根部贴近画面底部，下部会被薄底沙盖住
    const uint16_t seed = sandSeed_ ? sandSeed_ : 1;

    // 按 x 从左到右排序，按间距抽稀避免过挤
    int order[10];
    const int n = plant_n_ < 10 ? plant_n_ : 10;
    for (int i = 0; i < n; i++) order[i] = i;
    for (int i = 1; i < n; i++) {
        const int v = order[i];
        int j = i - 1;
        while (j >= 0 && plants_[order[j]].x > plants_[v].x) {
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = v;
    }

    auto drawPlant = [&](int px, int k, const Plant *pl) {
        // 水草1~4 依次轮种，随机起点让换景后的搭配不同
        const uint8_t id = (uint8_t)(cartoon::SPR_PLANT1 + ((k + (int)(seed & 3)) & 3));
        const cartoon::Sprite &sp = cartoon::sprite(id);
        const float rate = 0.30f + 0.04f * (float)(k & 3);
        const float ph = t_ * rate + (float)k * 0.23f + (pl ? pl->phase * 0.12f : 0.0f);
        const int frame = (int)floorf(ph * (float)sp.nframes) % sp.nframes;
        const bool flip = ((k * 7 + seed) & 1) != 0;
        const int cy = groundY - (int)sp.h / 2 + MARGIN;
        cartoon::draw(c, id, frame, px, cy, flip, 240);
    };

    int lastX = -1000;
    int drawn = 0;
    for (int k = 0; k < n && drawn < 5; k++) {
        const int i = order[k];
        const Plant &pl = plants_[i];
        int px = lroundf(pl.x * CELL_W);
        if (px < 28) px = 28;
        if (px > gfx::W - 28) px = gfx::W - 28;
        if (px - lastX < 42) continue;
        lastX = px;
        drawPlant(px, drawn, &pl);
        drawn++;
    }

    // 最右侧补一棵，避免右下角空荡
    const int rightX = gfx::W - 28;
    if (lastX < rightX - 36 && drawn < 6) drawPlant(rightX, drawn, nullptr);
}

float Tank::cartoon_sand_y(float x) const {
    const float baseY = (float)(gfx::H - 17);
    const int seed = sandSeed_ ? sandSeed_ : 1;
    const float ph1 = (seed % 97) * 0.13f;
    const float ph2 = (seed % 53) * 0.21f;
    const float t = x / (float)(gfx::W - 1);
    return baseY + sinf(t * 11.0f + 1.3f + ph1) * 2.0f + sinf(t * 27.0f + ph2) * 0.9f;
}

void Tank::render_cartoon_sand(gfx::Canvas &c) {
    // ASCII 字符画风格的薄底沙：波浪沙面 + 三停渐变 + 小石子，但更薄、颜色为 RGB(218,147,103)
    const int x0 = 0;
    const int x1 = gfx::W - 1;
    const int baseY = gfx::H - 17;
    const int bottom = gfx::H;
    const int seed = sandSeed_ ? sandSeed_ : 1;

    float topY[gfx::W + 4];
    for (int x = x0; x <= x1; x++) topY[x - x0] = cartoon_sand_y((float)x);

    // 三停渐变填充沙面：顶部 RGB(218,147,103) → 中部 RGB(202,131,91) → 底部深沙 RGB(140,92,66)
    const float yTop = baseY - 4.0f;    // 覆盖波峰
    const float yStart = baseY + 2.0f;  // 沙面顶部先平铺目标色，再向下渐变
    const float yEnd = (float)bottom;
    for (int y = (int)yTop; y < bottom; y++) {
        float tt = ((float)y - yStart) / (yEnd - yStart);
        if (tt < 0) tt = 0;
        int r, g, b, a;
        if (tt < 0.55f) {
            const float k = tt / 0.55f;
            r = (int)(218 + (202 - 218) * k);
            g = (int)(147 + (131 - 147) * k);
            b = (int)(103 + (91 - 103) * k);
            a = (int)(255 + (238 - 255) * k);
        } else {
            const float k = (tt - 0.55f) / 0.45f;
            r = (int)(202 + (140 - 202) * k);
            g = (int)(131 + (92 - 131) * k);
            b = (int)(91 + (66 - 91) * k);
            a = (int)(238 + (176 - 238) * k);
        }
        uint16_t col = gfx::rgb((r << 16) | (g << 8) | b);
        for (int x = x0; x <= x1; x++)
            if (y + 0.5f >= topY[x - x0]) gfx::blend_px(c, x, y, col, (uint8_t)a);
    }

    // 石子
    for (int i = 0; i < 5; i++) {
        auto fr = [](float v) { return v - floorf(v); };
        const float r1 = fr(sinf(seed * 12.9898f + i * 78.233f) * 43758.5453f);
        const float r2 = fr(sinf(seed * 39.3467f + i * 11.135f) * 24634.6345f);
        const float tx = 0.12f + r1 * 0.78f;
        const float ty = 0.42f + r2 * 0.44f;
        const int px = (int)(x0 + (x1 - x0) * tx);
        const int py = (int)(baseY + (bottom - baseY) * ty);
        gfx::fill_ellipse_alpha(c, px, py, 3, 2, gfx::rgb(0xb27c58), 150);
    }
}

void Tank::render_cartoon_pellets(gfx::Canvas &c) {
    constexpr int R2 = 5;  // 5px 直径实心圆
    for (int i = 0; i < pellet_n_; i++) {
        const Pellet &p = pellets_[i];
        if (p.age > 42.0f && ((int)(t_ * 4.0f) % 2 == 0)) continue;
        const int cx = PAD_X + lroundf(p.x * CELL_W) + CELL_W / 2;
        int cy = PAD_Y + lroundf(p.y * CELL_H) + CELL_H / 2;
        if (p.settled) cy = lroundf(cartoon_sand_y((float)cx)) - 2;  // 落在薄底沙表面
        for (int dy = -2; dy <= 2; dy++) {
            for (int dx = -2; dx <= 2; dx++) {
                if (dx * dx + dy * dy > R2) continue;
                gfx::blend_px(c, cx + dx, cy + dy + 1, gfx::rgb(0x3a2410), 110);
            }
        }
        for (int dy = -2; dy <= 2; dy++) {
            for (int dx = -2; dx <= 2; dx++) {
                if (dx * dx + dy * dy > R2) continue;
                gfx::blend_px(c, cx + dx, cy + dy, C_PELLET, 255);
            }
        }
        gfx::blend_px(c, cx - 1, cy - 1, gfx::rgb(0xffe8b8), 220);
    }
}

void Tank::render_cartoon_creatures(gfx::Canvas &c) {
    // 鱼
    for (int fi = 0; fi < fish_n_; fi++) {
        const Fish &f = fish_[fi];
        const uint8_t id = kCartoonSprite[f.species < SP_COUNT ? f.species : 0];
        const cartoon::Sprite &sp = cartoon::sprite(id);
        const int cx = PAD_X + lroundf((f.x + f.span * 0.5f) * CELL_W);
        const int cy = PAD_Y + lroundf(f.y * CELL_H) + CELL_H / 2;
        float rate = 1.25f;
        if (f.mode == MODE_IDLE) rate = 0.75f;
        else if (f.mode == MODE_BURST) rate = 1.8f;
        else if (f.mode == MODE_SLEEP) rate = 0.4f;
        if (id == cartoon::SPR_JELLY) rate = 0.84f;
        else if (id == cartoon::SPR_SEAHORSE) rate = 0.6f;
        else if (id == cartoon::SPR_MANTA) rate = 0.9f;
        const float ph = t_ * rate + f.seed * 1.37f;
        const int frame = (int)floorf(ph * (float)sp.nframes) % sp.nframes;
        const float bobA = (id == cartoon::SPR_JELLY || id == cartoon::SPR_SEAHORSE) ? 2.4f : 1.1f;
        const int bob = lroundf(sinf(t_ * 1.8f + f.seed * 2.3f) * bobA);
        int shade = 256;
        const uint8_t tier = hunger_tier(f);
        if (tier >= 1) shade -= (int)tier * 30;
        if (f.mode == MODE_SLEEP) shade = shade * 205 >> 8;
        cartoon::draw(c, id, frame, cx, cy + bob, f.dir < 0, shade);
    }

    // 螃蟹
    {
        const Crab &crab = crab_;
        const bool asleep = crab.mode == CRAB_SLEEP && crab.pinch <= 0;
        const int cx = PAD_X + lroundf((crab.x + CRAB_W * 0.5f) * CELL_W);
        float rate = asleep ? 0.22f : 1.5f;
        if (crab.pinch > 0) rate = 2.8f;
        const float ph = t_ * rate + 0.37f;
        const cartoon::Sprite &sp = cartoon::sprite(cartoon::SPR_CRAB);
        const int frame = (int)floorf(ph * (float)sp.nframes) % sp.nframes;
        const int groundY = lroundf(cartoon_sand_y((float)cx)) + 1;  // 蟹脚落在薄底沙表面
        const int cy = groundY - (int)sp.h / 2 + 7 - lroundf(crab.air * CELL_H);
        cartoon::draw(c, cartoon::SPR_CRAB, frame, cx, cy, false, asleep ? 185 : 256);
    }
}

void Tank::render(gfx::Canvas &c) {
    render_backdrop(c);
    compose();
    if (cartoon_) {
        render_cartoon_plants(c);
        render_cartoon_sand(c);
        render_grid(c);
        render_cartoon_pellets(c);
        render_cartoon_creatures(c);
    } else {
        render_plants(c);
        render_sand(c);
        render_glow(c);
        render_grid(c);
    }
}

}  // namespace tank
