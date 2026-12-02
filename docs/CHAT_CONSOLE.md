# Readable chat, console and eyakens attribution

## Installation

Close the game. Extract `teeworlds-chat-console-update.zip` to the SD root,
replacing `3ds/teeworlds/teeworlds.3dsx` and `teeworlds.smdh`.
Keep data/user and settings. Both external SMDH and metadata embedded in 3DSX
are updated. Restart HBL if it still shows the old author.

The HBL author is **eyakens**. Original game authorship/licenses remain in
THIRD_PARTY.md and LICENSE-teeworlds.txt. Development used AI assistance;
see the repository README for disclosure.

## Chat

- In-game **D-pad up** opens public chat and the software keyboard.
- **L + D-pad up** opens team chat.
- **Send** submits through normal game chat; Cancel closes without sending.
- Chat uses a wider area and roughly **13 px** text instead of 5 px.
  Messages, names, colors and normal chat history remain intact.
- With chat already active: X opens the keyboard, A sends, B cancels.

Text becomes UTF-8 input events, not a console `say ...` command:
quotes/semicolons cannot execute local commands. Slash commands retain
ordinary Teeworlds/DDNet behavior.

## Local console

- In-game **SELECT** toggles the console.
- In menus use **L + SELECT**, preserving SELECT for text-field input.
- **X** opens the software keyboard; **Insert** inserts a command.
- **A** executes; B/SELECT closes.
- D-pad up/down navigates history; L/R scroll output pages.

OSK commands are not executed automatically: review them, then press A.
This is the ordinary local console, not automatic RCON login or server
privileges. Input does not reset user binds. Text is about **14 px**;
the HUD and game view are not globally scaled.
Existing text is supplied to the keyboard as its initial value.
Confirmation replaces the line rather than appending it twice;
Cancel preserves the previous draft.

## Networking while the keyboard is open

The game/server world **is not paused**. The main thread waits for OSK while
a temporary worker services transport/keepalive and reliable messages only.
It never invokes rendering, snapshot processing, console or gameplay callbacks.
Stale unreliable snapshots are skipped; server/game acknowledgments are not
fabricated. Normal snapshot recovery resumes after closing. Reliable messages
remain in a bounded queue.

Overflow during long/busy input explicitly disconnects with
`Keyboard reliable queue full; reconnect`, rather than silently losing
reliable messages. If the worker cannot start, the online keyboard does not open.
After closing, the worker is stopped/joined and old keypresses cannot become
jumps/shots.

Available characters depend on console region/system keyboard. UTF-8 is
preserved without ASCII conversion. Physical 3DS input, connection behavior
and readability still require user retesting.

Azahar's HLE keyboard dialog blocks the entire emulation thread, including
guest workers. The 25-second worker test therefore blocks the real main
thread before opening the dialog. Input/cancel/commands are tested separately
in short HLE sessions. This does not prove 25-second operation of a physical
OSK applet.

Previous FAT-skin/menu/icon fixes remain. This update claims neither FPS gains
nor support for additional DDNet mechanisms.
