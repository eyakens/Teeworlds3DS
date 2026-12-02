# Teeworlds 3DS 1.0.0

Native Teeworlds 0.7.5 for Old and New Nintendo 3DS.
First public release; the experimental DDNet subset and verification limits below
still apply.
Port author/maintainer: **eyakens**. AI-assisted development and documentation
are disclosed in `AI_DISCLOSURE.md`. This is an unofficial homebrew port.

## Included

- Self-contained CIA: original game assets are embedded in RomFS.
- Full Homebrew Launcher package with original external assets.
- Large connection, download, error, password and in-game menus.
- Dark backing for online settings, including Desktop settings.
- DDNet sixup/0.7 experimental compatibility with normal Teeworlds prediction
  enabled by default; scoped hook-through handling also applies in prediction.
- Original emote wheel: hold the lower-screen EMOTES strip, select, release.
- Quick **Kill / Respawn** in the START menu: press **R** or tap its row.
  This immediately requests the original `kill` action and can reset a race.
  The server controls cooldowns and respawn; it is not an instant-respawn cheat.
- Explicit FreeType cleanup before RomFS unmount on application exit.
- Old-model support, New-model C-stick and CPU acceleration/render-ahead.

## Install or update

For CIA, install `teeworlds-3ds-1.0.0.cia` with FBI on an already configured
CFW console. Title ID stays `000400000F7E5100`, ProductCode `CTR-P-TW3D`;
the CIA version increases to 1.0.0. Do not uninstall/delete saves first.
No separate game download or external `data` folder is needed for CIA.

For Homebrew Launcher, extract the HBL archive to the SD root, preserving
existing `user` files and your SD `autoexec.cfg`. HBL needs the included
external assets, `.3dsx` and `.smdh`.

Settings, downloaded maps and logs stay in `SD:/3ds/teeworlds/user`.
Audio may need your own `SD:/3ds/dspfirm.cdc`; it is not distributed.

## Compatibility and verification

Base protocol: `0.7 802f1be60a05665f`. This is not a Teeworlds 0.6 client.
DDNet is an experimental sixup subset, not complete DDRace prediction or
support for every public map. Server corrections can occur around special
mechanics. Large maps can exceed Old-model memory/performance limits.
60 FPS on arbitrary maps is not promised.

The supplied release verification summary distinguishes host/container tests
from Old/New emulator checks. Earlier user hardware feedback confirmed a much
more responsive DDNet experience after restoring standard prediction; it does
not verify every change in 1.0.0.

Physical installation/update, audio, HOME Menu return, touchscreen usability
and hardware FPS for this exact release still require console testing.
Do not interpret emulator timings as hardware performance.

## Licenses

Original port code by eyakens: MIT, as scoped in `LICENSE_SCOPE.md`.
Teeworlds source, adapted upstream files, artwork, fonts and libraries keep
their original licenses. All required notices are included in the packages.
No Nintendo keys, proprietary SDK, certificates, DSP firmware or private
test logs are included.
