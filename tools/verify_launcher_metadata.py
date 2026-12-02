"""Verify external/embedded SMDH and all 48px icon pixels against the source PNG."""
from pathlib import Path
import argparse
import hashlib
import json
import struct
import zlib

ROOT = Path(__file__).resolve().parents[1]


def verify(root=ROOT):
    smdh = (root / "teeworlds.smdh").read_bytes()
    binary = (root / "teeworlds.3dsx").read_bytes()
    assert smdh[:4] == b"SMDH" and len(smdh) == 0x36c0
    assert binary[:4] == b"3DSX" and struct.unpack_from("<H", binary, 4)[0] >= 0x2c
    offset, size = struct.unpack_from("<II", binary, 0x20)
    assert size == len(smdh) and binary[offset:offset + size] == smdh
    title = smdh[8 + 0x200:8 + 0x200 + 0x80].decode("utf-16-le").split("\0")[0]
    assert title == "Teeworlds 3DS"
    author = smdh[8 + 0x200 + 0x180:8 + 0x200 + 0x200].decode("utf-16-le").split("\0")[0]
    png = (root / "platform/3ds/assets/launcher-icon.png").read_bytes()
    assert struct.unpack_from(">II", png, 16) == (48, 48)
    pos, compressed = 8, bytearray()
    while pos < len(png):
        length = struct.unpack_from(">I", png, pos)[0]
        if png[pos + 4:pos + 8] == b"IDAT":
            compressed.extend(png[pos + 8:pos + 8 + length])
        pos += length + 12
    raw = zlib.decompress(compressed)
    assert len(raw) == 48 * 145 and all(raw[y * 145] == 0 for y in range(48))
    colors = set()
    for y in range(48):
        for x in range(48):
            r, g, b = raw[y * 145 + 1 + x * 3:y * 145 + 4 + x * 3]
            expected = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            morton = ((x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3))
            index = ((y // 8) * 6 + x // 8) * 64 + morton
            actual = struct.unpack_from("<H", smdh, 0x24c0 + index * 2)[0]
            assert actual == expected, (x, y, hex(expected), hex(actual))
            colors.add(actual)
    assert len(colors) > 32
    return dict(binary_sha256=hashlib.sha256(binary).hexdigest(), smdh_sha256=hashlib.sha256(smdh).hexdigest(),
                title=title, author=author, embedded_smdh_matches=True, large_icon_pixels_verified=48 * 48,
                icon_unique_colors=len(colors), real_homebrew_launcher_tested=False)


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--output", type=Path)
    args = p.parse_args()
    result = verify()
    text = json.dumps(result, indent=2) + "\n"
    if args.output:
        args.output.write_text(text)
    print(text)
