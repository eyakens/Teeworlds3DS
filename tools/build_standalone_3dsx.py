"""Build a single-file HBL application with the same immutable resources as CIA."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
from prepare_romfs import prepare
from verify_standalone_3dsx import verify

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--elf", type=Path, default=ROOT/"teeworlds.elf")
    parser.add_argument("--smdh", type=Path, default=ROOT/"teeworlds.smdh")
    args = parser.parse_args()
    out = ROOT/"build/3dsx-standalone"
    out.mkdir(parents=True, exist_ok=True)
    release = json.loads((ROOT/"release.json").read_text())
    manifest = prepare(output=out)
    tool = Path(os.environ["DEVKITPRO"])/"tools/bin/3dsxtool"
    if not tool.exists() and tool.with_suffix(".exe").exists():
        tool = tool.with_suffix(".exe")
    target = out/f"teeworlds-3ds-{release['version']}-standalone.3dsx"
    base = out/"reference.3dsx"
    common = [str(tool), str(args.elf)]
    subprocess.run(common+[str(base), "--smdh="+str(args.smdh)], cwd=ROOT, check=True)
    subprocess.run(common+[str(target), "--smdh="+str(args.smdh),
                           "--romfs="+manifest["staging"]], cwd=ROOT, check=True)
    shutil.copy2(args.elf, out/"reference.elf")
    shutil.copy2(args.smdh, out/"reference.smdh")
    result = verify(target, base, args.smdh, out/"romfs-manifest.json")
    result["version"] = release["version"]
    (out/"verification.json").write_text(json.dumps(result, indent=2)+"\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
