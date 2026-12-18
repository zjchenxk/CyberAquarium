#!/usr/bin/env python3
"""把 assets/water-bubbling.mp3 解码成固件内嵌的 22050Hz 单声道 PCM 循环。

输出 src/board/bubble_pcm.{h,c}。处理流程：解码 -> 去直流 -> 首尾等功率交叉淡化成无缝循环 -> 峰值归一。
依赖：pip install miniaudio
用法：python tools/gen_bubble_audio.py [输入.mp3]
"""
import array
import math
import os
import sys

import miniaudio

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "assets", "water-bubbling.mp3")
OUT_C = os.path.join(ROOT, "src", "board", "bubble_pcm.c")
OUT_H = os.path.join(ROOT, "src", "board", "bubble_pcm.h")

SR = 22050
XFADE_S = 0.20
PEAK = 26000


def main():
    dec = miniaudio.decode_file(
        SRC, output_format=miniaudio.SampleFormat.SIGNED16, nchannels=1, sample_rate=SR
    )
    raw = array.array("h")
    raw.frombytes(bytes(dec.samples))
    n = len(raw)
    if n < SR // 2:
        sys.exit("audio too short")

    mean = sum(raw) / n
    src = [float(v) - mean for v in raw]

    x = int(XFADE_S * SR)
    m = n - x
    loop = [0.0] * m
    for i in range(m):
        if i < x:
            th = (i + 0.5) / x * (math.pi / 2.0)
            loop[i] = src[i] * math.sin(th) + src[m + i] * math.cos(th)
        else:
            loop[i] = src[i]

    peak = max(abs(v) for v in loop)
    scale = PEAK / peak if peak > 0 else 1.0
    pcm = [max(-32768, min(32767, int(round(v * scale)))) for v in loop]
    length = len(pcm)

    with open(OUT_H, "w", encoding="utf-8", newline="\n") as f:
        f.write(
            "#pragma once\n"
            "// 由 tools/gen_bubble_audio.py 从 assets/water-bubbling.mp3 生成，勿手改。\n"
            "#include <stdint.h>\n\n"
            "extern const int16_t kBubblePcm[];\n"
            "extern const uint32_t kBubblePcmLen;\n"
        )

    with open(OUT_C, "w", encoding="utf-8", newline="\n") as f:
        f.write(
            '#include "board/bubble_pcm.h"\n\n'
            "// 实录水泡冒泡声：22050Hz 单声道 16bit，已做首尾交叉淡化可无缝循环。\n"
            f"const uint32_t kBubblePcmLen = {length};\n"
            f"const int16_t kBubblePcm[{length}] = {{\n"
        )
        for i in range(0, length, 16):
            f.write(",".join(str(v) for v in pcm[i : i + 16]) + ",\n")
        f.write("};\n")

    print(f"decoded {n} frames ({n / SR:.2f}s) -> loop {length} frames ({length / SR:.2f}s), peak {PEAK}")


if __name__ == "__main__":
    main()
