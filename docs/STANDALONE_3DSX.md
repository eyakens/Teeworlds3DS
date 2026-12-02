# Single-file Teeworlds 3DS 1.0.0 for Homebrew Launcher

Copy **`teeworlds-3ds-1.0.0-standalone.3dsx`** to `SD:/3ds/teeworlds/`,
then select it in Homebrew Launcher. Its icon metadata is embedded too;
a separate `.smdh` is optional and not needed to run it.

All 659 original immutable game assets, fonts, default configuration and native
DDNet resources are inside its RomFS. **No external `data` folder, asset
extraction, separate base-game download, or CIA installation is required.**

Existing SD `autoexec.cfg` and `SD:/3ds/teeworlds/user` remain usable.
Do not delete existing saves/settings to update. The application still writes
settings, downloads, recordings and logs to SD; it is not a read-only/no-SD app.

Servers can require downloading custom maps not included in the base game.
Those downloads still require a network connection. **Sound requires your own
`SD:/3ds/dspfirm.cdc`**, obtained from your console using DSP1 homebrew.
Proprietary DSP firmware is not included, even in this standalone file.

The normal controls, quick Kill/Respawn, emotes and experimental DDNet limits
of 1.0.0 remain. This is an additional HBL format, not a Teeworlds 0.6 client
or complete DDRace port.

The legacy external-assets `.3dsx` and CIA release are separate files; this
standalone file is not merely a renamed legacy binary. Its RomFS and executable
bytes are verified by `tools/verify_standalone_3dsx.py`.
Old/New emulator checks do not prove physical HBL launch, hardware FPS,
touchscreen behavior, audio or HOME Menu return.

Port author/maintainer: **eyakens**. Original port code is MIT as scoped by
`LICENSE_SCOPE.md`; original artwork/code/library licenses remain.
AI assistance is disclosed in `AI_DISCLOSURE.md`.
