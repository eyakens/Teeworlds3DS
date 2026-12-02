"""Check IVFC hash levels and every embedded asset of our standalone CIA."""
import argparse
import json
from pathlib import Path
import struct
from verify_cia import verify, digest, align

ROOT = Path(__file__).resolve().parents[1]


def read_romfs(ncch):
    offset, units, hash_units = struct.unpack_from("<III", ncch, 0x1B0)
    assert offset and units and hash_units
    rom = ncch[offset*512:(offset+units)*512]
    assert digest(rom[:hash_units*512]) == ncch[0x1E0:0x200]
    assert rom[:4] == b"IVFC" and struct.unpack_from("<I", rom, 4)[0] == 0x10000
    master_size = struct.unpack_from("<I", rom, 8)[0]
    levels = [struct.unpack_from("<QQII", rom, 0xC+i*24) for i in range(3)]
    assert all(9 <= level[2] <= 16 for level in levels)
    assert struct.unpack_from("<I", rom, 0x54)[0] == 0x5C
    data_at = align(0x60+master_size, 1 << levels[2][2])
    hash_at = align(data_at+levels[2][1], 1 << levels[0][2])
    blocks = [rom[hash_at+level[0]:hash_at+level[0]+level[1]] for level in levels[:2]]
    blocks.append(rom[data_at:data_at+levels[2][1]])
    parents = [rom[0x60:0x60+master_size], blocks[0], blocks[1]]
    for level, payload, parent in zip(levels, blocks, parents):
        assert len(payload) == level[1]
        block_size = 1 << level[2]
        assert len(parent) == ((len(payload)+block_size-1)//block_size)*32
        for i, at in enumerate(range(0, len(payload), block_size)):
            assert digest(payload[at:at+block_size].ljust(block_size, b"\0")) == parent[i*32:i*32+32]
    return read_level3(blocks[2])


def read_level3(level3):
    header_size, dh_at, dh_size, dirs_at, dirs_size, fh_at, fh_size, files_at, files_size, data_offset = struct.unpack_from("<10I", level3)
    assert header_size == 40 and data_offset <= len(level3)
    directories = level3[dirs_at:dirs_at+dirs_size]
    table = level3[files_at:files_at+files_size]
    result, visited_dirs, visited_files = {}, set(), set()
    none = 0xFFFFFFFF

    def name_at(buffer, at, size):
        assert size % 2 == 0 and at+size <= len(buffer)
        name = buffer[at:at+size].decode("utf-16-le")
        assert name not in (".", "..") and not any(c in name for c in "/\\:\0")
        return name

    def walk(at, prefix):
        assert at not in visited_dirs and at+24 <= len(directories)
        visited_dirs.add(at)
        _, sibling, child_dir, child_file, _, size = struct.unpack_from("<6I", directories, at)
        name = name_at(directories, at+24, size)
        path = prefix+name+"/" if name else prefix
        while child_file != none:
            assert child_file not in visited_files and child_file+32 <= len(table)
            visited_files.add(child_file)
            parent, following, start, length, _, size = struct.unpack_from("<IIQQII", table, child_file)
            assert parent == at
            filename = path+name_at(table, child_file+32, size)
            payload = level3[data_offset+start:data_offset+start+length]
            assert len(payload) == length and filename not in result
            result[filename] = payload
            child_file = following
        while child_dir != none:
            assert struct.unpack_from("<I", directories, child_dir)[0] == at
            child_dir = walk(child_dir, path)
        return sibling

    walk(0, "")
    return result


def verify_assets(path, expected_manifest):
    container, ncch = verify(path)
    files = read_romfs(ncch)
    embedded = json.loads(files["assets-manifest.json"])
    expected = json.loads(Path(expected_manifest).read_text())
    assert embedded["files_sha256"] == expected["files_sha256"]
    assert embedded["original_assets_verified"] == expected["original_assets_verified"] == 659
    assert set(files) == set(embedded["files_sha256"]) | {"assets-manifest.json"}
    for name, sha in embedded["files_sha256"].items():
        assert digest(files[name]).hex() == sha, name
    assert len([name for name in files if name.startswith("data/")]) == 659
    assert "defaults/autoexec.cfg" in files and "defaults/native/ddnet-entities.png" in files
    assert not any(name.startswith("user/") or "dspfirm.cdc" in name for name in files)
    return dict(**container, ncch_sha256=digest(ncch).hex(), romfs_files=len(files),
                original_assets_verified=659, ivfc_hash_levels_verified=True,
                embedded_files_verified=True, external_data_required=False)


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("cia", type=Path)
    p.add_argument("--manifest", type=Path, default=ROOT/"build/cia-standalone/romfs-manifest.json")
    p.add_argument("--output", type=Path, default=ROOT/"docs/testing/romfs-assets.json")
    args = p.parse_args()
    report = verify_assets(args.cia, args.manifest)
    args.output.write_text(json.dumps(report, indent=2)+"\n")
    print(json.dumps(report, indent=2))
