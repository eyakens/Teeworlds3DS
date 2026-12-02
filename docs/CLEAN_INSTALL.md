# Full clean installation after SD recovery

`teeworlds-chat-console-full-clean.zip` contains the complete game: binary,
SMDH, original data, native resources, default configuration and licenses.
It uses **the same tested chat/console binary**, not a freeze fix.
Assets come directly from source inputs, not old `dist/sdcard` staging.

## Installation

1. Close the game completely and back up the SD to a PC.
2. On a healthy card, rename `/3ds/teeworlds` to `/3ds/teeworlds-backup`.
   Do not delete it: it contains settings, maps and other data.
3. Extract the **full** archive to the SD root, creating a fresh
   `/3ds/teeworlds`. Do not extract over the recovered folder.
4. If possible, run the read-only file/SHA-256 check from a PC:
   `powershell -ExecutionPolicy Bypass -File F:\3ds\teeworlds\CHECK_INSTALL.ps1`
   replacing F with the SD drive letter.
5. Test ordinary Teeworlds/dm1 first, then DDNet, without restoring old `user`.
6. Restore selected settings/addresses afterward. Do not immediately copy all
   recovered user/downloadedmaps or old data: that can restore damaged files/
   stale configuration and make comparisons difficult.

This archive cannot repair physically faulty SD media. Copy/hash failures
require a healthy card rather than repeated recovery.

## Latest log findings

Ordinary dm1 servers reached map loading, but `mapres/bg_cloud1.png` could not
open. The client explicitly aborted:
`Map image 0 failed (1024x512, block -1); refusing missing decorations`.
The full archive includes this resource. Skipping decorations or disabling
corrupt-map protections is not a fix.

Other connection failures included server Retry and a separate address with
Unable to connect. A missing image cannot automatically explain those.

DDNet freezes are a separate confirmed issue: Tutorial recorded ~9.79 seconds
of rendering with 203 uploads/203 evictions near the GPU-cache limit, not an
OSK pause. A clean install removes mixed/incomplete files but **does not
promise to fix cache thrashing or increase FPS**.

The lower-screen list size cannot be diagnosed from the log; a photo is needed.
Repackaging is not a confirmed UI fix.
