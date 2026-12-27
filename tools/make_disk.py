#!/usr/bin/env python3
"""Packs the setup page into the read-only FAT12 drive the device shows in setup mode.

    python tools/make_disk.py web/config.html OUTPUT_DIR [FPKEYAPP.EXE]

Writes disk_image.h (for the firmware), setup.html (the exact page, with its
security policy filled in) and disk.img (for testing).
"""
import base64
import hashlib
import pathlib
import re
import struct
import sys

SECTORS = 256
README = """Fingerprint Key

Open SETUP.HTM in Microsoft Edge or Google Chrome to set up the device.
This drive is read-only. It never contains your passwords.
"""
APP_README = """
Optional: FPKEYAPP.EXE installs the desktop app. With it, the device only types
into password fields. It asks before it installs anything.
"""


def pack_page(src):
    html = src.read_text(encoding="utf-8").replace("\r\n", "\n")
    for tag, mark in (("script", "%SCRIPT_HASH%"), ("style", "%STYLE_HASH%")):
        body = re.search(rf"<{tag}>(.*?)</{tag}>", html, re.S).group(1)
        digest = base64.b64encode(hashlib.sha256(body.encode()).digest()).decode()
        assert html.count(mark) == 1
        html = html.replace(mark, f"'sha256-{digest}'")
    return html.encode()


def dirent(name, attr, cluster, size):
    # Fixed date (2026-01-01) keeps builds reproducible.
    date = (2026 - 1980) << 9 | 1 << 5 | 1
    return struct.pack("<11sBBBHHHHHHHI", name, attr, 0, 0, 0, date, date, 0, 0, date, cluster, size)


def build(files):
    boot = struct.pack("<3s8sHBHBHHBHHHIIBBBI11s8s", b"\xEB\x3C\x90", b"MSDOS5.0", 512, 1, 1, 1, 16,
                       SECTORS, 0xF8, 1, 1, 1, 0, 0, 0x80, 0, 0x29, 0x46504B31, b"FPKEY SETUP", b"FAT12   ")
    boot = boot.ljust(510, b"\0") + b"\x55\xAA"
    fat = [0xFF8, 0xFFF]
    root = dirent(b"FPKEY SETUP", 0x08, 0, 0)
    data = b""
    for name, body in files:
        n = (len(body) + 511) // 512
        first = len(fat)
        fat += [first + i + 1 for i in range(n - 1)] + [0xFFF]
        root += dirent(name, 0x01, first, len(body))
        data += body.ljust(n * 512, b"\0")
    if len(fat) > SECTORS - 3 or len(fat) > 341:
        sys.exit("the files are too large for the drive")
    fat += [0] * (len(fat) % 2)
    packed = b"".join(struct.pack("<I", a | b << 12)[:3] for a, b in zip(fat[::2], fat[1::2]))
    return boot + packed.ljust(512, b"\0") + root.ljust(512, b"\0") + data


def main():
    src, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    page = pack_page(src)
    app = pathlib.Path(sys.argv[3]).read_bytes() if len(sys.argv) > 3 else b""
    readme = README + (APP_README if app else "")
    files = [(b"SETUP   HTM", page), (b"README  TXT", readme.replace("\n", "\r\n").encode())]
    if app:
        if app[:2] != b"MZ":
            sys.exit("the desktop app is not a Windows program")
        files.append((b"FPKEYAPPEXE", app))
    image = build(files)
    out.mkdir(parents=True, exist_ok=True)
    (out / "setup.html").write_bytes(page)
    (out / "disk.img").write_bytes(image.ljust(SECTORS * 512, b"\0"))
    rows = "\n".join(",".join(map(str, image[i:i + 32])) + "," for i in range(0, len(image), 32))
    (out / "disk_image.h").write_text(
        f"#pragma once\n#include <stdint.h>\n#define DISK_SECTORS {SECTORS}\n"
        f"static const uint8_t disk_image[] = {{\n{rows}\n}};\n", newline="\n")
    print(f"setup page {len(page)} bytes, desktop app {len(app)} bytes, drive image {len(image)} bytes")


if __name__ == "__main__":
    main()
