"""Stage verified original assets/defaults/licenses in a new, private RomFS tree."""
from pathlib import Path
import hashlib
import json
import os
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def prepare(output=None):
    files = {}
    original_assets = 0
    data_root = ROOT/"upstream/teeworlds-0.7.5-src/datasrc"
    with zipfile.ZipFile(ROOT/"teeworlds-0.7.5-src.zip") as original:
        for path in sorted(data_root.rglob("*")):
            if not path.is_file() or path.suffix in (".py", ".pyc") or "__pycache__" in path.parts:
                continue
            name = path.relative_to(data_root).as_posix()
            payload = path.read_bytes()
            assert original.read("teeworlds-0.7.5-src/datasrc/"+name) == payload, name
            files["data/"+name] = payload
            original_assets += 1
    assert original_assets == 659
    for path in sorted((ROOT/"config").rglob("*")):
        if path.is_file():
            files["defaults/"+path.relative_to(ROOT/"config").as_posix()] = path.read_bytes()
    sdk = Path(os.environ.get("DEVKITPRO", "/opt/devkitpro"))/"portlibs/3ds/licenses"
    assert sdk.is_dir(), "Missing SDK license directory"
    for path in sorted(sdk.rglob("*")):
        if path.is_file():
            files["licenses/"+path.relative_to(sdk).as_posix()] = path.read_bytes()
    files["LICENSE-teeworlds.txt"] = (ROOT/"upstream/teeworlds-0.7.5-src/license.txt").read_bytes()
    files["THIRD_PARTY.md"] = (ROOT/"THIRD_PARTY.md").read_bytes()
    files["LICENSE-port-MIT.txt"] = (ROOT/"LICENSE").read_bytes()
    files["LICENSE_SCOPE.md"] = (ROOT/"LICENSE_SCOPE.md").read_bytes()
    files["CIA_ASSETS_NOTICE.md"] = (ROOT/"platform/3ds/assets/CIA_ASSETS_NOTICE.md").read_bytes()
    files["licenses/bannertool.txt"] = (ROOT/"platform/3ds/assets/LICENSE-bannertool.txt").read_bytes()
    external = ROOT/"upstream/teeworlds-0.7.5-src/src/engine/external"
    for name, source in (("wavpack.txt", "wavpack/license.txt"), ("json-parser.c", "json-parser/json.c"), ("md5.c", "md5/md5.c")):
        files["licenses/"+name] = (external/source).read_bytes()
    assert "data/mapres/bg_cloud1.png" in files and "defaults/autoexec.cfg" in files
    assert not any(name.startswith("user/") or "dspfirm.cdc" in name for name in files)
    manifest = dict(original_assets_verified=original_assets,
                    files_sha256={name: hashlib.sha256(payload).hexdigest() for name, payload in sorted(files.items())})
    staged = Path(tempfile.mkdtemp(prefix="romfs-", dir=ROOT/"build"))
    for name, payload in files.items():
        path = staged/name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(payload)
    (staged/"assets-manifest.json").write_text(json.dumps(manifest, indent=2)+"\n")
    out = Path(output) if output is not None else ROOT/"build/cia-standalone"
    out.mkdir(parents=True, exist_ok=True)
    result = dict(staging=staged.relative_to(ROOT).as_posix(), **manifest)
    (out/"romfs-manifest.json").write_text(json.dumps(result, indent=2)+"\n")
    print(json.dumps(dict(staging=result["staging"], files=len(files), original_assets_verified=original_assets), indent=2))
    return result


if __name__ == "__main__":
    prepare()
