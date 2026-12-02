"""Extract the original 48px Teeworlds ICO art into an opaque HBL PNG (stdlib only)."""
from pathlib import Path
import struct
import zlib

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "upstream/teeworlds-0.7.5-src/other/icons/teeworlds.ico"
OUTPUT = ROOT / "platform/3ds/assets/launcher-icon.png"


def icon_png(data):
    reserved, kind, count = struct.unpack_from("<3H", data)
    assert reserved == 0 and kind == 1
    for i in range(count):
        w, h, _, _, _, bits, size, offset = struct.unpack_from("<4B2H2I", data, 6 + i * 16)
        if (w, h, bits) != (48, 48, 32):
            continue
        dib = data[offset:offset + size]
        header, width, height, planes, depth, compression = struct.unpack_from("<IiiHHI", dib)
        assert header == 40 and width == 48 and height == 96 and planes == 1 and depth == 32 and compression == 0
        rows = []
        for y in range(48):
            row = bytearray()
            for x in range(48):
                b, g, r, a = dib[header + ((47 - y) * 48 + x) * 4:header + ((47 - y) * 48 + x) * 4 + 4]
                # SMDH is RGB565: composite transparent ICO pixels explicitly.
                row.extend((c * a + bg * (255 - a) + 127) // 255 for c, bg in zip((r, g, b), (45, 68, 87)))
            rows.append(b"\0" + row)

        def chunk(name, body):
            return struct.pack(">I", len(body)) + name + body + struct.pack(">I", zlib.crc32(name + body))

        return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B", 48, 48, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b""))
    raise ValueError("Original ICO has no 48x48 32-bit image")


if __name__ == "__main__":
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    OUTPUT.write_bytes(icon_png(SOURCE.read_bytes()))
    print(f"Created original-art launcher icon: {OUTPUT}")
