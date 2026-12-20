#pragma once
// 字符网格鱼缸引擎：行为模型移植自
// https://github.com/PanXingcheng01/cyber-aquarium （app/renderer/app.js + fish-data.js），
// 适配到 240x240 屏：24x18 格，每格 9x12 像素，四周留 12px。
#include <stdint.h>

#include "gfx.h"

namespace tank {

constexpr int COLS = 24, ROWS = 18;
constexpr int CELL_W = 9, CELL_H = 12;
constexpr int PAD_X = 12, PAD_Y = 12;
constexpr int WATER_TOP = 0;   // 水体从画面最顶端开始，无水面线
constexpr int SURFACE_ROW = WATER_TOP;
constexpr int WATER_BOTTOM = 15;
constexpr int SEABED_ROW = 16;

// 扩展字形码（与 font_gen.c 的 GRID_FONT 对应）
constexpr uint8_t CH_DOT = 128;     // ·
constexpr uint8_t CH_DEG = 129;     // °
constexpr uint8_t CH_HEART = 130;   // ♥
constexpr uint8_t CH_ELLIP = 131;   // …
constexpr uint8_t CH_TIMES = 132;   // ×

enum Species : uint8_t {
    SP_GREEN = 0, SP_DART, SP_PUFF, SP_EMPEROR, SP_VIOLET, SP_SNAPPER,
    SP_WRASSE, SP_GLIDER, SP_INDIGO, SP_LILAC, SP_TETRA, SP_MINNOW,
    SP_JELLY, SP_ANGEL, SP_LANTERN, SP_BUTTERFLY, SP_SEAHORSE, SP_COUNT
};
enum Paint : uint8_t { PAINT_CLOWN = 0, PAINT_DUO, PAINT_RAINBOW, PAINT_MONO };
enum FishMode : uint8_t { MODE_CRUISE = 0, MODE_IDLE, MODE_BURST, MODE_SLEEP };

const char *species_key(uint8_t sp);       // 参考 ASCII-Aquarium 的鱼形 + 扩展品种
int species_from_key(const char *s);
const char *paint_key(uint8_t p);          // "clown" / "duo" / "rainbow" / "mono"
int paint_from_key(const char *s);

struct Events {
    uint16_t bubble_pop = 0;  // 气泡在水面破掉
    uint16_t splash = 0;      // 鱼食落水 / 搅动水面
    uint16_t nibble = 0;      // 鱼吃食
    uint16_t whoosh = 0;      // 鱼加速窜动 / 冲向鱼食 / 受惊
    uint16_t scare = 0;       // 被戳惊走
    uint16_t pinch = 0;       // 螃蟹夹人
    uint16_t stir = 0;        // 水流被搅动（倾斜切页等）
    uint16_t heart = 0;       // 摸鱼冒爱心
};

// 存档：只保留身份与状态，不保存位置/情绪等临时量
struct FishSave {
    uint8_t id;
    uint8_t species;
    uint8_t body_id;
    uint8_t paint;
    uint8_t hue;
    uint16_t color;
    uint16_t accent;
    float greed;
    float satiety;
    bool rest;
};

struct PlantSave {
    float x;
    float amp;
    float rate;
    uint8_t h;
    uint8_t tone;
    bool bud;
};

struct TankSave {
    FishSave fish[8];
    int fish_count = 0;
    PlantSave plants[10];
    int plant_count = 0;
    uint16_t sand_seed = 0;
    float avg_satiety = 0;
};

class Tank {
public:
    // 初始化：save 里若有鱼则恢复（satiety 按 offline_starve 扣减），否则生成默认 1 小丑 + 2 随机鱼
    void begin(uint32_t now_ms, const TankSave *save = nullptr, float offline_starve = 0.0f);
    void snapshot(TankSave &out) const;

    void step(float dt);
    void render(gfx::Canvas &c);
    Events consume_events();

    // 画面风格：false = ASCII 字符画，true = 卡通精灵（assets/cartoon）
    void set_cartoon(bool on) { cartoon_ = on; }
    bool cartoon() const { return cartoon_; }

    // ---------------------------------------------------------------- 输入（逻辑像素）
    bool feed_at_px(int x, int y);   // 双击：在该点撒 1~3 颗食；点不在水里则落到水面中间
    void feed_handful();             // 撒一把（12 颗）
    // 单击：0 无 / 1 夹了螃蟹 / 2 吓了鱼
    int click_at_px(int x, int y);
    void cursor_px(int x, int y, bool down, bool moved);
    void clear_cursor();

    // 管理（网页 / 按键）
    static constexpr int MAX_FISH = 8;
    bool add_fish(int species = -1, float satiety = -1);
    int add_fish_many(int species, int count);  // 返回实际加入条数
    int release_fish(int species, int count);   // species<0 优先放生非红鲷；至少保留 1 条；返回实际放生条数
    bool remove_fish();
    void clear_water();
    void rescape();
    void stir(float power = 1.0f);   // 倾斜切页：搅一把水
    void starve(float amount);       // 离线饥饿：所有鱼饱食度扣减

    int fish_count() const { return fish_n_; }
    float sat_avg() const;
    float sat_low() const;
    uint8_t fish_species(int i) const { return i >= 0 && i < fish_n_ ? fish_[i].species : 0; }
    const char *fish_name(int i) const;  // 当前画面风格下的品种中文名
    uint8_t fish_paint(int i) const { (void)i; return 0; }
    float fish_satiety(int i) const { return i >= 0 && i < fish_n_ ? fish_[i].satiety : 0; }
    // 给状态页/串口用：这条鱼此刻是什么颜色（身份色，不含饥饿灰）
    uint16_t fish_color(int i, int char_idx) const;

    static int px_to_col(int x) { return (x - PAD_X) / CELL_W; }
    static int px_to_row(int y) { return (y - PAD_Y) / CELL_H; }
    static bool in_water_cell(int c, int r) {
        return c >= 0 && c < COLS && r >= WATER_TOP && r <= WATER_BOTTOM;
    }

private:
    // ---------------------------------------------------------------- 数据
    struct SpeciesDef {
        const char *key;
        const char *glyph;  // 朝右的 ASCII 鱼形
        uint16_t color;
        float base, greed;
        uint8_t arch;       // 行为原型：0 亲人 / 1 胆小 / 2 绕圈 / 3 温吞
        float glow = 1.0f;  // 光晕倍率（>1.2 视为发光品种，会呼吸脉动）
        uint16_t accent = 0; // 第二色（鳍/条纹点缀，0 不用）
    };

    struct Fish {
        uint8_t id = 0, species = 0, body_id = 0;
        uint8_t body[10] = {0};
        uint8_t body_len = 0;
        float span = 1.0f;  // 视觉宽度（格）
        uint16_t color = 0;
        float depthK = 1.0f;
        float base = 1, greed = 1;
        float satiety = 72, fullT = 0;
        int32_t want = -1;
        bool want_yes = false;
        float orbit = 0;
        float x = 10, y = 8, targetY = 8, vy = 0;
        int dir = 1;
        float think = 1, seed = 0;
        float scare = 0, glowT = 0, trail = 0;
        uint8_t emote = 0;
        float emoteT = 3, emoteLife = 0;
        float petT = 0, petHeart = 0, petCool = 0;
        float exciteT = 0, exciteMax = 4.5f;
        bool falling = false;
        float dropY = 6, dropVy = 8;
        int scatterDir = 1;
        float scatterX = 0, scatterY = 0;
        bool hasScatter = false;
        float outT = 0;
        bool returning = false;
        float bite = 0, bumpT = 0, bumpCool = 0;
        int bumpDir = 0;
        uint8_t mode = MODE_CRUISE;
        float modeT = 3, sleepY = 8;
        bool rest = false;
        bool chasing = false;
    };

    struct Pellet {
        int32_t id;
        float x, y, vy, sway, age;
        bool settled;
    };
    struct Bubble {
        float x, y, v, ph;
    };
    struct Dust {
        float x, y, drift, bob, speed;
    };
    struct Plant {
        float x, h, phase, push, flowY, amp, rate;
        uint8_t tone;
        bool bud;
        float waveAmp = 0, waveT = 0, waveLife = 0;
    };
    struct SandPuff {
        float x, y, vx, age;
    };
    struct Heart {
        float x, y, vy, sway, age, life;
    };
    struct CrabGlyph {
        int8_t c, r;
        uint8_t ch;
        uint16_t color;
    };
    static constexpr uint8_t CRAB_SLEEP = 0, CRAB_WANDER = 1, CRAB_CHASE = 2, CRAB_FLEE = 3,
                             CRAB_DODGE = 4;
    struct Crab {
        float x = 8, y = SEABED_ROW - 2, yTarget = SEABED_ROW - 2, rowT = 25;
        int dir = 1;
        uint8_t mode = CRAB_WANDER;
        float modeT = 2.5f, pinch = 0, pinchFrom = 0, walk = 0, speed = 0, stride = 0;
        float puffs = 1, dodgeDir = 0, exciteT = 0, air = 0;
        bool escapeRow = false;
    };

    // ---------------------------------------------------------------- 状态
    uint32_t rng_ = 1;
    float t_ = 0;
    float freshT_ = 0, surfaceKick_ = 0, pearlT_ = 0, pearlAcc_ = 0;
    float surfaceCenter_ = COLS / 2;
    float surfaceTilt_ = 0, surfaceHeave_ = 0;
    float waterVx_ = 0, waterVy_ = 0;
    bool cursorInside_ = false;
    float cursorX_ = -1, cursorY_ = -1, cursorStamp_ = -100;
    int petFish_ = -1;
    float petTime_ = 0;
    uint16_t sandSeed_ = 1;
    int32_t pelletSeq_ = 0;

    Fish fish_[8];
    int fish_n_ = 0;
    Pellet pellets_[16];
    int pellet_n_ = 0;
    Bubble bubbles_[20];
    int bubble_n_ = 0;
    Dust dust_[10];
    Plant plants_[10];
    int plant_n_ = 0;
    SandPuff puffs_[18];
    int puff_n_ = 0;
    Heart hearts_[8];
    int heart_n_ = 0;
    Crab crab_;

    // 网格缓冲
    uint8_t bufCh_[COLS * ROWS];
    uint16_t bufCo_[COLS * ROWS];
    uint8_t bufOutline_[COLS * ROWS];

    CrabGlyph crabGlyphs_[20];
    int crabGlyph_n_ = 0;

    Events ev_;
    bool cartoon_ = false;

    // ---------------------------------------------------------------- 工具
    uint32_t rng_next();
    float rnd(float lo, float hi);
    int rnd_int(int n) { return (int)(rng_next() % (uint32_t)n); }
    static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
    static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
    float fish_y_bottom() const { return cartoon_ ? 16.0f : WATER_BOTTOM - 0.2f; }
    float pellet_rest_y() const { return cartoon_ ? 16.9f : SEABED_ROW - 0.35f; }
    float cartoon_sand_y(float x) const;

    const SpeciesDef &species_def(uint8_t sp) const;
    static uint8_t archetype(uint8_t sp);

    // 存档/初始化
    bool add_fish_internal(const FishSave *profile, uint8_t species, float *init_sat);
    void seed_plants();
    void seed_dust();
    void init_crab();
    void pour_all();

    // 模拟
    void step_pellets(float dt);
    void step_fish(Fish &f, float dt);
    bool step_cursor_pull(Fish &f, float dt);
    void step_bumps(float dt);
    void step_petting(float dt);
    void step_hearts(float dt);
    void step_bubbles(float dt);
    void step_dust(float dt);
    void step_pearls(float dt);
    void step_plants(float dt);
    void step_water(float dt);
    void step_crab(float dt);
    void step_puffs(float dt);
    void pick_crab_mode(uint8_t &mode, float &modeT);
    void yield_to_fish(float dt, float cx);
    bool teasing_crab() const;

    uint8_t pick_mode(const Fish &f);
    static uint8_t mirror_code(uint8_t ch);
    static float mouth_of(const Fish &f) {
        return f.dir > 0 ? f.x + f.span - 0.5f : f.x + 0.5f;
    }
    uint8_t hunger_tier(const Fish &f) const;
    static uint8_t sat_tier(float sat);
    bool wants_pellet(Fish &f, const Pellet &p);
    int nearest_pellet(Fish &f);  // 返回 pellets_ 下标，-1 无
    void eat(Fish &f, int pelletIdx);
    int fish_at_cell(float cx, float cy) const;  // 返回鱼下标，-1 无
    void scare_fish(Fish &f);
    bool crab_at_cell(float cx, float cy) const;
    void pinch_crab(float cellC);
    bool feed_cell(float c, float r);
    void spawn_pellet(float x, float y);
    void spawn_bubble(float x, float y, float up = 1);
    void spawn_heart(const Fish &f);
    void clamp_fish(Fish &f);
    void wrap_fish(Fish &f);

    // ---------------------------------------------------------------- 绘制
    void compose();
    static uint8_t draw_char(const Fish &f, int i);
    static int glyph_advance(uint8_t ch);
    float fish_span_px(const Fish &f) const;
    void draw_dust();
    void draw_crab();
    void render_plants(gfx::Canvas &c);
    void render_backdrop(gfx::Canvas &c);
    void render_sand(gfx::Canvas &c);
    void render_glow(gfx::Canvas &c);
    void render_grid(gfx::Canvas &c);
    void render_cartoon_plants(gfx::Canvas &c);
    void render_cartoon_sand(gfx::Canvas &c);
    void render_cartoon_pellets(gfx::Canvas &c);
    void render_cartoon_creatures(gfx::Canvas &c);

    void put(float c, float r, uint8_t ch, uint16_t color, bool outline = true);
    int fish_wave_px(const Fish &f, int i, int len) const;
    uint16_t fish_look_color(const Fish &f, int i, int len) const;
    uint16_t fish_char_color(const Fish &f, int i, int len) const;
};

}  // namespace tank
