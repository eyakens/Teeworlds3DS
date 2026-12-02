# Teeworlds 3DS

An unofficial native **Teeworlds 0.7.5** port for **Old and New Nintendo 3DS**.
Port author and maintainer: **eyakens**.

## Release 1.0.0

- Self-contained CIA with all immutable assets in RomFS.
- Complete Homebrew Launcher package with external assets.
- Standard Teeworlds online play and an **experimental DDNet sixup/0.7 subset**.
- Large connection/error/password dialogs and in-game menus.
- Online settings with the same dark backing as the game menu.
- Original emote wheel and quick **Kill / Respawn** in the START menu.
- New-model C-stick aiming, CPU acceleration and render-ahead; Old support retained.

See [release notes](docs/RELEASE_NOTES.md) and
[installation/update instructions](docs/STANDALONE_CIA.md).

## Screenshots
  <img width="240"  alt="photo_2026-12-02_15-44-43" src="https://github.com/user-attachments/assets/25152367-fe0d-4a0d-bed8-db6241b3c905" />
  <img width="240"  alt="photo_2026-12-02_15-44-49" src="https://github.com/user-attachments/assets/73f84b26-223b-42cf-bd8b-18cdbdfc6bbb" />
  <img width="240"  alt="photo_2026-12-02_15-44-54" src="https://github.com/user-attachments/assets/c0bb81f4-dc1d-4625-aaff-b33c9350c14b" />    
<p align="center">

</p>

## Install

**CIA:** install `teeworlds-3ds-1.0.0.cia` through FBI on an already configured
CFW console. No separate game download or external `data` folder is required.
Title ID: `000400000F7E5100`; ProductCode: `CTR-P-TW3D`.
Install over the previous version; **do not delete your saves/settings**.

**Homebrew Launcher:** extract the full HBL archive to the SD root.
It needs the supplied `.3dsx`, `.smdh`, native files and external `data` directory.
Preserve your existing `user` directory and SD `autoexec.cfg`.

Alternatively, the **standalone `.3dsx`** embeds its assets and icon metadata.
Copy just that file into `SD:/3ds/teeworlds/`; no external `data` or `.smdh`
is needed. See [single-file HBL instructions](docs/STANDALONE_3DSX.md).

Writable settings, maps and logs stay in `SD:/3ds/teeworlds/user`.

### Required for sound: DSP firmware

**Sound in both the CIA and `.3dsx` versions requires
`SD:/3ds/dspfirm.cdc`.** This console firmware is not a Teeworlds asset and
is **not included** in any release, including the standalone packages.

If the file is missing, use **DSP1** homebrew to dump the DSP firmware from
your own 3DS. Check that the resulting file is at `SD:/3ds/dspfirm.cdc`.
If it is already there, keep it; do not remove it when testing a clean game
installation. Without this file, the current NDSP audio backend cannot
initialize. Embedded game resources do not remove this sound requirement.

<img width="500" height="500" alt="qrcode_436415324_a511ae715899b1955d202d17f2f29629" src="https://github.com/user-attachments/assets/4de5912e-7da8-44aa-9b04-e4960b12da12" />


## Controls

| Control | Action |
|---|---|
| Circle Pad / D-pad left-right | Move |
| Touchscreen / New C-stick | Relative aiming |
| A / B | Jump |
| R / L | Fire / hook |
| X / Y | Next / previous weapon |
| D-pad down | Scoreboard |
| D-pad up / L + up | Public / team chat |
| SELECT during play | Local console |
| X in chat/console | Software keyboard |
| START | Lower-screen menu / resume |
| START → R, or tap Kill / Respawn | Request original `kill`; can reset your race |
| START → Y | Disconnect confirmation |
| START → B | Large top-screen game menu |
| Hold lower-screen EMOTES strip | Select with Circle Pad/stylus, release to send; B cancels |
| START + SELECT | Normal application exit |

Kill is immediate (no extra confirmation), but the server controls cooldowns
and respawn. Opening a menu does **not** pause an online server.
See [UI controls](docs/READABLE_UI.md), [emotes](docs/EMOTES.md), and
[chat/console](docs/CHAT_CONSOLE.md).

## Compatibility and limitations

The original vanilla gamecore and `0.7 802f1be60a05665f` protocol identifier
are retained. This is not a Teeworlds 0.6 client or complete DDRace implementation.
DDNet requires sixup and supports only the documented subset; arbitrary public
maps and all special mechanics are not guaranteed.

Normal Teeworlds prediction is enabled by default in both profiles.
DDNet hook-through rules are also used during local prediction.
Server corrections may still occur around unsupported special mechanics.
See [prediction details](docs/DDNET_PREDICTION.md).

Original artwork, 400x240 top-screen resolution, players, physics and the
26 MiB GPU texture budget are retained. Large maps can exceed Old-model
memory or performance limits. **60 FPS on arbitrary maps is not promised.**
Some advanced desktop panels remain small; IPv6 is not supported.

## Verification

The release is checked with host tests, original-asset/container hashes,
Old/New emulator scenes, online connection/reconnect and normal-exit checks.
Feature tests distinguish server replies from locally displayed actions.
See the sanitized verification summary supplied with the release.

Earlier user hardware feedback confirmed improved DDNet responsiveness after
restoring prediction. That is not a measurement of this exact 1.0.0 build.
Exact-version physical CIA installation/update, sound, HOME Menu return,
touchscreen usability and hardware FPS still require console testing.
Emulator results are **not** hardware performance measurements.

## Build and contribute

See [building](docs/BUILDING.md). The public source snapshot deliberately omits
private test logs, hardware dumps, local emulator/server fixtures, SDKs, keys
and generated binaries. The pinned original source archive is bootstrapped
with a SHA-256 check.

For bug reports, include the release version, console model, CIA/HBL,
standard/DDNet profile and reproducible steps. Redact identities, passwords,
private addresses and personal paths from any log excerpts.

## Credits and licenses

**eyakens** authors and maintains this port.
Original Teeworlds: Magnus Auvinen and contributors.
This is not an official Nintendo, Teeworlds or DDNet release.

Original port code: **MIT**, scoped by [LICENSE_SCOPE.md](LICENSE_SCOPE.md).
Upstream code, adapted upstream files, artwork, fonts and libraries retain
their original licenses. See [THIRD_PARTY.md](THIRD_PARTY.md).
829 original source/asset files remain protected by `upstream/source-lock.json`.

Development, debugging, tests and English documentation used **AI assistance**.
See [AI_DISCLOSURE.md](AI_DISCLOSURE.md). This does not replace the credit of
eyakens or original contributors, and is not evidence of hardware verification.
