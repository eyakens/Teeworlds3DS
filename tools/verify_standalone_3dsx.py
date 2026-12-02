"""Verify embedded 3DSX metadata, unchanged executable bytes and every RomFS file."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from verify_romfs import read_level3

ROOT = Path(__file__).resolve().parents[1]


def verify(path, base, smdh, manifest):
    data = Path(path).read_bytes()
    reference = Path(base).read_bytes()
    assert data[:4] == reference[:4] == b"3DSX"
    assert struct.unpack_from("<H", data, 4)[0] == 0x2c
    meta_at, meta_size, rom_at = struct.unpack_from("<3I", data, 0x20)
    assert rom_at >= len(reference) and rom_at % 16 == 0 and rom_at < len(data)
    assert data[:0x28] == reference[:0x28]
    assert data[0x2c:len(reference)] == reference[0x2c:], "Executable/relocations or metadata changed"
    assert not any(data[len(reference):rom_at]), "Unexpected data before RomFS"
    assert struct.unpack_from("<I", reference, 0x28)[0] == 0
    icon = Path(smdh).read_bytes()
    assert meta_size == len(icon) and data[meta_at:meta_at+meta_size] == icon
    author = icon[8+0x200+0x180:8+0x200+0x200].decode("utf-16-le").split("\0")[0]
    assert author == "eyakens"
    # 3DSX embeds the RomFS level-3 filesystem directly, without CIA IVFC layers.
    files = read_level3(data[rom_at:])
    expected = json.loads(Path(manifest).read_text())
    assert set(files) == set(expected["files_sha256"]) | {"assets-manifest.json"}
    embedded = json.loads(files["assets-manifest.json"])
    assert embedded["files_sha256"] == expected["files_sha256"]
    for name, wanted in expected["files_sha256"].items():
        assert hashlib.sha256(files[name]).hexdigest() == wanted, name
    assert len([n for n in files if n.startswith("data/")]) == expected["original_assets_verified"] == 659
    assert "defaults/autoexec.cfg" in files and "defaults/native/ddnet-entities.png" in files
    assert not any(n.startswith("user/") or "dspfirm.cdc" in n for n in files)
    return dict(binary_sha256=hashlib.sha256(data).hexdigest(),
                base_3dsx_sha256=hashlib.sha256(reference).hexdigest(),
                original_assets_verified=659, embedded_files_verified=len(files),
                executable_and_relocations_unchanged=True, embedded_smdh_verified=True,
                port_author=author, external_data_required=False, real_hardware_tested=False)


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("binary", type=Path)
    p.add_argument("--base", type=Path, required=True)
    p.add_argument("--smdh", type=Path, default=ROOT/"teeworlds.smdh")
    p.add_argument("--manifest", type=Path, required=True)
    p.add_argument("--output", type=Path)
    args = p.parse_args()
    result = verify(args.binary, args.base, args.smdh, args.manifest)
    if args.output:
        args.output.write_text(json.dumps(result, indent=2)+"\n")
    print(json.dumps(result, indent=2))
