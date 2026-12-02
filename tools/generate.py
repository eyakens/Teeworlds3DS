"""Run upstream generators unchanged, including its network-version hash."""
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
UPSTREAM = ROOT / "upstream/teeworlds-0.7.5-src"
OUT = ROOT / "build/generated"


def generate(name, script, *args):
    result = subprocess.check_output([sys.executable, script, *args], cwd=UPSTREAM)
    path = OUT / name
    if not path.exists() or path.read_bytes() != result:
        path.write_bytes(result)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for name, mode in (("protocol.h", "network_header"), ("protocol.cpp", "network_source"),
                       ("client_data.h", "client_content_header"), ("client_data.cpp", "client_content_source")):
        generate(name, "datasrc/compile.py", mode)
    generate("nethash.cpp", "scripts/cmd5.py", "src/engine/shared/protocol.h", "src/game/tuning.h",
             "src/game/gamecore.cpp", str(OUT / "protocol.h"))
    generate("git_revision.cpp", "scripts/git_revision.py")
    expected = '#define GAME_NETVERSION_HASH "802f1be60a05665f"'
    if (OUT / "nethash.cpp").read_text().strip() != expected:
        raise SystemExit("Unexpected upstream network hash; do not publish this as compatible with 0.7.5")
    print("Generated original Teeworlds 0.7.5 protocol: " + expected)


if __name__ == "__main__":
    main()
