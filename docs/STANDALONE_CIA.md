# Teeworlds 3DS — self-contained CIA

## Installation

1. Copy **`teeworlds-standalone.cia`** to your SD.
2. Install it with FBI on a console with CFW already configured.
3. Launch **Teeworlds 3DS** from HOME Menu.

**No separate original game, `data` folder or asset extraction is required.**
All 659 original game files, default configuration and the native DDNet atlas
are embedded in CIA/RomFS. They are not extracted to SD at startup.

This is an unofficial homebrew CIA, not Nintendo-signed; stock consoles
without CFW are unsupported. No keys, system dumps or DSP firmware are included.
Audio may still require your own `SD:/3ds/dspfirm.cdc` if homebrew audio
has not already been configured.

## Updates and saves

Title ID **000400000F7E5100** matches the previous external-assets CIA.
This version updates it instead of creating another icon.
If an unfamiliar application uses that ID, do not replace it.

The game creates `SD:/3ds/teeworlds/user` for settings/binds, downloaded maps,
demos, custom skins and diagnostic logs.

**Do not delete your old game directory without a backup:** it may contain
settings/downloads shared with the previous version.
Built-in base assets have their own `romfs:/data` path.
An SD `autoexec.cfg` remains usable; embedded defaults are used if absent.

## Old / New

Version **1.0.0** also includes [readable connection/in-game UI](READABLE_UI.md)
and a fix for the CIA-only normal-exit font/RomFS cleanup crash.
Physical confirmation of the exit fix remains pending.

One CIA supports Old 3DS/2DS and New 3DS/New 2DS XL.
New requests standard fast CPU/L2 mode and uses render-ahead.
Old keeps same-submit without a New-only clock request.
Resolution, physics, original artwork, total vertex-buffer allocation
and the 26 MiB texture budget are not reduced.

START opens the menu; Y/touch selects Disconnect, A confirms, B/START cancels.
Offline Y joins the last address. C-stick aims on New.
Chat/console remain. DDNet is experimental sixup/0.7 without full DDRace prediction.

## Credits and AI disclosure

Port author and maintainer: **eyakens**.
Original Teeworlds: Magnus Auvinen and contributors.
Original credits and asset/font/library licenses remain inside RomFS
and accompany the release archive.

AI assistance was used during development, debugging, test preparation
and documentation, including English translation. This does not replace
original authorship or licenses and does not imply hardware verification.

## Physical-console verification

Installation/HOME Menu launch and performance of this CIA still require
physical-console testing; emulator results do not prove hardware FPS.
After normal exit, the log is:
`SD:/3ds/teeworlds/user/dumps/teeworlds-3ds.txt`.
Expected asset line: `[3ds/assets]: source=romfs mount=00000000`.

## Pre-release checks

- CIA/TMD/NCCH/ExeFS, every RomFS hash level and all 659 original assets verified.
- In Azahar: 40 graphical scenes per Old/New configuration, matches against
  prior rendering, RomFS font loading, local dm1 and Disconnect/cancel/reconnect.
- The external application folder was temporarily moved aside.
  No game assets were extracted to SD.
- Normal START+SELECT exit saved nonempty `user/settings07.cfg` on SD in
  both configurations. The original test SD folder was restored afterward.
- Current host and emulator coverage is summarized with the release artifacts;
  emulator checks are not physical installation or hardware FPS verification.
- The old CIA's late-exit fault was reproduced separately; the new CIA passed
  font/log cleanup and APT application-close checks on both Old/New configurations.

Emulator tests launched the exact NCCH/CXI extracted from this CIA.
They do not verify FBI/AM installation or physical HOME Menu/audio/FPS behavior.
Local evidence: `docs/testing/romfs-regression.json`,
`docs/testing/romfs-assets.json`.
