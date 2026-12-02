"""HOME banner from the existing original-art icon; no external image packages."""
from pathlib import Path
import struct
import wave
import zlib

ROOT = Path(__file__).resolve().parents[1]


def make_banner(icon):
    assert icon[:8] == b"\x89PNG\r\n\x1a\n"
    assert struct.unpack_from(">II", icon, 16) == (48, 48)
    pos, compressed = 8, bytearray()
    while pos < len(icon):
        size = struct.unpack_from(">I", icon, pos)[0]
        if icon[pos+4:pos+8] == b"IDAT":
            compressed.extend(icon[pos+8:pos+8+size])
        pos += size+12
    rows = zlib.decompress(compressed)
    assert len(rows) == 48*145 and all(rows[y*145] == 0 for y in range(48))
    raster = []
    for y in range(128):
        row = bytearray(b"\0")
        for x in range(256):
            if 80 <= x < 176 and 16 <= y < 112:
                at = ((y-16)//2)*145+1+((x-80)//2)*3
                row.extend(rows[at:at+3])
            else:
                row.extend((45, 68, 87))
        raster.append(row)

    def chunk(kind, data):
        return struct.pack(">I", len(data))+kind+data+struct.pack(">I", zlib.crc32(kind+data))
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">II5B", 256, 128, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"".join(raster), 9))+chunk(b"IEND", b""))


if __name__ == "__main__":
    output = ROOT/"build/cia"
    output.mkdir(parents=True, exist_ok=True)
    (output/"banner.png").write_bytes(make_banner((ROOT/"platform/3ds/assets/launcher-icon.png").read_bytes()))
    with wave.open(str(output/"silence.wav"), "wb") as wav:
        wav.setparams((1, 2, 22050, 22050, "NONE", "not compressed"))
        wav.writeframes(b"\0"*(22050*2))
