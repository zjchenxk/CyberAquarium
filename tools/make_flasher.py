#!/usr/bin/env python3
"""组装 Windows 一键烧录工具（release/CyberAquarium-flasher + zip）。

用法：python tools/make_flasher.py
需要先 tools/pio.cmd run 编译出 .pio/build/esp32-s3-touch-lcd-1_54/*.bin。
esptool 独立版首次会自动下载到 build/flasher_vendor/（需要网络）。
"""

import os
import re
import shutil
import sys
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD_DIR = ROOT / ".pio" / "build" / "esp32-s3-touch-lcd-1_54"
TOOLS_DIR = ROOT / "tools" / "flasher"
RELEASE_DIR = ROOT / "release"
OUT_NAME = "CyberAquarium-flasher"

ESPTOOL_VERSION = "5.7.0"
ESPTOOL_URL = (
    f"https://github.com/espressif/esptool/releases/download/v{ESPTOOL_VERSION}/"
    f"esptool-v{ESPTOOL_VERSION}-windows-amd64.zip"
)
VENDOR_DIR = ROOT / "build" / "flasher_vendor"
ESPTOOL_DIR = VENDOR_DIR / "esptool_extract" / "esptool-windows-amd64"

PARTS = [
    ("bootloader.bin", 0x0),
    ("partitions.bin", 0x8000),
    ("firmware.bin", 0x20000),
]


def read_version():
    text = (ROOT / "include" / "config.h").read_text(encoding="utf-8")
    m = re.search(r'kFwVersion\s*=\s*"([^"]+)"', text)
    if not m:
        sys.exit("找不到 kFwVersion")
    return m.group(1)


def ensure_esptool():
    exe = ESPTOOL_DIR / "esptool.exe"
    if exe.exists():
        return exe
    zip_path = VENDOR_DIR / "esptool-win64.zip"
    if not zip_path.exists():
        VENDOR_DIR.mkdir(parents=True, exist_ok=True)
        print(f"下载 esptool v{ESPTOOL_VERSION} ...")
        urllib.request.urlretrieve(ESPTOOL_URL, zip_path)
    print("解压 esptool ...")
    with zipfile.ZipFile(zip_path) as zf:
        zf.extractall(VENDOR_DIR / "esptool_extract")
    if not exe.exists():
        sys.exit("esptool 解压后找不到 esptool.exe")
    return exe


def check_build():
    newest = 0.0
    for pattern in ("src/**/*", "include/**/*"):
        for p in (ROOT / pattern).rglob("*"):
            if p.is_file():
                newest = max(newest, p.stat().st_mtime)
    newest = max(newest, (ROOT / "partitions.csv").stat().st_mtime)
    for name, _ in PARTS:
        f = BUILD_DIR / name
        if not f.exists():
            sys.exit(f"缺少编译产物 {f}，请先运行 tools\\pio.cmd run")
        if f.stat().st_mtime < newest:
            print(f"警告：{name} 比源码旧，可能不是最新固件，建议先 tools\\pio.cmd run")


def write_text(path, text):
    # Windows PowerShell 5.1 / 旧版记事本需要 BOM 才能正确识别 UTF-8 中文
    path.write_text(text, encoding="utf-8-sig")


def build():
    version = read_version()
    check_build()
    esptool = ensure_esptool()

    out = RELEASE_DIR / OUT_NAME
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)

    shutil.copy2(esptool, out / "esptool.exe")
    lic = esptool.parent / "LICENSE"
    if lic.exists():
        shutil.copy2(lic, out / "esptool-LICENSE.txt")
    for name, _ in PARTS:
        shutil.copy2(BUILD_DIR / name, out / name)

    ps1 = (TOOLS_DIR / "flash_gui.ps1").read_text(encoding="utf-8").replace("__FW_VERSION__", version)
    write_text(out / "flash_gui.ps1", ps1)
    shutil.copy2(TOOLS_DIR / "flash.cmd", out / "一键烧录.cmd")
    readme = (TOOLS_DIR / "README.txt").read_text(encoding="utf-8").replace("__FW_VERSION__", version)
    write_text(out / "README.txt", readme)

    zip_path = RELEASE_DIR / f"{OUT_NAME}-v{version}.zip"
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as zf:
        for p in sorted(out.rglob("*")):
            zf.write(p, f"{OUT_NAME}/{p.relative_to(out).as_posix()}")

    total = sum(p.stat().st_size for p in out.rglob("*") if p.is_file())
    print(f"完成：{out}")
    print(f"      {zip_path}（{zip_path.stat().st_size / 1024 / 1024:.1f} MB，工具文件夹共 {total / 1024 / 1024:.1f} MB）")
    print(f"      固件版本 v{version}；烧录地址：" + ", ".join(f"{n}@{hex(a)}" for n, a in PARTS))


if __name__ == "__main__":
    build()
