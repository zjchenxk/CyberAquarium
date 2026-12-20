#!/usr/bin/env python3
"""生成字库：src/core/font_gen.h / font_gen.c

两类字体：
1. 字符网格字体 GRID_FONT[256][12]：9x12 等宽格子，ASCII 32..126 + 扩展码
   128 '·' 129 '°' 130 '♥' 131 '…' 132 '×'。用于鱼缸字符画。
2. 位图 UI 字体：微软雅黑粗体（中文 + ASCII，16/24px）、Consolas Bold
   （标题 24px、大号数字 56px）。每个字形记录 ink 位图与偏移。

Windows 自带字体路径：
  C:/Windows/Fonts/msyhbd.ttc  C:/Windows/Fonts/consolab.ttf
"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_H = os.path.join(ROOT, "src", "core", "font_gen.h")
OUT_C = os.path.join(ROOT, "src", "core", "font_gen.c")

MSYH = "C:/Windows/Fonts/msyhbd.ttc"
CONSOLA = "C:/Windows/Fonts/consolab.ttf"
CONSOLA_REG = "C:/Windows/Fonts/consola.ttf"

# 屏幕 UI 文案用到的全部汉字/符号（全部 UI 字体会包含这些与 ASCII）
CJK = (
    "晴多云阴雾雨雪雷阵小冰雹"
    "体感湿度风速城市更新于未联网请用手机连接热点配密码"
    "一二三四五六日星期年月日时分秒"
    "充电中电池供电外接电源电压剩余音量亮度声音开关正常"
    "鱼缸画面翻转上下左右镜像旋转"
    "已投喂完成打开关闭切换"
    "数据等待获取当前无信号"
    "上午下午良好状态连接成功失败"
    "系统信息固件内存空闲信号强度"
    "双击倾斜长按按键提醒温"
    "：，。！？、（）【】·℃°±→←↑↓—…×"
    "钟页置与候检测到投喂换络对同步等待失败"
    "站点信号强度剩余秒"
    "自动后间在其气新加入满移除条"
    # 32 个可选城市
    "北京上海广州深圳成都杭州武汉西安南京重庆天津苏州郑州长沙青岛"
    "沈阳大连厦门福州昆明济南合肥哈尔滨长春石家庄太原南昌贵阳南宁"
    "兰州乌鲁木齐拉萨海口"
    # 状态页：平均饱食度 + 各品种中文名 + 空缸提示
    "平均饱食里还没有"
    "绿宝石蓝飞镖粉河豚皇帝紫罗兰红鲷橙隆头青滑翔靛丁香霓虹灯黄金鲦"
    "发光水母热带神仙灯笼蝴蝶海马"
    "斑使魔鬼丑"
    # 网络页：IP 地址、配网模式
    "地址模式"
    # 提示/浮层补字：换景完成、画面风格 · 卡通精灵 / ASCII 字符画、请先配网
    "景格卡精灵先通字符"
)
EXTRA_ASCII = "".join(chr(c) for c in range(0x20, 0x7F))

# ---------------------------------------------------------------- 网格字体

GRID_W, GRID_H = 9, 12


def _heart_mask():
    mask = [0] * GRID_H
    for y in range(GRID_H):
        for x in range(GRID_W):
            cx1, cy, cx2 = 2.35, 3.4, 6.65
            r = 2.75
            inside = ((x - cx1) ** 2 + (y - cy) ** 2 <= r * r and x < 4.5) or (
                (x - cx2) ** 2 + (y - cy) ** 2 <= r * r and x >= 4.5
            )
            # 下半部三角形收尖
            if not inside and 2.0 <= y <= 11:
                half = max(0.0, (11.3 - y) * 0.62)
                if abs(x - 4.5) <= half and y >= 3.0:
                    inside = True
            if inside:
                mask[y] |= 1 << x
    return mask


# 鱼身用到的几个符号手绘成更宽、更细的 1px 笔画（填满 9px 格，鱼形更连贯）
CUSTOM_GLYPHS = {
    ">": [
        ".........",
        "..#......",
        "...#.....",
        "....#....",
        ".....#...",
        "......#..",
        ".....#...",
        "....#....",
        "...#.....",
        "..#......",
        ".........",
        ".........",
    ],
    "<": [
        ".........",
        "......#..",
        ".....#...",
        "....#....",
        "...#.....",
        "..#......",
        "...#.....",
        "....#....",
        ".....#...",
        "......#..",
        ".........",
        ".........",
    ],
    "o": [
        ".........",
        ".........",
        ".........",
        "..###....",
        ".#...#...",
        ".#...#...",
        ".#...#...",
        "..###....",
        ".........",
        ".........",
        ".........",
        ".........",
    ],
    "(": [
        ".......#.",
        "......#..",
        ".....#...",
        "...#.....",
        "..#......",
        "..#......",
        "..#......",
        "..#......",
        "...#.....",
        ".....#...",
        "......#..",
        ".......#.",
    ],
    ")": [
        ".#.......",
        "..#......",
        "...#.....",
        ".....#...",
        "......#..",
        "......#..",
        "......#..",
        "......#..",
        ".....#...",
        "...#.....",
        "..#......",
        ".#.......",
    ],
}


def _mask_from_rows(rows):
    mask = [0] * GRID_H
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch == "#":
                mask[y] |= 1 << x
    return mask


def build_grid_font():
    # Consolas 常规体 + 较高阈值：笔画保持 1px 细线，鱼身更清爽易辨认
    font = ImageFont.truetype(CONSOLA_REG, 13)
    table = [[0] * GRID_H for _ in range(256)]
    empty = Image.new("L", (GRID_W, GRID_H), 0)

    def render(code, ch=None):
        img = Image.new("L", (GRID_W, GRID_H), 0)
        if ch is not None:
            d = ImageDraw.Draw(img)
            d.text((0, 1), ch, font=font, fill=255, anchor="la")
        else:
            img = empty.copy()
        mask = [0] * GRID_H
        px = img.load()
        for y in range(GRID_H):
            row = 0
            for x in range(GRID_W):
                if px[x, y] >= 120:
                    row |= 1 << x
            mask[y] = row
        table[code] = mask

    # ASCII：1px 垂直居中于 12 行内
    for code in range(0x20, 0x7F):
        render(code, chr(code))
    # 扩展符号：借用同一字体里已有的字符
    render(128, "·")
    render(129, "°")
    table[130] = _heart_mask()
    render(131, "…")
    render(132, "×")
    # 空格强制全空
    table[0x20] = [0] * GRID_H
    # 下划线在 12 行内放不下，手绘在底部
    table[ord("_")] = [0] * 10 + [0b011111110, 0]
    for ch, rows in CUSTOM_GLYPHS.items():
        table[ord(ch)] = _mask_from_rows(rows)
    return table


# ---------------------------------------------------------------- 位图字体


class BmpBuilder:
    def __init__(self, ttf, size, ascent, descent, chars, name):
        self.font = ImageFont.truetype(ttf, size)
        self.ascent = ascent
        self.descent = descent
        self.line_h = ascent + descent
        self.chars = []
        seen = set()
        for ch in chars:
            cp = ord(ch)
            if cp in seen:
                continue
            seen.add(cp)
            self.chars.append(ch)
        self.chars.sort(key=ord)
        self.name = name

    def build(self):
        glyphs = []
        blob = bytearray()
        line_canvas_h = self.ascent + self.descent
        for ch in self.chars:
            cp = ord(ch)
            adv = max(1, int(round(self.font.getlength(ch))))
            if ch == " ":
                glyphs.append((cp, len(blob), 0, 0, adv, 0, 0))
                continue
            w_img = max(adv + 8, 8)
            img = Image.new("L", (w_img, line_canvas_h + 2), 0)
            d = ImageDraw.Draw(img)
            d.text((0, self.ascent), ch, font=self.font, fill=255, anchor="ls")
            bbox = img.getbbox()
            if bbox is None:
                glyphs.append((cp, len(blob), 0, 0, adv, 0, 0))
                continue
            x0, y0, x1, y1 = bbox
            w, h = x1 - x0, y1 - y0
            img = img.crop((x0, y0, x1, y1))
            row_bytes = (w + 7) // 8
            px = img.load()
            for y in range(h):
                for bx in range(row_bytes):
                    byte = 0
                    for bit in range(8):
                        x = bx * 8 + bit
                        if x < w and px[x, y] >= 120:
                            byte |= 0x80 >> bit
                    blob.append(byte)
            glyphs.append((cp, 0, w, h, adv, x0, y0))
        # 回填 offset（在 append 时 blob 长度会变化，需记录起点）
        # 重新按顺序计算
        result = []
        off = 0
        for i, (cp, _, w, h, adv, ox, oy) in enumerate(glyphs):
            result.append((cp, off, w, h, adv, ox, oy))
            off += ((w + 7) // 8) * h
        assert off == len(blob), (off, len(blob), self.name)
        return result, blob, self.line_h

    def height(self):
        return self.line_h


def emit_font(name, builder, out):
    glyphs, blob, line_h = builder.build()
    out.append("static const BmpGlyph %s_glyphs[] = {" % name)
    for (cp, off, w, h, adv, ox, oy) in glyphs:
        out.append(
            "  {0x%X, %d, %d, %d, %d, %d, %d, 0}," % (cp, off, w, h, adv, ox, oy)
        )
    out.append("};")
    out.append("static const uint8_t %s_bits[] = {" % name)
    for i in range(0, len(blob), 20):
        out.append("  " + ",".join(str(b) for b in blob[i : i + 20]) + ",")
    if not blob:
        out.append("  0,")
    out.append("};")
    out.append(
        "const BmpFont %s = { %s_glyphs, %d, %s_bits, %d, %d };"
        % (name, name, len(glyphs), name, line_h, builder.ascent)
    )
    out.append("")
    return len(glyphs), len(blob)


def main():
    grid = build_grid_font()

    ui_chars = EXTRA_ASCII + CJK
    ui16 = BmpBuilder(MSYH, 16, 15, 4, ui_chars, "FONT_UI")
    ui24 = BmpBuilder(MSYH, 24, 22, 6, ui_chars, "FONT_UI_L")
    title = BmpBuilder(CONSOLA, 24, 21, 5, "".join(chr(c) for c in range(0x21, 0x7F)), "FONT_TITLE")
    big = BmpBuilder(CONSOLA, 56, 46, 12, "0123456789:%°C.-+ ", "FONT_BIG")

    header = """// 自动生成，勿手改。生成脚本：tools/gen_font.py
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BmpGlyph {
    uint32_t cp;      // Unicode 码点
    uint16_t offset;  // bits 内字节偏移
    uint8_t w, h;     // ink 位图尺寸
    uint8_t adv;      // 前进宽度
    int8_t ox, oy;    // 相对 (x, y=行顶) 的偏移
    uint8_t flags;
} BmpGlyph;

typedef struct BmpFont {
    const BmpGlyph *glyphs;  // 按 cp 升序
    uint16_t count;
    const uint8_t *bits;     // 每行 (w+7)/8 字节，MSB 在左
    uint8_t line_h;
    uint8_t ascent;
} BmpFont;

// 9x12 字符网格：bit x (0..8) = 从左数第 x 列
extern const uint16_t GRID_FONT[256][12];

extern const BmpFont FONT_UI;     // 微软雅黑粗体 16px
extern const BmpFont FONT_UI_L;   // 微软雅黑粗体 24px
extern const BmpFont FONT_TITLE;  // Consolas Bold 24px
extern const BmpFont FONT_BIG;    // Consolas Bold 56px（数字/符号）

#ifdef __cplusplus
}
#endif
"""
    out = ['// 自动生成，勿手改。生成脚本：tools/gen_font.py', '#include "font_gen.h"', ""]
    out.append("const uint16_t GRID_FONT[256][12] = {")
    for code in range(256):
        out.append("  {" + ",".join("0x%03X" % m for m in grid[code]) + "},")
    out.append("};")
    out.append("")
    stats = {}
    stats["FONT_UI"] = emit_font("FONT_UI", ui16, out)
    stats["FONT_UI_L"] = emit_font("FONT_UI_L", ui24, out)
    stats["FONT_TITLE"] = emit_font("FONT_TITLE", title, out)
    stats["FONT_BIG"] = emit_font("FONT_BIG", big, out)

    # 网格字体预览图（方便检查字形）
    prev = Image.new("RGB", (9 * 16, 12 * 16 * 2), (4, 14, 18))
    pp = prev.load()
    for r in range(2):
        for i in range(128):
            code = r * 128 + i
            for y in range(12):
                m = grid[code][y]
                for x in range(9):
                    if m & (1 << x):
                        gx = (i % 16) * 9 + x
                        gy = (r * 16 + i // 16) * 12 + y
                        pp[gx, gy] = (190, 250, 255)
    os.makedirs(os.path.join(ROOT, "build"), exist_ok=True)
    prev.resize((prev.width * 2, prev.height * 2), Image.NEAREST).save(
        os.path.join(ROOT, "build", "grid_font.png")
    )

    with open(OUT_H, "w", encoding="utf-8", newline="\n") as f:
        f.write(header)
    with open(OUT_C, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    print("wrote", OUT_H, OUT_C)
    for k, (n, b) in stats.items():
        print("  %-10s glyphs=%d bytes=%d" % (k, n, b))


if __name__ == "__main__":
    main()
