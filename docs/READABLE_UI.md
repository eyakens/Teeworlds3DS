# Readable connection dialogs and in-game menus

Port author/maintainer: **eyakens**. Development used AI assistance as disclosed
in `../AI_DISCLOSURE.md`. Original Teeworlds credits and licenses remain.

## What changes

This update adapts the remaining common connection and online-menu screens
to the 3DS top display instead of zooming the entire game:

- Large connection/download status, progress percentage and Abort button.
- Readable disconnected/error/message/sound-error dialogs.
- Large password entry with the system keyboard, retry/cancel and the original
  saved-password/favorite behavior.
- Large quit confirmation, including the editor's unsaved-map warning.
- A large in-game home page: Resume, Team/record, Players, Server info, Vote,
  Settings, Servers and Disconnect.
- Team/spectator changes and recording controls with original server rules.
- Paged player cards with mute/friend actions, respecting chat/social settings.
- Server/game information, full paged MOTD, favorites and broadcast mute.
- Readable vote options, kick/spectator selection, search/reason entry, review
  before submission, active-vote Yes/No and authenticated RCON vote controls.
- Online settings (both Large UI and Desktop) share the game menu's black
  65% opacity backdrop. It is drawn once behind the controls, not over them,
  and is absent from normal gameplay after closing the menu.

Long messages wrap at a fixed readable font size and use `<` / `>` pages rather
than shrinking to desktop-sized text. Normal text is about 15 px high, headings
about 19 px, and principal buttons about 29–34 px high at 400×240.

The original 600-unit UI/pointer coordinates are unchanged. Gameplay/HUD,
resolution, artwork, collision, physics, C-stick, chat/console, render-ahead
and the 26 MiB texture budget are not reduced or globally scaled.

## Controls

- **START** opens the lower-screen menu; **B** there selects the top-screen
  in-game menu. Use Circle Pad/touchpad to move its cursor and **R** to click.
- In an adapted modal dialog, **A** confirms/retries and **B/START** cancels or
  closes it. Hidden lower-menu actions cannot consume those same buttons.
- Select an editable field, then **SELECT** for the system keyboard.
- Disconnect leaves the server, not the application.
- START+SELECT still exits normally.
- While connected, **START → R** or the lower-menu **Kill / Respawn** row sends
  the original `kill` request and resumes play. There is no extra confirmation;
  it can reset a race. Server cooldown/respawn rules are unchanged.
- In gameplay, hold the lower-screen **EMOTES** strip, select with Circle Pad
  or stylus motion, and release to send an original emote. **B** cancels.
  See `EMOTES.md` for controls and restrictions.

Opening a menu does not pause the online server. The original advanced
Desktop settings, demo browser/editor tools and specialized asset-management
dialogs remain available; this update does not claim every desktop tool has
been redesigned.

## Installation

Install the updated **`teeworlds-standalone.cia`** through FBI on configured CFW.
It remains self-contained; do not copy or remove a `data` folder.
Title ID stays **000400000F7E5100**; version **1.0.0** updates the earlier CIA.
Preserve `SD:/3ds/teeworlds/user` and your SD `autoexec.cfg`.
See `STANDALONE_CIA.md` for audio/CFW caveats.

The same update fixes the CIA-only START+SELECT exit cleanup defect:
FreeType closes font streams before RomFS is unmounted. Saving settings alone
is not treated as proof of successful process exit.

For HBL, extract the full `teeworlds-readable-ui-full-clean.zip` onto a backed-up
SD, preserving your existing user files/configuration. A fresh test can instead
use a new application folder after moving the old folder to a safe backup.
Both `.3dsx` and `.smdh`, plus the external assets, are required for HBL.

## Verification boundaries

The developer `menu-ui-test` flag enables cursor telemetry for owned-window
automation only and is not packaged. Startup checks exercise wrapping,
UTF-8 boundaries and long unbroken strings; host checks cover modal ownership,
team/vote restrictions and unchanged global UI coordinates.

Graphical and online emulator checks do not establish physical screen
readability, stylus behavior, CIA installation, audio or FPS.
Please check the updated dialogs on your console and report any remaining
unreadable page with a photo, console model and a fresh
`SD:/3ds/teeworlds/user/dumps/teeworlds-3ds.txt`.
