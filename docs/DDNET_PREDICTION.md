# Standard Teeworlds prediction in the DDNet profile

This revision removes the DDNet-only prediction bypass. Both profiles now use
`cl_predict` (default `1`), and `CGameClient::OnPredict` retains the original
Teeworlds 0.7.5 algorithm with a scoped DDNet hook-through collision mode.
No vanilla gamecore physics was changed.
Existing user configuration is not rewritten.

The DDNet profile still enables its map validation and sixup/snapshot
compatibility. This is not full DDRace prediction. Server-authoritative
teleports and freeze still apply, but local vanilla prediction can disagree
briefly and require a correction. It is not necessary to disable all local
prediction merely to allow a server teleport.

## Installation and testing

Install the release CIA over the previous CIA with FBI. Version 1.0.0 retains
the title ID and includes the prediction corrections from earlier test builds.
All immutable assets are embedded. Keep SD settings
and `autoexec.cfg`; no external `data` directory is required.

Join the same DDNet server through the DDNet profile and compare movement with
the standard-profile Last server path. Check normal movement, freeze/thaw,
teleports and hooks. The expected improvement is immediate local movement,
not a guaranteed FPS increase or a measured zero-latency result.

Use `cl_predict 0` in the console to try the unpredicted fallback, or
`cl_predict 1` to restore standard prediction. If this setting is already in
your SD `autoexec.cfg`, that file remains authoritative on startup.

## Verification boundaries

The host regression checks that `OnPredict` matches original 0.7.5 apart from
the scoped DDNet hook-through mode,
that `UsePrediction` follows the user setting without a DDNet override, and
that diagnostic snapshot traces report that setting rather than a hardcoded
`false`. The snapshot coordinates in those traces are evolved server states,
not the local predicted render position.

`tools/ddnet_prediction_smoke.ps1` checks an unchanged local DDNet 20.2.1
server, Old/New emulator configurations, `cl_predict 1` and `0`, accepted
movement input and the reported prediction policy. This does not establish
visual correctness through freeze/teleports, physical CIA installation,
hardware input latency, hardware FPS, or return to the real HOME Menu.

The initial prediction-test revision passed all four emulator cases with NCCH SHA-256
`c7caaa15f614e3d98f0ce469d51d7a08d4045bbf17281bd5dcef59c468d805e2`.
Current-build evidence (including its exact binary hash):
`docs/testing/ddnet-prediction.json` and its per-case native logs and snapshot
traces. This is local-server coverage, not a public-server or
physical-console test.

Port author/maintainer: **eyakens**. AI assistance is disclosed in
`AI_DISCLOSURE.md`. Original authors and licenses remain unchanged.

## Hook-through correction

Previously, hook-through handling was enabled only while reconstructing
server snapshots. The local prediction loop used normal solid-wall hook
collision, even in the DDNet profile. The same existing hook collision mode
now surrounds character ticks in local prediction and is disabled again
before body movement. Ordinary movement prediction stays enabled, and body
or projectile collision is not made transparent.

This applies to the confirmed DDNet profile, not a standard-profile connection.
Tutorial's inspected sixup map has 332 front-layer through-cut tiles (type 5).
That confirms relevant map data exists, but does not identify the exact tile
in the user's photograph or prove that location is now visually correct.
