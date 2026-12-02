"""Portable public CIA builder. Requires independently installed homebrew tools."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--makerom", default=shutil.which("makerom"))
    p.add_argument("--bannertool", default=shutil.which("bannertool"))
    args = p.parse_args()
    if not args.makerom or not args.bannertool:
        p.error("Install MakeROM and bannertool on PATH or supply their paths")
    sdk = Path(os.environ["DEVKITPRO"])
    tool = sdk/"tools/bin/3dsxtool"
    if not tool.exists() and tool.with_suffix(".exe").exists():
        tool = tool.with_suffix(".exe")
    version = json.loads((ROOT/"release.json").read_text())["version"]
    major, minor, micro = map(int, version.split("."))
    assert 0 <= major < 64 and 0 <= minor < 64 and 0 <= micro < 16
    out = ROOT/"build/cia-standalone"
    out.mkdir(parents=True, exist_ok=True)

    def run(*cmd):
        subprocess.run(list(map(str, cmd)), cwd=ROOT, check=True)

    run(tool, "teeworlds.elf", out/"reference.3dsx", "--smdh=teeworlds.smdh")
    assert (out/"reference.3dsx").read_bytes() == (ROOT/"teeworlds.3dsx").read_bytes(), "ELF/3DSX mismatch"
    shutil.copy2(ROOT/"teeworlds.elf", out/"reference.elf")
    run(sys.executable, "tools/prepare_romfs.py")
    manifest = json.loads((out/"romfs-manifest.json").read_text())
    spec = (ROOT/"platform/3ds/teeworlds.rsf").read_text()
    spec += '\nRomFs:\n  RootPath: "'+manifest["staging"]+'"\n'
    (out/"teeworlds.rsf").write_text(spec)
    run(sys.executable, "tools/make_cia_banner.py")
    run(args.bannertool, "makebanner", "-i", "build/cia/banner.png",
        "-a", "build/cia/silence.wav", "-o", out/"banner.bnr")
    run(args.makerom, "-f", "cia", "-o", out/"teeworlds-standalone.cia",
        "-rsf", out/"teeworlds.rsf", "-elf", "teeworlds.elf", "-icon", "teeworlds.smdh",
        "-banner", out/"banner.bnr", "-target", "t",
        "-ver", (major << 10) | (minor << 4) | micro)
    run(sys.executable, "tools/verify_cia.py", out/"teeworlds-standalone.cia",
        "--output", out/"container-verification.json", "--extract-cxi", out/"teeworlds.cxi")
    checked = json.loads((out/"container-verification.json").read_text())
    assert checked["version"] == version
    run(sys.executable, "tools/verify_romfs.py", out/"teeworlds-standalone.cia",
        "--output", out/"assets-verification.json")
    evidence = dict(version=version, makerom_sha256=hashlib.sha256(Path(args.makerom).read_bytes()).hexdigest(),
                    bannertool_sha256=hashlib.sha256(Path(args.bannertool).read_bytes()).hexdigest(),
                    physical_install_tested=False)
    (out/"public-build.json").write_text(json.dumps(evidence, indent=2)+"\n")


if __name__ == "__main__":
    main()
