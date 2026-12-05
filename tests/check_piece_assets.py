#!/usr/bin/env python3
"""Validate bundled RGBA PNGs and an offline copy without third-party modules."""
from pathlib import Path
import shutil
import struct
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
THEME = ROOT / "assets/pieces/cburnett"
expected = {
    "standard": {f"{side}{p}.png" for side in "wb" for p in "KQRBNP"},
    "fairy": {f"{side}{p}.png" for side in "wb" for p in ("Amazon", "Archbishop", "Chancellor")},
    "shogi": {f"{side}{p}.png" for side in "01" for p in
              ("FU", "KY", "KE", "GI", "KI", "KA", "HI", "GY", "OU", "TO", "NY", "NK", "NG", "UM", "RY")},
    "xiangqi": {f"{side}_{p}.png" for side in ("red", "black") for p in
                ("advisor", "cannon", "chariot", "elephant", "horse", "king", "pawn")},
}


def check_png(path):
    raw = path.read_bytes()
    assert raw[:8] == b"\x89PNG\r\n\x1a\n", path
    chunks = []
    offset = 8
    while offset < len(raw):
        size = int.from_bytes(raw[offset:offset + 4], "big")
        name = raw[offset + 4:offset + 8]
        payload = raw[offset + 8:offset + 8 + size]
        crc = int.from_bytes(raw[offset + 8 + size:offset + 12 + size], "big")
        assert zlib.crc32(name + payload) == crc, path
        chunks.append((name, payload))
        offset += 12 + size
    assert offset == len(raw) and chunks[-1][0] == b"IEND", path
    width, height, depth, colour, compression, filtering, interlace = struct.unpack(">IIBBBBB", chunks[0][1])
    assert (width, height, depth, colour, compression, filtering, interlace) == (256, 256, 8, 6, 0, 0, 0), path
    data = zlib.decompress(b"".join(payload for name, payload in chunks if name == b"IDAT"))
    assert len(data) == height * (1 + width * 4), path
    prev = bytearray(width * 4)
    has_clear = has_opaque = False
    for y in range(height):
        start = y * (1 + width * 4)
        mode = data[start]
        scan = bytearray(data[start + 1:start + 1 + width * 4])
        assert mode in range(5), path
        for i in range(len(scan)):
            left = scan[i - 4] if i >= 4 else 0
            up = prev[i]
            upper_left = prev[i - 4] if i >= 4 else 0
            if mode == 1:
                v = left
            elif mode == 2:
                v = up
            elif mode == 3:
                v = (left + up) // 2
            elif mode == 4:
                p = left + up - upper_left
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - upper_left)
                v = left if pa <= pb and pa <= pc else up if pb <= pc else upper_left
            else:
                v = 0
            scan[i] = (scan[i] + v) & 255
        alphas = scan[3::4]
        has_clear |= 0 in alphas
        has_opaque |= 255 in alphas
        prev = scan
    assert has_clear and has_opaque, path


def check_theme(theme):
    for directory, names in expected.items():
        assert {p.name for p in (theme / directory).glob("*.png")} == names
        for name in names:
            check_png(theme / directory / name)
    for directory in ("standard", "shogi", "xiangqi"):
        assert len(list((theme / "source" / directory).glob("*.svg"))) == len(expected[directory])
    for license_name in ("GPL-2.0-or-later", "CC-BY-4.0", "CC-BY-SA-3.0"):
        assert (theme / "licenses" / (license_name + ".txt")).stat().st_size > 1000
    assert (theme / "README.md").is_file()


check_theme(THEME)
# Simulate the directory copy made by build-windows.cmd, not execution of .cmd.
with tempfile.TemporaryDirectory() as tmp:
    staged = Path(tmp) / "assets/pieces/cburnett"
    shutil.copytree(THEME, staged)
    check_theme(staged)
print("All 62 bundled and staged PNGs, sources, and licenses validated")
