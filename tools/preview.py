#!/usr/bin/env python3
"""把 build/preview.exe 输出的 RGB565 原始帧转成 PNG 拼图 / GIF。

用法：
  python tools/preview.py tank       # 鱼缸动画帧 -> build/tank_sheet.png
  python tools/preview.py pages      # 各页面 -> build/pages_sheet.png
  python tools/preview.py wipe       # 切页过渡 -> build/wipe_sheet.png
  python tools/preview.py fish
"""
import glob
import os
import subprocess
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build")
EXE = os.path.join(BUILD, "preview.exe")
W, H = 240, 240


def load_frames(prefix):
    files = sorted(glob.glob(prefix + "_*.raw"))
    frames = []
    for f in files:
        data = open(f, "rb").read()
        if len(data) != W * H * 2:
            print("bad frame", f, len(data))
            continue
        frames.append(Image.frombytes("RGB", (W, H), data, "raw", "BGR;16"))
    return frames


def sheet(frames, cols, out, scale=2):
    if not frames:
        print("no frames")
        return
    rows = (len(frames) + cols - 1) // cols
    tw, th = W * scale, H * scale
    img = Image.new("RGB", (cols * tw + (cols - 1) * 6, rows * th + (rows - 1) * 6), (40, 40, 40))
    for i, fr in enumerate(frames):
        x = (i % cols) * (tw + 6)
        y = (i // cols) * (th + 6)
        img.paste(fr.resize((tw, th), Image.NEAREST), (x, y))
    img.save(out)
    print("saved", out, len(frames), "frames")


def main():
    scenario = sys.argv[1] if len(sys.argv) > 1 else "tank"
    for f in glob.glob(os.path.join(BUILD, scenario + "_*.raw")):
        os.remove(f)
    prefix = os.path.join(BUILD, scenario)
    subprocess.check_call([EXE, prefix, scenario])
    frames = load_frames(prefix)
    if scenario == "tank":
        sheet(frames, 3, os.path.join(BUILD, "tank_sheet.png"))
        frames[0].resize((480, 480), Image.NEAREST).save(os.path.join(BUILD, "tank_big.png"))
    elif scenario == "pages":
        sheet(frames, 3, os.path.join(BUILD, "pages_sheet.png"))
        for i, fr in enumerate(frames):
            fr.resize((480, 480), Image.NEAREST).save(os.path.join(BUILD, "page_%d.png" % i))
    elif scenario == "wipe":
        sheet(frames, 3, os.path.join(BUILD, "wipe_sheet.png"))
    elif scenario == "fish":
        sheet(frames, 1, os.path.join(BUILD, "fish_sheet.png"))
        frames[0].resize((480, 480), Image.NEAREST).save(os.path.join(BUILD, "fish_big.png"))
    elif scenario in ("anim", "cartoonanim"):
        if not frames:
            print("no frames")
            return
        gif_frames = [
            fr.resize((480, 480), Image.NEAREST).convert("P", palette=Image.ADAPTIVE, colors=128)
            for fr in frames
        ]
        out = os.path.join(BUILD, "tank_anim.gif" if scenario == "anim" else "cartoon_anim.gif")
        gif_frames[0].save(
            out,
            save_all=True,
            append_images=gif_frames[1:],
            duration=67,
            loop=0,
            optimize=True,
        )
        prev = "tank_preview.png" if scenario == "anim" else "cartoonanim_preview.png"
        frames[0].resize((480, 480), Image.NEAREST).save(os.path.join(BUILD, prev))
        print("saved", out, len(frames), "frames", os.path.getsize(out) // 1024, "KB")
    else:
        sheet(frames, 3, os.path.join(BUILD, scenario + "_sheet.png"))


if __name__ == "__main__":
    main()
