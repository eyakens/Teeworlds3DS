"""Verify our unencrypted single-content CIA, including its exact tested ELF code."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1]
TITLE_ID = 0x000400000F7E5100


def digest(data):
    return hashlib.sha256(data).digest()


def align(value, unit=64):
    return (value+unit-1)//unit*unit


def signature_body(data):
    kind = struct.unpack_from(">I", data)[0]
    assert kind in (0x10001, 0x10004), hex(kind)
    return 0x140  # RSA-2048 signature and signature padding


def verify(path, elf_path=None, icon_path=None, banner_path=None):
    folder = Path(path).parent
    elf_path = elf_path or (folder/"reference.elf" if (folder/"reference.elf").exists() else ROOT/"teeworlds.elf")
    icon_path = icon_path or ROOT/"teeworlds.smdh"
    banner_path = banner_path or (folder/"banner.bnr" if (folder/"banner.bnr").exists() else ROOT/"build/cia/banner.bnr")
    data = Path(path).read_bytes()
    header, kind, version, cert_size, ticket_size, tmd_size, meta_size, content_size = struct.unpack_from("<IHHIIIIQ", data)
    assert header == 0x2020 and kind == 0 and version == 0
    ticket_at = align(header)+align(cert_size)
    tmd_at = ticket_at+align(ticket_size)
    content_at = tmd_at+align(tmd_size)
    assert len(data) == content_at+align(content_size)+meta_size
    assert data[0x20] == 0x80 and not any(data[0x21:header]), "Exactly content index 0 must be included"
    ticket = data[ticket_at:ticket_at+ticket_size]
    assert struct.unpack_from(">Q", ticket, signature_body(ticket)+0x9C)[0] == TITLE_ID
    tmd = data[tmd_at:tmd_at+tmd_size]
    body = signature_body(tmd)
    title_version = struct.unpack_from(">H", tmd, body+0x9C)[0]
    assert struct.unpack_from(">Q", tmd, body+0x4C)[0] == TITLE_ID
    assert struct.unpack_from(">H", tmd, body+0x9E)[0] == 1
    info = tmd[body+0xC4:body+0xC4+0x900]
    assert digest(info) == tmd[body+0xA4:body+0xC4]
    chunks = tmd[body+0x9C4:]
    assert len(chunks) == 48
    assert digest(chunks) == info[4:36]
    content_id, index, flags, size = struct.unpack_from(">IHHQ", chunks)
    assert index == 0 and flags & 1 == 0 and size == content_size
    ncch = data[content_at:content_at+content_size]
    assert digest(ncch) == chunks[16:48]
    assert ncch[0x100:0x104] == b"NCCH"
    assert struct.unpack_from("<I", ncch, 0x104)[0]*512 == len(ncch)
    assert struct.unpack_from("<Q", ncch, 0x118)[0] == TITLE_ID
    assert ncch[0x150:0x160].rstrip(b"\0") == b"CTR-P-TW3D"
    assert ncch[0x18F] & 4, "NCCH must be unencrypted homebrew"
    exheader_size = struct.unpack_from("<I", ncch, 0x180)[0]
    assert exheader_size == 0x400
    exheader = ncch[0x200:0x200+exheader_size]
    assert digest(exheader) == ncch[0x160:0x180]
    assert exheader[:8].rstrip(b"\0") == b"TW3DS"
    assert not exheader[0xD] & 1, "Code is intentionally uncompressed for byte verification"
    assert struct.unpack_from("<I", exheader, 0x1C)[0] == 512*1024
    assert struct.unpack_from("<Q", exheader, 0x200)[0] == TITLE_ID
    assert exheader[0x20F] == 0x30, "Application priority must be in the native 0x18..0x3f range"
    services = {exheader[at:at+8].rstrip(b"\0").decode("ascii") for at in range(0x250, 0x350, 8)}-{""}
    required = {"APT:U", "fs:USER", "gsp::Gpu", "hid:USER", "dsp::DSP",
                "soc:U", "ps:ps", "ptm:sysm", "ir:rst"}
    assert required <= services, required-services
    offset, units, hash_units = struct.unpack_from("<III", ncch, 0x1A0)
    exefs = ncch[offset*512:(offset+units)*512]
    assert digest(exefs[:hash_units*512]) == ncch[0x1C0:0x1E0]
    files = {}
    for i in range(10):
        name = exefs[i*16:i*16+8].rstrip(b"\0").decode("ascii")
        if not name:
            continue
        at, length = struct.unpack_from("<II", exefs, i*16+8)
        payload = exefs[512+at:512+at+length]
        assert len(payload) == length and name not in files
        assert digest(payload) == exefs[0x1E0-i*32:0x200-i*32]
        files[name] = payload
    assert set(files) == {".code", "banner", "icon"}
    assert files["icon"] == icon_path.read_bytes()
    assert files["banner"] == banner_path.read_bytes()
    smdh = files["icon"]
    assert smdh[:4] == b"SMDH"
    author = smdh[8+0x200+0x180:8+0x400].decode("utf-16-le").split("\0")[0]
    assert author == "eyakens"

    elf = elf_path.read_bytes()
    assert elf[:7] == b"\x7fELF\x01\x01\x01" and struct.unpack_from("<H", elf, 18)[0] == 40
    ph_at = struct.unpack_from("<I", elf, 28)[0]
    ph_size, ph_count = struct.unpack_from("<HH", elf, 42)
    segments = {}
    for i in range(ph_count):
        typ, at, address, _, length, memsize, _, _ = struct.unpack_from("<8I", elf, ph_at+i*ph_size)
        if typ == 1:
            segments[address] = elf[at:at+length]
    assert len(segments) == 3
    code_at = 0
    for at in (0x10, 0x20, 0x30):
        address, pages, length = struct.unpack_from("<III", exheader, at)
        segment = segments[address]
        assert len(segment) == length
        assert files[".code"][code_at:code_at+length] == segment
        assert not any(files[".code"][code_at+length:code_at+pages*4096])
        code_at += pages*4096
    assert code_at == len(files[".code"])
    report = dict(cia_sha256=digest(data).hex(), elf_sha256=digest(elf).hex(),
                  title_id=f"{TITLE_ID:016X}", content_id=content_id, hbl_author=author,
                  title_version=title_version,
                  version=f"{title_version >> 10}.{(title_version >> 4) & 63}.{title_version & 15}",
                  executable_matches_elf=True, ncch_exefs_tmd_hashes_verified=True,
                  services=sorted(services), physical_install_tested=False,
                  retail_signatures_verified=False)
    return report, ncch


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("cia", type=Path)
    p.add_argument("--output", type=Path)
    p.add_argument("--extract-cxi", type=Path)
    args = p.parse_args()
    report, ncch = verify(args.cia)
    if args.extract_cxi:
        args.extract_cxi.parent.mkdir(parents=True, exist_ok=True)
        args.extract_cxi.write_bytes(ncch)
    text = json.dumps(report, indent=2)+"\n"
    if args.output:
        args.output.write_text(text)
    print(text)
