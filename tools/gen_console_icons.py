"""把 assets/cartoon/ 的品种原图裁切缩放为控制台图标 PNG 字节，生成 src/core/console_icons.cpp。

  python tools/gen_console_icons.py
"""
import io
import os

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC_DIR = os.path.join(ROOT, "assets", "cartoon")
OUT_CPP = os.path.join(ROOT, "src", "core", "console_icons.cpp")

# 顺序与控制台品种列表一致；最后一个是常驻螃蟹
NAMES = ["小丑鱼", "斑马鱼", "黄天使", "蓝天使", "青天使", "神仙鱼", "紫灯鱼",
         "蓝灯鱼", "蝴蝶鱼", "金鱼", "魔鬼鱼", "水母", "海马", "螃蟹"]
MAX_SIDE = 128


def make_icon(name):
    im = Image.open(os.path.join(SRC_DIR, name + ".png")).convert("RGBA")
    w, h = im.size
    bbox = im.getbbox()
    pad = int(max(w, h) * 0.06)
    l, t, r, b = bbox
    l = max(0, l - pad)
    t = max(0, t - pad)
    r = min(w, r + pad)
    b = min(h, b + pad)
    im = im.crop((l, t, r, b))
    scale = MAX_SIDE / max(im.size)
    if scale < 1:
        im = im.resize((max(1, round(im.width * scale)), max(1, round(im.height * scale))),
                       Image.LANCZOS)
    buf = io.BytesIO()
    im.save(buf, "PNG", optimize=True)
    return buf.getvalue(), im.size


def hex_lines(data):
    lines = []
    for i in range(0, len(data), 16):
        lines.append("    " + ", ".join("0x%02x" % b for b in data[i:i + 16]) + ",")
    return "\n".join(lines)


def main():
    out = [
        "// 由 tools/gen_console_icons.py 从 assets/cartoon/ 生成，请勿手改。",
        '#include "console_icons.h"',
        "",
        "namespace console_icons {",
        "namespace {",
        "",
    ]
    sizes = []
    for i, name in enumerate(NAMES):
        data, size = make_icon(name)
        sizes.append((name, size, len(data)))
        out.append("static const uint8_t ICON_%d[] = {" % i)
        out.append(hex_lines(data))
        out.append("};")
        out.append("")
    out.append("const Icon kIcons[COUNT] = {")
    for i in range(len(NAMES)):
        out.append("    {ICON_%d, sizeof(ICON_%d)}," % (i, i))
    out.append("};")
    out.append("")
    out.append("}  // namespace")
    out.append("")
    out.append("const Icon &get(uint8_t i) { return kIcons[i < COUNT ? i : 0]; }")
    out.append("")
    out.append("}  // namespace console_icons")
    out.append("")
    with open(OUT_CPP, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out))
    total = sum(s[2] for s in sizes)
    print("wrote %s, %d icons, %d bytes total" % (OUT_CPP, len(sizes), total))
    for name, size, n in sizes:
        print("  %s %dx%d %d bytes" % (name, size[0], size[1], n))


if __name__ == "__main__":
    main()
