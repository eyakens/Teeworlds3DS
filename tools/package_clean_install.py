"""Build a fresh full archive from known inputs; never merge old SD staging."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import zipfile
from verify_launcher_metadata import verify

ROOT = Path(__file__).resolve().parents[1]
PREFIX = "3ds/teeworlds/"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--tested-report", type=Path, default=ROOT / "docs/testing/chat-console-smoke.json")
    parser.add_argument("--output", type=Path, default=ROOT / "dist/teeworlds-chat-console-full-clean.zip")
    parser.add_argument("--report-output", type=Path, default=ROOT / "docs/testing/clean-install-package.json")
    parser.add_argument("--install-doc", type=Path, default=ROOT / "docs/CLEAN_INSTALL.md")
    parser.add_argument("--local-build", action="store_true",
                        help="Package a self-built binary without claiming emulator verification")
    args = parser.parse_args()
    metadata = verify(ROOT)
    if not args.local_build:
        tested = json.loads(args.tested_report.read_text())
        assert tested["binary_sha256"] == metadata["binary_sha256"]
    assert metadata["author"] == "eyakens"
    files = {}

    def add(name, data):
        assert not name.startswith("/") and ".." not in name.split("/") and "\\" not in name
        if name in files:
            assert files[name] == data, f"Conflicting input: {name}"
        files[name] = data

    for name in ("teeworlds.3dsx", "teeworlds.smdh", "THIRD_PARTY.md", "AI_DISCLOSURE.md"):
        add(name, (ROOT / name).read_bytes())
    add("LICENSE-port-MIT.txt", (ROOT/"LICENSE").read_bytes())
    add("LICENSE_SCOPE.md", (ROOT/"LICENSE_SCOPE.md").read_bytes())
    add("RELEASE_NOTES.md", (ROOT/"docs/RELEASE_NOTES.md").read_bytes())
    add("LICENSE-teeworlds.txt", (ROOT / "upstream/teeworlds-0.7.5-src/license.txt").read_bytes())
    add("INSTALL.md", args.install_doc.read_bytes())
    add("CHAT_CONSOLE.md", (ROOT / "docs/CHAT_CONSOLE.md").read_bytes())
    add("READABLE_UI.md", (ROOT / "docs/READABLE_UI.md").read_bytes())
    add("DDNET_PREDICTION.md", (ROOT / "docs/DDNET_PREDICTION.md").read_bytes())
    add("EMOTES.md", (ROOT / "docs/EMOTES.md").read_bytes())
    add("CHECK_INSTALL.ps1", (ROOT / "tools/check_clean_install.ps1").read_bytes())
    data_root = ROOT / "upstream/teeworlds-0.7.5-src/datasrc"
    original_assets = 0
    with zipfile.ZipFile(ROOT / "teeworlds-0.7.5-src.zip") as original:
        for path in sorted(data_root.rglob("*")):
            if not path.is_file() or path.suffix in (".py", ".pyc") or "__pycache__" in path.parts:
                continue
            name = path.relative_to(data_root).as_posix()
            data = path.read_bytes()
            assert original.read("teeworlds-0.7.5-src/datasrc/" + name) == data, name
            add("data/" + name, data)
            original_assets += 1
    for path in sorted((ROOT / "config").rglob("*")):
        if path.is_file():
            add(path.relative_to(ROOT / "config").as_posix(), path.read_bytes())
    sdk = Path(os.environ.get("DEVKITPRO", "/opt/devkitpro")) / "portlibs/3ds/licenses"
    assert sdk.is_dir(), "SDK license directory missing"
    for path in sorted(sdk.rglob("*")):
        if path.is_file():
            add("licenses/" + path.relative_to(sdk).as_posix(), path.read_bytes())
    external = ROOT / "upstream/teeworlds-0.7.5-src/src/engine/external"
    for name, source in (("wavpack.txt", "wavpack/license.txt"), ("json-parser.c", "json-parser/json.c"), ("md5.c", "md5/md5.c")):
        add("licenses/" + name, (external / source).read_bytes())
    assert "data/mapres/bg_cloud1.png" in files
    assert not any(name.startswith("user/") or "keyboard-network-test" in name or "audio-memory-test" in name for name in files)
    assert not any(name in files for name in ("texture-binding-test", "texture-bind-reference", "perf-reference", "cache-recycle-test",
                                            "quad-page-test", "quad-page-reference", "render-texture-profile",
                                            "async-log-test", "sync-log-reference", "pipeline-test",
                                            "pipeline-reference", "pipeline-small-buffers", "schedule-reference", "new-cpu-reference",
                                            "render-ahead-reference", "menu-ui-test"))
    release = json.loads((ROOT/"release.json").read_text())
    manifest = dict(binary_sha256=metadata["binary_sha256"], hbl_author=metadata["author"],
                    version=release["version"], port_license=release["port_license"],
                    port_author="eyakens", ai_assisted=True, documentation_language="en",
                     clean_source_inputs=True, original_assets_verified=original_assets,
                     emulator_report_matched=not args.local_build,
                    new_freeze_fix=False, physical_install_tested=False,
                    files_sha256={name: hashlib.sha256(data).hexdigest() for name, data in sorted(files.items())})
    out = args.output
    out.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as archive:
        for name, data in sorted(files.items()):
            archive.writestr(PREFIX + name, data)
        archive.writestr(PREFIX + "clean-install-manifest.json", json.dumps(manifest, indent=2) + "\n")
        archive.writestr(PREFIX + "user/", b"")
    with zipfile.ZipFile(out) as archive:
        assert archive.testzip() is None
        for name, data in files.items():
            assert archive.read(PREFIX + name) == data, name
    report = dict(archive=out.name, archive_sha256=hashlib.sha256(out.read_bytes()).hexdigest(),
                  archive_bytes=out.stat().st_size, **{k: v for k, v in manifest.items() if k != "files_sha256"})
    args.report_output.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
