"""生成卡通天气图标精灵：64x64 透明底 PNG 风格，32 色 + 3bit alpha 打包进固件。

  python tools/gen_weather_icons.py            # 生成 src/core/weather_icons_assets.cpp + 预览
  python tools/gen_weather_icons.py --preview  # 只生成预览 build/weather_icons_preview.png
"""
import math
import os
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_CPP = os.path.join(ROOT, "src", "core", "weather_icons_assets.cpp")
OUT_PREVIEW = os.path.join(ROOT, "build", "weather_icons_preview.png")

S = 4          # 超采样倍数
N = 64         # 图标边长（像素）
WS = N * S
NCOLORS = 32

# 顺序须与 weather_icons.h 中 Id 枚举一致
ENUM_ORDER = ["SUN", "MOON", "PARTLY_DAY", "PARTLY_NIGHT", "CLOUD", "FOG", "RAIN", "SNOW",
              "THUNDER"]


# ---------------------------------------------------------------- 绘制基础

def sc(v):
    return int(round(v * S))


def new_mask():
    return Image.new("L", (WS, WS), 0)


def canvas():
    return Image.new("RGBA", (WS, WS), (0, 0, 0, 0))


def m_ellipse(m, cx, cy, rx, ry=None):
    if ry is None:
        ry = rx
    ImageDraw.Draw(m).ellipse([sc(cx - rx), sc(cy - ry), sc(cx + rx), sc(cy + ry)], fill=255)


def m_rrect(m, x0, y0, x1, y1, r):
    ImageDraw.Draw(m).rounded_rectangle([sc(x0), sc(y0), sc(x1), sc(y1)], radius=sc(r), fill=255)


def m_poly(m, pts):
    ImageDraw.Draw(m).polygon([(sc(x), sc(y)) for x, y in pts], fill=255)


def m_line(m, x0, y0, x1, y1, w):
    d = ImageDraw.Draw(m)
    d.line([(sc(x0), sc(y0)), (sc(x1), sc(y1))], fill=255, width=max(1, sc(w)))
    r = w * 0.5
    m_ellipse(m, x0, y0, r)
    m_ellipse(m, x1, y1, r)


def stop_color(stops, t):
    if t <= stops[0][0]:
        return stops[0][1]
    for i in range(1, len(stops)):
        t0, c0 = stops[i - 1]
        t1, c1 = stops[i]
        if t <= t1:
            k = (t - t0) / (t1 - t0) if t1 > t0 else 0.0
            return tuple(int(round(c0[j] + (c1[j] - c0[j]) * k)) for j in range(3))
    return stops[-1][1]


def paint_fn(cv, mask, fn, alpha=255, blur=0.0):
    if blur > 0:
        mask = mask.filter(ImageFilter.GaussianBlur(sc(blur)))
    bbox = mask.getbbox()
    if not bbox:
        return
    x0, y0, x1, y1 = bbox
    mp = mask.load()
    layer = Image.new("RGBA", (WS, WS), (0, 0, 0, 0))
    lp = layer.load()
    inv = 1.0 / S
    for y in range(y0, y1):
        fy = (y + 0.5) * inv
        for x in range(x0, x1):
            a = mp[x, y]
            if a == 0:
                continue
            r, g, b = fn((x + 0.5) * inv, fy)
            aa = a * alpha // 255
            lp[x, y] = (r, g, b, aa)
    cv.alpha_composite(layer)


def paint_solid(cv, mask, color, alpha=255, blur=0.0):
    paint_fn(cv, mask, lambda x, y: color, alpha=alpha, blur=blur)


def paint_linear(cv, mask, p0, p1, stops, alpha=255, blur=0.0):
    dx, dy = p1[0] - p0[0], p1[1] - p0[1]
    l2 = dx * dx + dy * dy or 1.0

    def fn(x, y):
        t = ((x - p0[0]) * dx + (y - p0[1]) * dy) / l2
        return stop_color(stops, 0.0 if t < 0 else (1.0 if t > 1 else t))

    paint_fn(cv, mask, fn, alpha=alpha, blur=blur)


def paint_radial(cv, mask, cx, cy, r, stops, alpha=255, blur=0.0):
    def fn(x, y):
        t = math.hypot(x - cx, y - cy) / r
        return stop_color(stops, 0.0 if t < 0 else (1.0 if t > 1 else t))

    paint_fn(cv, mask, fn, alpha=alpha, blur=blur)


def downscale(im, w, h):
    """预乘 alpha 后 LANCZOS 缩小，透明边缘不发黑。"""
    bands = im.split()
    a = bands[3]
    rgb = Image.merge("RGB", bands[:3])
    prem = Image.composite(rgb, Image.new("RGB", im.size, (0, 0, 0)), a).resize((w, h),
                                                                              Image.LANCZOS)
    a_s = a.resize((w, h), Image.LANCZOS)
    r, g, b = prem.split()
    out = Image.merge("RGBA", (r, g, b, a_s))
    px = out.load()
    for y in range(h):
        for x in range(w):
            pr, pg, pb, pa = px[x, y]
            if pa < 12:
                px[x, y] = (0, 0, 0, 0)
            elif pa < 255:
                k = 255.0 / pa
                px[x, y] = (min(255, int(pr * k + 0.5)), min(255, int(pg * k + 0.5)),
                            min(255, int(pb * k + 0.5)), pa)
    return out


# ---------------------------------------------------------------- 图标元素

def draw_sun_core(cv, cx, cy, r):
    m = new_mask()
    m_ellipse(m, cx, cy, r)
    paint_radial(cv, m, cx - r * 0.32, cy - r * 0.38, r * 1.85, [
        (0.0, (255, 252, 224)),
        (0.35, (255, 230, 116)),
        (0.68, (255, 190, 62)),
        (1.0, (238, 132, 34)),
    ])
    hm = new_mask()
    m_ellipse(hm, cx - r * 0.34, cy - r * 0.42, r * 0.34, r * 0.19)
    paint_solid(cv, hm, (255, 255, 255), alpha=120)


def draw_sun_rays(cv, cx, cy, r_in, r_out, width):
    m = new_mask()
    for i in range(8):
        ang = math.radians(i * 45.0 - 90.0)
        ro = r_out if i % 2 == 0 else r_out - 1.6
        m_line(m, cx + math.cos(ang) * r_in, cy + math.sin(ang) * r_in,
               cx + math.cos(ang) * ro, cy + math.sin(ang) * ro, width)
    paint_linear(cv, m, (0, cy - r_out), (0, cy + r_out), [
        (0.0, (255, 235, 130)),
        (0.55, (255, 203, 84)),
        (1.0, (255, 160, 48)),
    ])


def draw_sun(cv):
    glow = new_mask()
    m_ellipse(glow, 32, 32, 21)
    paint_solid(cv, glow, (255, 186, 72), alpha=46, blur=3.0)
    draw_sun_rays(cv, 32, 32, 18.0, 27.5, 4.8)
    draw_sun_core(cv, 32, 32, 14.0)


def sparkle_mask(cx, cy, s):
    pts = []
    for i in range(8):
        ang = math.radians(i * 45.0 - 90.0)
        rr = s if i % 2 == 0 else s * 0.30
        pts.append((cx + rr * math.cos(ang), cy + rr * math.sin(ang)))
    m = new_mask()
    m_poly(m, pts)
    return m


def draw_sparkle(cv, cx, cy, s):
    m = sparkle_mask(cx, cy, s)
    paint_linear(cv, m, (cx - s, cy - s), (cx + s, cy + s), [
        (0.0, (255, 250, 214)),
        (1.0, (255, 220, 120)),
    ])


def moon_mask(cx, cy, r):
    m = new_mask()
    m_ellipse(m, cx, cy, r)
    cut = new_mask()
    m_ellipse(cut, cx + r * 0.58, cy - r * 0.40, r * 0.88)
    return ImageChops.subtract(m, cut)


def draw_moon(cv, cx, cy, r):
    glow = new_mask()
    m_ellipse(glow, cx, cy, r * 1.2)
    paint_solid(cv, glow, (150, 200, 255), alpha=44, blur=3.0)
    m = moon_mask(cx, cy, r)
    paint_linear(cv, m, (cx - r * 0.8, cy - r * 0.8), (cx + r * 0.8, cy + r * 0.8), [
        (0.0, (246, 252, 255)),
        (0.5, (208, 233, 255)),
        (1.0, (150, 194, 238)),
    ])


def cloud_mask(ox=0.0, oy=0.0, s=1.0):
    def tx(x):
        return 32.0 + (x - 32.0) * s + ox

    def ty(y):
        return 32.0 + (y - 32.0) * s + oy

    m = new_mask()
    m_rrect(m, tx(11), ty(30), tx(53), ty(50), 10 * s)
    m_ellipse(m, tx(22), ty(33), 9.5 * s)
    m_ellipse(m, tx(35), ty(26), 12.5 * s)
    m_ellipse(m, tx(46), ty(34), 8.5 * s)
    return m, ty(13.5), ty(50), tx, ty


def draw_cloud(cv, ox=0.0, oy=0.0, s=1.0):
    m, ytop, ybot, tx, ty = cloud_mask(ox, oy, s)
    paint_linear(cv, m, (0, ytop), (0, ybot), [
        (0.0, (255, 255, 255)),
        (0.50, (222, 241, 248)),
        (1.0, (160, 202, 219)),
    ])
    hm = new_mask()
    m_ellipse(hm, tx(30.5), ty(21.5), 6.2 * s, 2.8 * s)
    paint_solid(cv, hm, (255, 255, 255), alpha=90, blur=1.2 * s)


def draw_moon_icon(cv):
    draw_moon(cv, 31.5, 32.5, 16.5)
    draw_sparkle(cv, 49.0, 14.0, 4.6)
    draw_sparkle(cv, 14.5, 47.5, 3.3)
    dm = new_mask()
    m_ellipse(dm, 52.5, 31.0, 1.25)
    paint_solid(cv, dm, (255, 240, 178), alpha=220)


def draw_partly_day(cv):
    draw_sun_rays(cv, 22.0, 23.0, 14.6, 21.8, 4.0)
    draw_sun_core(cv, 22.0, 23.0, 11.5)
    draw_cloud(cv, 7.0, 9.0, 0.84)


def draw_partly_night(cv):
    draw_moon(cv, 21.5, 22.5, 11.8)
    draw_sparkle(cv, 43.5, 10.5, 3.4)
    draw_cloud(cv, 7.0, 9.0, 0.84)


def draw_cloud_icon(cv):
    draw_cloud(cv, 0.0, 1.0, 1.05)


def draw_fog(cv):
    draw_cloud(cv, 0.0, -9.0, 0.86)
    for i, (x0, x1, cy) in enumerate([(10.0, 48.5, 44.6), (15.5, 54.0, 52.2),
                                      (12.0, 41.0, 59.8)]):
        m = new_mask()
        m_rrect(m, x0, cy - 2.5, x1, cy + 2.5, 2.5)
        paint_linear(cv, m, (0, cy - 2.5), (0, cy + 2.5), [
            (0.0, (232, 247, 251)),
            (1.0, (150, 191, 205)),
        ], alpha=245 if i != 1 else 225)


def teardrop_mask(cx, cy, r, length):
    m = new_mask()
    m_ellipse(m, cx, cy, r)
    c = r / length
    if c > 1.0:
        c = 1.0
    s = math.sqrt(max(0.0, 1.0 - c * c))
    apex = (cx, cy - length)
    m_poly(m, [apex, (cx + r * s, cy - r * c), (cx - r * s, cy - r * c)])
    return m


def draw_rain(cv):
    draw_cloud(cv, 0.0, -13.0, 0.88)
    for cx, cy, r, length in [(19.0, 51.0, 3.6, 10.0), (32.0, 46.0, 4.2, 11.8),
                              (45.0, 51.0, 3.6, 10.0)]:
        m = teardrop_mask(cx, cy, r, length)
        paint_linear(cv, m, (0, cy - length), (0, cy + r), [
            (0.0, (214, 248, 255)),
            (0.45, (127, 212, 255)),
            (1.0, (52, 160, 238)),
        ])
        hm = new_mask()
        m_ellipse(hm, cx - r * 0.30, cy - r * 0.05, r * 0.26, r * 0.36)
        paint_solid(cv, hm, (255, 255, 255), alpha=140)


def snowflake_mask(cx, cy, r, w=1.7):
    m = new_mask()
    for k in range(6):
        ang = math.radians(k * 60.0 - 90.0)
        ux, uy = math.cos(ang), math.sin(ang)
        m_line(m, cx, cy, cx + ux * r, cy + uy * r, w)
        bx, by = cx + ux * r * 0.58, cy + uy * r * 0.58
        for off in (-55.0, 55.0):
            a2 = ang + math.radians(off)
            m_line(m, bx, by, bx + math.cos(a2) * r * 0.34, by + math.sin(a2) * r * 0.34,
                   w * 0.82)
    m_ellipse(m, cx, cy, w * 0.95)
    return m


def draw_snow(cv):
    draw_cloud(cv, 0.0, -12.0, 0.86)
    for cx, cy, r in [(17.5, 50.5, 5.4), (32.0, 46.0, 6.3), (46.5, 50.5, 5.4)]:
        m = snowflake_mask(cx, cy, r)
        paint_solid(cv, m, (140, 205, 250), alpha=70, blur=1.2)
        paint_linear(cv, m, (cx - r, cy - r), (cx + r, cy + r), [
            (0.0, (255, 255, 255)),
            (0.55, (222, 244, 255)),
            (1.0, (158, 212, 250)),
        ])


def draw_thunder(cv):
    pts = [(37.5, 23.5), (22.0, 45.0), (31.0, 45.0), (26.0, 62.0), (46.5, 38.5),
           (36.2, 38.5), (43.5, 23.5)]
    bm = new_mask()
    m_poly(bm, pts)
    paint_solid(cv, bm, (255, 208, 84), alpha=80, blur=2.4)
    paint_linear(cv, bm, (0, 23.5), (0, 62.0), [
        (0.0, (255, 250, 188)),
        (0.5, (255, 218, 86)),
        (1.0, (255, 160, 38)),
    ])
    draw_cloud(cv, 0.0, -13.0, 0.88)


DRAWERS = {
    "SUN": draw_sun,
    "MOON": draw_moon_icon,
    "PARTLY_DAY": draw_partly_day,
    "PARTLY_NIGHT": draw_partly_night,
    "CLOUD": draw_cloud_icon,
    "FOG": draw_fog,
    "RAIN": draw_rain,
    "SNOW": draw_snow,
    "THUNDER": draw_thunder,
}


# ---------------------------------------------------------------- 量化 / 打包

def render_icon(name):
    cv = canvas()
    DRAWERS[name](cv)
    return downscale(cv, N, N)


def quantize(im):
    mask = im.getchannel("A").point(lambda a: 255 if a > 0 else 0)
    rgb = Image.composite(im.convert("RGB"), Image.new("RGB", im.size, (0, 0, 0)), mask)
    pal_img = rgb.quantize(colors=NCOLORS, method=Image.Quantize.MEDIANCUT,
                           dither=Image.Dither.NONE)
    pal_raw = pal_img.getpalette()[:NCOLORS * 3]
    pal = [(pal_raw[i * 3], pal_raw[i * 3 + 1], pal_raw[i * 3 + 2]) for i in range(NCOLORS)]
    idx = rgb.quantize(palette=pal_img, dither=Image.Dither.NONE).tobytes()
    raw = im.tobytes()
    buf = bytearray(N * N)
    for p in range(N * N):
        a = raw[p * 4 + 3]
        a3 = (a * 7 + 127) // 255
        buf[p] = ((idx[p] & 31) << 3) | (a3 & 7)
    return pal, bytes(buf)


def decode_preview(pal, data):
    im = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    px = im.load()
    for y in range(N):
        for x in range(N):
            b = data[y * N + x]
            a3 = b & 7
            if a3 == 0:
                continue
            r, g, b2 = pal[b >> 3]
            px[x, y] = (r, g, b2, (a3 * 255 + 3) // 7)
    return im


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def write_cpp(icons):
    lines = [
        "// 由 tools/gen_weather_icons.py 自动生成，请勿手工修改。",
        "// 64x64 卡通天气图标（32 色 + 3bit alpha，逐像素 1 字节）。",
        '#include "weather_icons.h"',
        "",
        "namespace weather_icons {",
        "",
    ]
    for name in ENUM_ORDER:
        pal, data = icons[name]
        vals = ["0x%04x" % rgb565(*pal[i]) for i in range(NCOLORS)]
        lines.append("static const uint16_t PAL_%s[%d] = {" % (name, NCOLORS))
        for i in range(0, NCOLORS, 8):
            lines.append("    " + ", ".join(vals[i:i + 8]) + ",")
        lines.append("};")
        lines.append("alignas(4) static const uint8_t DATA_%s[%d] = {" % (name, len(data)))
        for i in range(0, len(data), 24):
            lines.append("    " + ",".join("0x%02x" % b for b in data[i:i + 24]) + ",")
        lines.append("};")
        lines.append("")
    lines.append("extern const Icon ICONS[COUNT] = {")
    for name in ENUM_ORDER:
        lines.append("    {DATA_%s, PAL_%s, %d, %d}," % (name, name, N, N))
    lines.append("};")
    lines.append("")
    lines.append("}  // namespace weather_icons")
    lines.append("")
    with open(OUT_CPP, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print("wrote %s (%.1f KB pixel data)" % (os.path.relpath(OUT_CPP, ROOT),
                                             len(ENUM_ORDER) * N * N / 1024.0))


def write_preview(icons):
    os.makedirs(os.path.dirname(OUT_PREVIEW), exist_ok=True)
    cols, cell = 3, 84
    rows = (len(ENUM_ORDER) + cols - 1) // cols
    im = Image.new("RGB", (cols * cell, rows * cell), (7, 26, 32))
    d = ImageDraw.Draw(im)
    for k, name in enumerate(ENUM_ORDER):
        pal, data = icons[name]
        ic = decode_preview(pal, data)
        ox = (k % cols) * cell + (cell - N) // 2
        oy = (k // cols) * cell + (cell - N) // 2 - 4
        im.paste(ic, (ox, oy), ic)
        d.text(((k % cols) * cell + 4, (k // cols) * cell + cell - 14), name,
               fill=(120, 200, 200))
    im.resize((cols * cell * 2, rows * cell * 2), Image.NEAREST).save(OUT_PREVIEW)
    print("preview ->", os.path.relpath(OUT_PREVIEW, ROOT))


def main():
    only_preview = "--preview" in sys.argv
    icons = {}
    for name in ENUM_ORDER:
        im = render_icon(name)
        icons[name] = quantize(im)
        print("  %-13s rendered" % name)
    write_preview(icons)
    if not only_preview:
        write_cpp(icons)


if __name__ == "__main__":
    main()
