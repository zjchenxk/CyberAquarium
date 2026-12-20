# -*- coding: utf-8 -*-
"""把 assets/cartoon/ 的透明底 PNG 生成为摇头摆尾的精灵动画帧并打包进固件。

用法：
  python tools/build_cartoon.py            # 生成帧 + build/cartoon_preview/* + src/core/cartoon_assets.cpp
  python tools/build_cartoon.py --preview  # 只生成预览

每张图按种类做不同的形变动画（8 帧循环）：
  fish      身体绕头部小幅摆动 + 尾部正弦摆动（越靠尾幅度越大）→ 摇头摆尾
  manta     双翼上下扇动 + 尾刺拖曳
  seahorse  直立轻晃 + 尾巴左右摆
  jelly     伞盖一缩一张 + 触手成排舞动（行波 + 二次摆动 + 扇形开合）
  crab      左右腿交替抬起 + 钳子开合 + 身体摇摆
  plant     叶片随水流左右摇摆（根部不动）

打包格式：每像素 1 字节 = (5bit 调色板下标 << 3) | 3bit alpha，每张图 32 色调色板。
"""
import glob
import math
import os
import sys

from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC_DIR = os.path.join(ROOT, "assets", "cartoon")
OUT_PREVIEW = os.path.join(ROOT, "build", "cartoon_preview")
OUT_CPP = os.path.join(ROOT, "src", "core", "cartoon_assets.cpp")

MARGIN = 7      # 画布四周留白（像素），给形变留空间
NF = 8          # 动画帧数
NCOLORS = 32

# 文件名 -> (枚举名, 动画类型, 是否左右翻转成朝右, 目标尺寸)
ASSETS = {
    "黄天使.png": ("YELLOW_ANGEL", "fish", True,  {"w": 49}),
    "蓝天使.png": ("BLUE_ANGEL",   "fish", True,  {"w": 45}),
    "青天使.png": ("CYAN_ANGEL",   "fish", True,  {"w": 44}),
    "小丑鱼.png": ("CLOWN",        "fish", False, {"w": 46}),
    "斑马鱼.png": ("ZEBRA",        "fish", True,  {"w": 46}),
    "神仙鱼.png": ("ANGELFISH",    "fish", True,  {"h": 45}),
    "紫灯鱼.png": ("PURPLE_TETRA", "fish", True,  {"w": 52}),
    "蓝灯鱼.png": ("BLUE_TETRA",   "fish", True,  {"w": 50}),
    "蝴蝶鱼.png": ("BUTTERFLY",    "fish", False, {"w": 43}),
    "金鱼.png":   ("GOLDFISH",     "fish", False, {"w": 45}),
    "魔鬼鱼.png": ("MANTA",        "manta", False, {"w": 61}, -90),
    "海马.png":   ("SEAHORSE",     "seahorse", True, {"h": 44}),
    "水母.png":   ("JELLY",        "jelly", False, {"h": 50}),
    "螃蟹.png":   ("CRAB",         "crab", False, {"w": 56}),
    "水草1.png":  ("PLANT1",       "plant", False, {"h": 58}),
    "水草2.png":  ("PLANT2",       "plant", False, {"h": 70}),
    "水草3.png":  ("PLANT3",       "plant", False, {"h": 66}),
    "水草4.png":  ("PLANT4",       "plant", False, {"h": 64}),
}


# ---------------------------------------------------------------- 图像基础

def load_content(name, cfg):
    """裁掉透明边、按需翻转/旋转、统一缩放。返回 (RGBA Image, 朝右/正向)。"""
    path = os.path.join(SRC_DIR, name)
    im = Image.open(path).convert("RGBA")
    rotate = cfg[4] if len(cfg) > 4 else 0
    if rotate:
        im = im.rotate(rotate, resample=Image.BICUBIC, expand=True)
    if cfg[2]:
        im = im.transpose(Image.FLIP_LEFT_RIGHT)
    alpha = im.getchannel("A")
    bbox = alpha.point(lambda a: 255 if a > 8 else 0).getbbox()
    im = im.crop(bbox)

    req = cfg[3]
    sw, sh = im.size
    if "w" in req:
        tw = req["w"]
        th = max(1, int(round(sh * tw / sw)))
    else:
        th = req["h"]
        tw = max(1, int(round(sw * th / sh)))

    # 预乘 alpha 后缩放，避免透明边缘发黑
    bands = im.split()
    a = bands[3]
    rgb = Image.merge("RGB", bands[:3])
    black = Image.new("RGB", im.size, (0, 0, 0))
    prem = Image.composite(rgb, black, a)
    prem = prem.resize((tw, th), Image.LANCZOS)
    a_s = a.resize((tw, th), Image.LANCZOS)
    r, g, b = prem.split()
    out = Image.merge("RGBA", (r, g, b, a_s))
    # 反预乘
    px = out.load()
    for y in range(th):
        for x in range(tw):
            pr, pg, pb, pa = px[x, y]
            if pa < 10:
                px[x, y] = (0, 0, 0, 0)
            elif pa < 255:
                k = 255.0 / pa
                px[x, y] = (min(255, int(pr * k)), min(255, int(pg * k)), min(255, int(pb * k)), pa)
    return out


def to_premul(im):
    """RGBA Image -> (W, H, 4 个 float 列表) 预乘表示。"""
    w, h = im.size
    px = im.load()
    pr = [0.0] * (w * h)
    pg = [0.0] * (w * h)
    pb = [0.0] * (w * h)
    pa = [0.0] * (w * h)
    for y in range(h):
        row = y * w
        for x in range(w):
            r, g, b, a = px[x, y]
            af = a / 255.0
            i = row + x
            pr[i] = r * af
            pg[i] = g * af
            pb[i] = b * af
            pa[i] = a
    return w, h, (pr, pg, pb, pa)


def sample_bilinear(src, x, y):
    """对预乘图做双线性采样，越界返回透明。"""
    w, h, (pr, pg, pb, pa) = src
    if x < -1.0 or y < -1.0 or x > w or y > h:
        return 0.0, 0.0, 0.0, 0.0
    x0 = int(math.floor(x))
    y0 = int(math.floor(y))
    fx = x - x0
    fy = y - y0
    out = [0.0, 0.0, 0.0, 0.0]
    for dy, wy in ((0, 1.0 - fy), (1, fy)):
        yy = y0 + dy
        if yy < 0 or yy >= h:
            continue
        row = yy * w
        for dx, wx in ((0, 1.0 - fx), (1, fx)):
            xx = x0 + dx
            if xx < 0 or xx >= w:
                continue
            wt = wx * wy
            i = row + xx
            out[0] += pr[i] * wt
            out[1] += pg[i] * wt
            out[2] += pb[i] * wt
            out[3] += pa[i] * wt
    return out[0], out[1], out[2], out[3]


def drop_specks(im, min_area=20):
    """清掉形变后残留的孤立小碎片（如钳尖细连接被双线性采样拉断的零星像素）。"""
    w, h = im.size
    px = im.load()
    seen = [[False] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            if px[x, y][3] <= 6 or seen[y][x]:
                continue
            stack, comp = [(x, y)], []
            seen[y][x] = True
            while stack:
                cx, cy = stack.pop()
                comp.append((cx, cy))
                for nx, ny in ((cx + 1, cy), (cx - 1, cy), (cx, cy + 1), (cx, cy - 1),
                               (cx + 1, cy + 1), (cx - 1, cy - 1), (cx + 1, cy - 1), (cx - 1, cy + 1)):
                    if 0 <= nx < w and 0 <= ny < h and not seen[ny][nx] and px[nx, ny][3] > 6:
                        seen[ny][nx] = True
                        stack.append((nx, ny))
            if len(comp) < min_area:
                for cx, cy in comp:
                    px[cx, cy] = (0, 0, 0, 0)


def warp_frames(content, kind):
    """content: 缩放后的朝右 RGBA 图。返回若干帧 RGBA Image（含留白）。"""
    cw, ch = content.size
    W = cw + MARGIN * 2
    H = ch + MARGIN * 2
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    canvas.paste(content, (MARGIN, MARGIN))
    src = to_premul(canvas)

    x0, y0 = float(MARGIN), float(MARGIN)
    x1, y1 = float(MARGIN + cw), float(MARGIN + ch)
    cx, cy = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    cw_f, ch_f = float(cw), float(ch)

    # 为每种类型构造逆映射函数 (dx, dy, phase) -> (sx, sy)
    if kind == "fish":
        pivot_x = x0 + 0.60 * cw_f      # 靠近鱼头一侧的转轴（朝右 → 头在右边）
        pivot_y = cy
        theta_a = math.radians(4.2)
        tail_a = max(2.4, min(4.6, 0.085 * ch_f))

        def inv(dx, dy, ph):
            w = 2.0 * math.pi * ph
            theta = theta_a * math.sin(w + 0.6)
            u = (x1 - dx) / cw_f
            u = 0.0 if u < 0.0 else (1.0 if u > 1.0 else u)
            wave = tail_a * (u ** 1.7) * math.sin(w + 0.9 - 4.2 * u)
            ty = dy - wave
            rx = dx - pivot_x
            ry = ty - pivot_y
            ct, st = math.cos(-theta), math.sin(-theta)
            return pivot_x + rx * ct - ry * st, pivot_y + rx * st + ry * ct

    elif kind == "manta":
        half_h = ch_f * 0.5
        # 尾巴：从身体左下根部斜向左下到尖端
        tbx, tby = x0 + 0.285 * cw_f, y0 + 0.56 * ch_f
        ttx, tty = x0 + 0.01 * cw_f, y0 + 0.975 * ch_f
        tdx, tdy = ttx - tbx, tty - tby
        tlen = math.hypot(tdx, tdy)
        tux, tuy = tdx / tlen, tdy / tlen
        pux, puy = tuy, -tux          # 垂直尾巴方向
        tail_half = 0.095 * cw_f
        tail_amp = max(4.0, 0.105 * cw_f)

        def tail_weight(x, y):
            vx, vy = x - tbx, y - tby
            t = (vx * tux + vy * tuy) / tlen
            if t <= 0.0:
                return 0.0, 0.0
            if t > 1.0:
                t = 1.0
            lat = -vx * tuy + vy * tux
            lw = 1.0 - abs(lat) / tail_half
            if lw <= 0.0:
                return 0.0, 0.0
            lw = lw * lw * (3.0 - 2.0 * lw)
            return t, lw

        def inv(dx, dy, ph):
            w = 2.0 * math.pi * ph
            # 尾巴：沿尾部传递的正弦波，越靠尖端摆幅越大
            tw_t, tw_k = tail_weight(dx, dy)
            if tw_k > 0.0:
                off = tail_amp * (tw_t ** 1.5) * tw_k * math.sin(w - 4.2 * tw_t + 0.7)
                dx -= pux * off
                dy -= puy * off
            ux = (dx - x0) / cw_f
            ux = 0.0 if ux < 0.0 else (1.0 if ux > 1.0 else ux)
            wing_phase = w - 1.2 * (1.0 - ux)
            scale = 1.0 + 0.16 * math.sin(wing_phase)
            ys = cy + (dy - cy) / scale
            wt = min(1.0, abs(ys - cy) / half_h) ** 0.75
            wt *= 1.0 - 0.9 * tw_t * tw_k   # 尾巴交给尾部摆动，不被翅膀扇动拉扯
            scale = 1.0 + 0.16 * wt * math.sin(wing_phase)
            ys = cy + (dy - cy) / scale
            return dx, ys

    elif kind == "seahorse":
        pivot_x, pivot_y = cx, y0 + 0.58 * ch_f
        theta_a = math.radians(3.0)
        sway_a = 2.8
        top_u = 0.22

        def inv(dx, dy, ph):
            w = 2.0 * math.pi * ph
            theta = theta_a * math.sin(w + 0.4)
            u = (dy - (y0 + top_u * ch_f)) / ((1.0 - top_u) * ch_f)
            u = 0.0 if u < 0.0 else (1.0 if u > 1.0 else u)
            sx_shift = sway_a * (u ** 1.5) * math.sin(w + 0.6 - 2.0 * u)
            tx = dx - sx_shift
            rx = tx - pivot_x
            ry = dy - pivot_y
            ct, st = math.cos(-theta), math.sin(-theta)
            return pivot_x + rx * ct - ry * st, pivot_y + rx * st + ry * ct

    elif kind == "jelly":
        bell_bottom = y0 + 0.44 * ch_f
        tent_a = max(4.4, 0.16 * cw_f)
        tent_h = max(1.0, y1 - bell_bottom)

        def inv(dx, dy, ph):
            w = 2.0 * math.pi * ph
            s = math.sin(w)
            sy = 1.0 + 0.085 * s
            sx = 1.0 - 0.055 * s
            if dy < bell_bottom:
                return cx + (dx - cx) / sx, bell_bottom + (dy - bell_bottom) / sy
            tu = (dy - bell_bottom) / tent_h
            tu = 0.0 if tu < 0.0 else (1.0 if tu > 1.0 else tu)
            k = math.exp(-(dy - bell_bottom) / 5.0)
            ux = (dx - cx) / max(1.0, 0.5 * cw_f)   # -1..1，横跨伞盖宽度
            # 行波沿触手向下传递 + 二次谐波像鞭梢轻甩；外侧相位略错开、摆幅稍大
            lag = 0.55 * ux
            a_scale = 1.0 + 0.22 * ux * ux
            sway = math.sin(w - 2.3 * tu + 0.6 + lag)
            whip = 0.42 * tu * math.sin(2.0 * w - 4.6 * tu + 1.3 + 1.4 * lag)
            dx_tent = tent_a * (tu ** 1.3) * a_scale * (sway + whip)
            # 扇形开合：左右两侧反向小幅张合，像触手在舒展
            dx_tent += 0.5 * tent_a * tu * ux * math.sin(w + 0.35)
            denom = 1.0 + (sx - 1.0) * k
            return (dx - dx_tent + cx * (sx - 1.0) * k) / denom, dy

    elif kind == "crab":
        pivot_x, pivot_y = cx, y0 + 0.45 * ch_f
        theta_a = math.radians(2.8)
        leg_top = y0 + 0.58 * ch_f
        leg_a = 2.6

        # 大钳子：绕肩部旋转，左右镜像同步举起/放下
        claw_a = math.radians(19.0)
        sh_y = y0 + 0.49 * ch_f
        sh_lx, sh_rx = x0 + 0.16 * cw_f, x0 + 0.84 * cw_f
        claw_gate_l, claw_gate_r = x0 + 0.30 * cw_f, x0 + 0.70 * cw_f
        claw_reach = 0.26 * cw_f

        # 眼睛：绕眼柄根部左右晃动
        eye_a = math.radians(24.0)
        eye_base_y = y0 + 0.48 * ch_f
        eye_len = 0.19 * ch_f
        eye_lx, eye_rx = x0 + 0.375 * cw_f, x0 + 0.607 * cw_f
        eye_core, eye_fade = 0.075 * cw_f, 0.11 * cw_f

        def rot_about(px_, py_, ang, x, y):
            ct, st = math.cos(ang), math.sin(ang)
            rx, ry = x - px_, y - py_
            return px_ + rx * ct - ry * st, py_ + rx * st + ry * ct

        def smooth01(u):
            u = 0.0 if u < 0.0 else (1.0 if u > 1.0 else u)
            return u * u * (3.0 - 2.0 * u)

        def inv(dx, dy, ph):
            w = 2.0 * math.pi * ph
            theta = theta_a * math.sin(w)
            gx, gy = dx, dy
            # 用源坐标迭代估算逆映射：权重按源坐标取，摆出去的钳尖不会撞上分区边界
            for _ in range(3):
                sx, sy = dx, dy
                # 眼睛：带权重绕根部摆动，眼睛球整体转、眼柄平滑弯曲
                if gy < eye_base_y:
                    u = (eye_base_y - gy) / eye_len
                    u = 0.0 if u < 0.0 else (1.0 if u > 1.0 else u)
                    if u > 0.0:
                        for ex, lag in ((eye_lx, 0.0), (eye_rx, 0.55)):
                            d = abs(gx - ex)
                            if d < eye_fade:
                                k = 1.0 if d <= eye_core else (eye_fade - d) / (eye_fade - eye_core)
                                ang = eye_a * u * smooth01(k) * math.sin(w + lag)
                                sx, sy = rot_about(ex, eye_base_y, ang, sx, sy)
                # 大钳子：绕肩部旋转舞动（左右镜像 → 同时举起/放下）
                if gy < sh_y:
                    s = math.sin(w + 0.2)
                    if gx < claw_gate_l:
                        u = math.hypot(gx - sh_lx, gy - sh_y) / claw_reach
                        ang = claw_a * s * smooth01(u)
                        sx, sy = rot_about(sh_lx, sh_y, ang, sx, sy)
                    elif gx > claw_gate_r:
                        u = math.hypot(gx - sh_rx, gy - sh_y) / claw_reach
                        ang = -claw_a * s * smooth01(u)
                        sx, sy = rot_about(sh_rx, sh_y, ang, sx, sy)
                gx, gy = sx, sy
            dx, dy = gx, gy
            # 腿：左右交替抬起
            if dy > leg_top:
                wl = (dy - leg_top) / max(1.0, y1 - leg_top)
                wl = 0.0 if wl < 0.0 else (1.0 if wl > 1.0 else wl)
                side_ph = w if dx < cx else w + math.pi
                lift = max(0.0, math.sin(side_ph))
                dy = dy + leg_a * lift * wl  # 逆映射：前向向上抬，源坐标向下取
            # 整体轻微摇摆 + 起伏
            dy = dy - 0.8 * math.sin(2.0 * w + 0.4)
            rx = dx - pivot_x
            ry = dy - pivot_y
            ct, st = math.cos(-theta), math.sin(-theta)
            return pivot_x + rx * ct - ry * st, pivot_y + rx * st + ry * ct

    elif kind == "plant":
        base_y = y0 + 0.76 * ch_f
        amp = max(4.0, 0.075 * ch_f)   # 越高的草摆幅稍大

        def inv(dx, dy, ph):
            w = 2.0 * math.pi * ph
            u = (base_y - dy) / max(1.0, base_y - y0)
            u = 0.0 if u < 0.0 else (1.0 if u > 1.0 else u)
            if u <= 0.0:
                return dx, dy
            shift = amp * (u ** 1.55) * math.sin(w - 1.6 * u + 0.4) + \
                0.35 * amp * (u ** 1.1) * math.sin(2.0 * w - 3.0 * u + 1.1)
            return dx - shift, dy

    frames = NF
    out = []
    for fi in range(frames):
        ph = fi / float(NF)
        dst = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        px = dst.load()
        for y in range(H):
            for x in range(W):
                sx, sy = inv(float(x) + 0.0, float(y) + 0.0, ph)
                # 用像素中心采样
                sx += 0.5
                sy += 0.5
                r, g, b, a = sample_bilinear(src, sx - 0.5, sy - 0.5)
                if a <= 6.0:
                    continue
                if a > 255.0:
                    a = 255.0
                k = 255.0 / a
                px[x, y] = (min(255, int(r * k + 0.5)), min(255, int(g * k + 0.5)),
                            min(255, int(b * k + 0.5)), int(a + 0.5))
        drop_specks(dst)
        out.append(dst)
    return out


# ---------------------------------------------------------------- 量化 / 打包

def quantize_sprite(frames):
    """把 RGBA 帧量化成 32 色 + 3bit alpha 字节流。返回 (w, h, pal_rgb, frames_bytes)。"""
    w, h = frames[0].size
    nf = len(frames)
    montage = Image.new("RGB", (w, h * nf), (0, 0, 0))
    for i, fr in enumerate(frames):
        mask = fr.getchannel("A").point(lambda a: 255 if a > 0 else 0)
        rgb = Image.composite(fr.convert("RGB"), Image.new("RGB", (w, h), (0, 0, 0)), mask)
        montage.paste(rgb, (0, i * h))
    pal_img = montage.quantize(colors=NCOLORS, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    pal_raw = pal_img.getpalette()[:NCOLORS * 3]
    pal_rgb = [(pal_raw[i * 3], pal_raw[i * 3 + 1], pal_raw[i * 3 + 2]) for i in range(NCOLORS)]
    idx_img = montage.quantize(palette=pal_img, dither=Image.Dither.NONE)
    idx = idx_img.tobytes()

    frames_bytes = []
    for i, fr in enumerate(frames):
        raw = fr.tobytes()  # RGBA
        buf = bytearray(w * h)
        for p in range(w * h):
            a = raw[p * 4 + 3]
            a3 = (a * 7 + 127) // 255
            ci = idx[i * w * h + p]
            buf[p] = ((ci & 31) << 3) | (a3 & 7)
        frames_bytes.append(bytes(buf))
    return w, h, pal_rgb, frames_bytes


def decode_preview(w, h, pal_rgb, frames_bytes):
    out = []
    for fb in frames_bytes:
        im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        px = im.load()
        for y in range(h):
            for x in range(w):
                b = fb[y * w + x]
                a3 = b & 7
                if a3 == 0:
                    continue
                r, g, b2 = pal_rgb[b >> 3]
                px[x, y] = (r, g, b2, (a3 * 255 + 3) // 7)
        out.append(im)
    return out


# ---------------------------------------------------------------- 输出

def write_preview(sprites, order):
    os.makedirs(OUT_PREVIEW, exist_ok=True)
    bg = (7, 30, 36, 255)
    # 每个精灵的帧序列横条（3 倍最近邻放大）
    scale = 3
    for name in order:
        sp = sprites[name]
        w, h, pal, fbs = sp
        frames = decode_preview(w, h, pal, fbs)
        strip = Image.new("RGB", (w * scale * len(frames) + 4 * (len(frames) + 1),
                                  h * scale + 8), bg[:3])
        for i, fr in enumerate(frames):
            big = fr.resize((w * scale, h * scale), Image.NEAREST)
            strip.paste(big, (4 + i * (w * scale + 4), 4), big)
        strip.save(os.path.join(OUT_PREVIEW, name.lower() + "_strip.png"))

    # 全部精灵的联动 GIF（8 帧循环）
    cols = 4
    cell_w = 80
    cell_h = 80
    rows = (len(order) + cols - 1) // cols
    gif_frames = []
    for fi in range(NF):
        im = Image.new("RGB", (cols * cell_w, rows * cell_h), bg[:3])
        d = ImageDraw.Draw(im)
        for k, name in enumerate(order):
            w, h, pal, fbs = sprites[name]
            frames = decode_preview(w, h, pal, [fbs[fi % len(fbs)]])
            fr = frames[0]
            x = (k % cols) * cell_w + (cell_w - w) // 2
            y = (k // cols) * cell_h + (cell_h - h) // 2
            im.paste(fr, (x, y), fr)
            d.text(((k % cols) * cell_w + 2, (k // cols) * cell_h + 2), name, fill=(120, 200, 200))
        gif_frames.append(im)
    gif_frames[0].save(os.path.join(OUT_PREVIEW, "all_anim.gif"), save_all=True,
                       append_images=gif_frames[1:], duration=100, loop=0)
    # 静态总览（第 0 帧）
    gif_frames[0].resize((cols * cell_w * 2, rows * cell_h * 2), Image.NEAREST).save(
        os.path.join(OUT_PREVIEW, "all_sheet.png"))
    print("preview written to", os.path.relpath(OUT_PREVIEW, ROOT))


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def write_cpp(sprites, order):
    lines = []
    lines.append("// 由 tools/build_cartoon.py 自动生成，请勿手工修改。")
    lines.append("// 素材来源：assets/cartoon/ 下的透明底 PNG（32 色 + 3bit alpha，逐像素 1 字节）。")
    lines.append('#include "cartoon.h"')
    lines.append("")
    lines.append("namespace cartoon {")
    lines.append("")
    total = 0
    for name in order:
        w, h, pal, fbs = sprites[name]
        total += len(fbs) * w * h
        lines.append("static const uint16_t PAL_%s[%d] = {" % (name, NCOLORS))
        vals = []
        for i in range(NCOLORS):
            r, g, b = pal[i] if i < len(pal) else (0, 0, 0)
            vals.append("0x%04x" % rgb565(r, g, b))
        for i in range(0, NCOLORS, 8):
            lines.append("    " + ", ".join(vals[i:i + 8]) + ",")
        lines.append("};")
        data = b"".join(fbs)
        lines.append("// %dx%d, %d 帧, %d 字节" % (w, h, len(fbs), len(data)))
        lines.append("alignas(4) static const uint8_t DATA_%s[%d] = {" % (name, len(data)))
        step = 24
        for i in range(0, len(data), step):
            lines.append("    " + ",".join("0x%02x" % b for b in data[i:i + step]) + ",")
        lines.append("};")
        lines.append("")
    lines.append("extern const Sprite SPRITES[SPR_COUNT] = {")
    lines.append("    // {data, palette, w, h, frames, ncolors}")
    for name in order:
        w, h, pal, fbs = sprites[name]
        lines.append("    {DATA_%s, PAL_%s, %d, %d, %d, %d}," % (name, name, w, h, len(fbs), NCOLORS))
    lines.append("};")
    lines.append("")
    lines.append("}  // namespace cartoon")
    lines.append("")
    with open(OUT_CPP, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print("wrote %s (%.1f KB pixel data)" % (os.path.relpath(OUT_CPP, ROOT), total / 1024.0))


def main():
    only_preview = "--preview" in sys.argv
    present = {os.path.basename(p) for p in glob.glob(os.path.join(SRC_DIR, "*.png"))}
    missing = [n for n in ASSETS if n not in present]
    if missing:
        print("missing assets:", ", ".join(missing))
        sys.exit(1)

    # 枚举顺序要与 cartoon.h 中 SpriteId 一致
    enum_order = ["CLOWN", "ZEBRA", "YELLOW_ANGEL", "BLUE_ANGEL", "CYAN_ANGEL", "ANGELFISH",
                  "PURPLE_TETRA", "BLUE_TETRA", "BUTTERFLY", "GOLDFISH", "MANTA", "JELLY",
                  "SEAHORSE", "CRAB", "PLANT1", "PLANT2", "PLANT3", "PLANT4"]
    by_enum = {}
    for name, cfg in ASSETS.items():
        enum = cfg[0]
        kind = cfg[1] if len(cfg) > 1 else "fish"
        content = load_content(name, cfg)
        frames = warp_frames(content, kind)
        by_enum[enum] = quantize_sprite(frames)
        print("  %-13s %-4s %dx%d x%d frames" % (enum, kind, by_enum[enum][0], by_enum[enum][1],
                                                len(by_enum[enum][3])))
    write_preview(by_enum, enum_order)
    if not only_preview:
        write_cpp(by_enum, enum_order)


if __name__ == "__main__":
    main()
