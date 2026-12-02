"""Record hashes from the official, unmodified source-release archive."""
from pathlib import Path
import hashlib
import json
import zipfile

ROOT=Path(__file__).resolve().parents[1]
ARCHIVE=ROOT/"teeworlds-0.7.5-src.zip"
PREFIX="teeworlds-0.7.5-src/"

with zipfile.ZipFile(ARCHIVE) as archive:
    files={}
    for entry in archive.infolist():
        name=entry.filename.removeprefix(PREFIX)
        if entry.is_dir():
            continue
        if (name.startswith("src/game/") or name.startswith("src/engine/shared/") or name.startswith("datasrc/")):
            if name in ("src/game/client/components/menus.cpp", "src/engine/client/text.cpp",
                        "src/engine/shared/datafile.cpp", "src/engine/shared/datafile.h", "src/engine/shared/map.cpp",
                        "src/engine/shared/snapshot.cpp", "src/engine/shared/snapshot.h",
                        "src/game/client/gameclient.cpp", "src/game/client/gameclient.h",
                        "src/game/client/components/players.cpp", "src/game/client/components/maplayers.cpp",
                         "src/game/client/components/chat.cpp", "src/game/client/components/console.cpp",
                         "src/game/client/components/emoticon.cpp", "src/game/client/components/emoticon.h",
                        "src/game/collision.cpp", "src/game/collision.h", "src/game/layers.cpp", "src/game/client/render.h", "src/game/client/render_map.cpp",
                        "src/game/client/components/mapimages.cpp", "src/engine/shared/storage.cpp"):
                continue  # Explicit native adapters and resource-safety changes documented in README.
            files[name]=hashlib.sha256(archive.read(entry)).hexdigest()
    lock={"source_url":"https://github.com/teeworlds/teeworlds/releases/download/0.7.5/teeworlds-0.7.5-src.zip",
          "archive_sha256":hashlib.sha256(ARCHIVE.read_bytes()).hexdigest(),"unchanged_files_sha256":files}
(ROOT/"upstream/source-lock.json").write_text(json.dumps(lock,indent=2)+"\n",encoding="utf-8")
print(f"Locked {len(files)} original source/asset files")
