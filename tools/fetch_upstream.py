"""Fetch the pinned original source archive without replacing the adapted tree."""
import hashlib
import json
from pathlib import Path
import urllib.request

ROOT = Path(__file__).resolve().parents[1]


def main():
    lock = json.loads((ROOT/"upstream/source-lock.json").read_text())
    path = ROOT/"teeworlds-0.7.5-src.zip"
    if path.exists():
        assert hashlib.sha256(path.read_bytes()).hexdigest() == lock["archive_sha256"], "Existing upstream archive differs; not overwritten"
        print("Pinned upstream archive already verified")
        return
    with urllib.request.urlopen(lock["source_url"], timeout=60) as response:
        data = response.read()
    assert hashlib.sha256(data).hexdigest() == lock["archive_sha256"], "Download hash mismatch"
    # Exclusive creation avoids replacing a file created while downloading.
    with path.open("xb") as output:
        output.write(data)
    print("Downloaded and verified pinned upstream archive")


if __name__ == "__main__":
    main()
