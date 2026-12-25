# Battle Frontier scripts

The Battle Frontier facilities' second script language, with its own 204 commands: the files, how a command is
encoded and how long it is, flow, lists and movement lists, the scene table that picks a file, and the commands the
engine plays. ROM as in [rom.md](rom.md). Script command 708 starts it ([700-799.md](script-commands/700-799.md),
Command 708). What most commands do is not here yet.

## The static check

`tools/re/check_frontier_scripts.py ROM.nds` (static, 2026-12-14) checks the claims below that name it ("the
checker", "the walk"); the other `confirmed` claims rest on the runs they name. It checks:

| Check | Section |
|---|---|
| fr_script.narc has 11 members | Where |
| the command table's size (204) and its 204 handlers, read from overlay 104 | |
| `kOperands` gives operands for each of the 204 commands | Operands |
| the walk of every file, from every entry, through every jump and call: every command id reached is in the table | Files, Flow |
| the walk: no two commands share a byte | Files |
| the walk: no command shares a byte with a movement list | Movement lists |
| the walk: every movement list ends | Movement lists |
| every scene row names a file of the archive and a bank that exists; row 3 names file 1 | Scenes |

The lengths come from the explainer's reading of the 204 handlers (`~/pt-explainer/out/sweep-08.txt`, `likely`).
`frontier_script_test` walks the same files with the engine's reader (`src/formats/frontier_script.cpp`).

| Result of the walk | Value |
|---|---|
| Commands | 6,357 |
| Ids reached | 179 of the 204 |
| Bytes no command or movement list owns: list bodies | marked by the checker |
| Those bytes: zero padding | 257 runs |
| Those bytes: not explained | 11 runs: movement lists and record lists named by no command it reaches, and code that no entry reaches |

| Ids | Their lengths |
|---|---|
| the 179 used | `confirmed` |
| the 25 unused: 9, 21, 24, 30, 38, 39, 46, 48, 59, 60, 77, 79, 82, 83, 91, 110, 116, 117, 129, 131, 150, 164, 165, 168, 203 | `likely` |

## Where

`confirmed`; the checker checks the member count only, and no run tests the rest (O300):

| Fact | Value |
|---|---|
| Archive | `frontier/script/fr_script.narc` |
| FAT id | 340 |
| Members | 11 |
| Member sizes | 252 to 13,492 bytes |
| Compressed | none |

## Files

`confirmed`. Commands are 2-byte little-endian ids followed by their operands, unaligned.

| Part | What |
|---|---|
| Entry table | at the start: s32 offsets, each relative to the end of its own 4 bytes, ended by the u16 0xFD13 |
| Entries a file | 1 to 4 (no checker tests it: O300) |
| After the 0xFD13 | 2 zero bytes, in every file (no checker tests it: O300) |
| Commands | each command's operands are a fixed list of kinds (Operands) |
| Ids 204 and up | not commands |

### Operands

| Kind | Bytes | What |
|---|---|---|
| h | 2 | a number as it is |
| w | 4 | command 40 only: the movement list's offset, relative to the end of the command |
| b | 1 | a number as it is |
| x | 2 | a value: below 0x8000 the number itself, else a variable's content (`likely`) |
| v | 2 | the variable the command writes (`likely`) |
| W | 4 | s32 offset relative to the end of this operand: a jump target, or for 34, 36, 42 and 44 a list |

The kinds of each command are `kOperands` in `src/formats/frontier_script.cpp`.

## Flow

`confirmed` by the walk: 1, 2, 4, 10 and 13 end a straight run of code, and the targets of 10, 11, 12 and 14 are
commands.

| Command | Operands | What |
|---|---|---|
| 1 | - | ends the script |
| 2 | - | ends it and closes the Frontier screen (`likely`) |
| 4 | x x | ends it after setting a scene (`likely`) |
| 10 | W | jumps |
| 11 | b W | jumps if the last comparison matches condition b |
| 12 | W | calls |
| 13 | - | returns |
| 14 | b W | calls if the last comparison matches condition b |

The conditions are as the field scripts' (`likely`).

## Lists

`likely`. Commands 34, 36, 42 and 44 take a W that names a list of records. A list is not code.

| Fact | Value |
|---|---|
| Each record starts with | a u16 id |
| The list ends at | the id 0xFD13 |
| After the end | padding to 4 bytes |
| What the checker marks as the list | the bytes from its start to the first 0xFD13 |
| Command 36's record size | 11 bytes in files 6 and 7, 12 bytes in file 10 (`guess`: a field that differs by scene; not read yet) |

## Movement lists

`confirmed` by the walk; `check_frontier_scripts.py` tests both the end and the padding on every file. Command 40
(x w) names a movement list.

| Fact | Value |
|---|---|
| A step | a u16 action and a u16 count |
| The end | the u16 0xFD13 alone |
| After the end | the next command may follow at once |
| Padding | movement lists that another follows are padded to 4 bytes |

## Scenes

The scene table is at overlay 104 + 0x116B4 (RAM 0x0223F394): 17 rows of 0x28 bytes, one per scene K, which
command 708 names.

| Row field | Type | What |
|---|---|---|
| +0x0C | u16 | the script file, a member of fr_script.narc |
| +0x0E | u16 | the message bank, a member of pl_msg.narc |

The fields that place the room are in The pictures; the rest are not read. `confirmed` by the checker: every row
names a file of the archive and a bank that exists, and row 3 names file 1.

What each scene is comes from the explainer's reading of each bank's text (`likely`):

| K | File | Bank | Scene |
|---|---|---|---|
| 0 | 4 | 204 | not a facility; unknown use |
| 1 | 0 | 204 | not a facility; unknown use |
| 2 | 5 | 206 | not a facility; unknown use |
| 3 | 1 | 365 | Battle Factory |
| 4 | 1 | 365 | Battle Factory |
| 5 | 6 | 304 | Battle Tower room |
| 6 | 7 | 304 | Battle Tower room |
| 7 | 8 | 305 | Battle Tower room |
| 8 | 9 | 306 | Battle Tower room |
| 9 | 3 | 549 | Battle Hall |
| 10 | 3 | 549 | Battle Hall |
| 11 | 0 | 200 | Battle Castle ([frontier-castle.md](frontier-castle.md)) |
| 12 | 0 | 200 | Battle Castle |
| 13 | 0 | 200 | Battle Castle |
| 14 | 10 | 15 | `guess`: the multi or Wi-Fi lobby |
| 15 | 2 | 537 | Battle Arcade ([frontier-arcade.md](frontier-arcade.md)) |
| 16 | 2 | 537 | Battle Arcade |

## The engine

`likely`, from the explainer's reading (`~/pt-explainer/out/frontier-a1-a2.txt`, A1), except where marked.

| Part | What |
|---|---|
| Code | `src/frontier/` |
| State | `frontier::State`, saved as `ScriptState::frontier` |
| Start | Command 708 asks for a scene |
| Running | `frontier::stepScene` starts its entry 0, runs it each frame, and clears it when it is over |
| Play | steps it and draws its room and its text; the rest is not drawn (O241) |

**Scripts.**
- Up to 8 scripts run at once.
- Entry 0 of the scene's file starts the first.
- Each frame, each script in order runs commands until one yields or ends.
- A yield with nothing to wait for runs again the next frame.
- A script may call 20 deep.

### Variables

| Ids | What |
|---|---|
| 0x8000-0x8007 | belong to each script |
| 0x8008-0x800F | shared by all of the scene's scripts |
| 0x8010-0x8013 | belong to each script again |

| An x operand | Reads as |
|---|---|
| below 0x8000 | a number |
| 0xFD13, 0xEEEE, 0xEEEF | themselves |
| 0x8000-0x8013 | the variable's content |
| other ids | errors |

### Comparisons

32 (x h) compares a value with a number, 33 (x x) two values: less, equal or greater, the first against the second.
11 and 14 test condition b:

| b | Passes on |
|---|---|
| 0 | less |
| 1 | equal |
| 2 | greater |
| 3 | at most |
| 4 | at least |
| 5 | not equal |

## Commands

The engine plays these and the scene commands below. Any other command stops the scene with an error that names it.

| Command | Operands | What | Confidence |
|---|---|---|---|
| 0 | - | nothing | `likely` |
| 1 | - | the script ends | `likely` |
| 2 | - | the script ends and the Frontier screen closes | `likely` |
| 6 | v h | v := h | `likely` |
| 7 | v v | the first := the second | `likely` |
| 8, 9 | v x | v := v + x, v - x, wrapping at 16 bits | `likely` |
| 10, 12, 13 | W, W, - | jump, call, return | `confirmed` by the walk (Flow) |
| 11, 14 | b W | jump, call, if condition b passes | 11 with b = 1: `confirmed` |
| 32, 33 | x h, x x | compare | 32: `confirmed` |
| 61 | h x | the field's variable h := x | `likely` |
| 62 | h v | v := the field's variable h | `confirmed` |
| 64 | v | v := 0x61 for a female player, 0 for a male one (the player's object) | `confirmed` |

`confirmed` by `tools/harness/frontier_flow.py`:
1. From the test-bed script of `script_commands.py`, run 504 and 708 3, with the field's variable 0x40B8 set to 2, 3,
   0 or 5 and the player male or female.
2. Compare the commands the game runs in file 1, up to its first list command, with the engine's: the same in all 4
   cases.

What it shows:
- 62 reads 0x40B8, 0x40B9 and 0x4003;
- 32 against 2 and 11 1 jump on 2 only, the same against 3 on 3 only;
- 0x8007 after 64 is 0 for a male player and 0x61 for a female one.

`frontier_engine_test` runs the engine on the same file with the same variables and gets the same commands, up to
the first command it does not play yet (74 or 34).

## Scene commands

The commands that set up and run a scene's picture, shared by every facility. The meanings are the explainer's
reading (`~/pt-explainer/out/frontier-tower-scene-cmds.txt`, 2026-12-19, `likely`); the timing is measured by
`tools/harness/frontier_tower_scene.py` (`confirmed`). That check runs the Battle Tower's first scene (708 5, file 6)
from the test bed with the field's 0x40DC set to 1, and logs each Frontier command the game runs, by frame. The
engine keeps what each command sets in `frontier::State`; play steps the scenes ([The engine](#the-engine)) and
draws the room and the text, but no people, objects, fades, menus or YES/NO box (O241).

| Command | Operands | What | Confidence |
|---|---|---|---|
| 4 | x A, x B | the scene asks for scene A, and the script ends; B is a `guess`: the entry of A's file | `likely` |
| 19 | h A, h B, h C, h D | both screens fade over A steps of B frames: in for C 1, out for C 0; D 0 black | `likely` |
| 20 | - | the script waits for the fade: 15 frames after 19 6 1 1 0, which is 2AB + 3 as field command 189 | `confirmed` |
| 34 | W | loads each listed look (x) with a variant (b), unless loaded; 0xEEEE the player's, 0xEEEF a link player's. The next command runs one frame later | order and frame `confirmed` |
| 35 | x | drops a look | `likely` |
| 36 | W | puts each listed person in the scene: id (x), look (x, loaded by 34), a byte, x (h), y (h), a pose byte and a kept byte, one more byte for a 0xEEEF look; the player takes slot 31 of 32 | `likely` |
| 37 | x | removes the person with that id; the game asserts if it is moving | `likely` |
| 40 | x id, w | the person starts the movement list at the end of the command plus w; the script goes on | `likely` |
| 41 | - | the script waits until every movement is over (Movement) | timing `confirmed` |
| 42 | W | loads each listed graphics set of frontier_obj.narc (x) | `likely` |
| 43 | x | drops a set | `likely` |
| 44 | W | makes each listed object: set, x, y, sequence (x each), then T and slot S (b); 51 waits on S when T is 1 | `likely` |
| 45, 47 | x S | removes the object in slot S; shows it (`guess`) | `likely` |
| 49 | x S, x Q | slot S plays sequence Q from its start, and 51 waits on it | `likely` |
| 50 | x S | slot S stops, and 51 no longer waits on it | `likely` |
| 51 | x S | the script waits until slot S's sequence is over (Objects' animations) | timing `confirmed` |
| 56 | v, x N | v gets the field generator's next draw mod N. The next command runs two frames later | frames `confirmed` |
| 85 | x | a sound effect starts; the script goes on | `likely` |

The game asserts on a full table, a slot taken or empty, and a look or set not loaded; the engine fails there.

| Table | Size |
|---|---|
| looks | 24 |
| people | 32 |
| objects | 8 |

- Not played yet: 87 (the wait for a sound).
- Play runs 708's scene a frame each frame (`apps/play_frontier.h`).
- When a scene's scripts have all ended on 4's request, play starts the scene 4 names at its entry, carrying nothing
  over but the field's variables (a `guess`; `play_frontier_test` checks the change).
- `pt_story` follows each 4 into the scene it names.
- 56 going on two frames later while 34 goes on in one is measured, not explained.

### Objects' animations

The graphics sets 42 loads are the four rows of overlay 104's table at file offset 0x13AF8, 0x34 bytes each. The
explainer's reading (`~/pt-explainer/out/frontier-obj-sets.txt`, `likely`); `frontier::readSceneAnimations` reads
them. The row's u32 members of `resource/eng/frontier_graphic/frontier_obj.narc`:

| Row offset | Member for |
|---|---|
| + 0x14 | characters |
| + 0x18 | palette |
| + 0x1C | cells |
| + 0x20 | animations |

| Sets | Animation member |
|---|---|
| 0 and 1 | 34 |
| 2 | 25 |
| 3 | 28 |

- A playing object advances one unit of its sequence's frame lengths each tick (2 frames).
- 44 with T 0 leaves it still.
- 51 goes on one tick after a sequence that plays once is over.
- A looping one (play modes 2 and 4) holds 51 until 50.

File 6's 49 0 0 plays member 34's sequence 0, 20 units: 51 held 42 frames in `tools/harness/frontier_tower_scene.py`,
and `frontier_engine_test` gets the same from the ROM (`confirmed` for that sequence).

### Movement

The scene's people step every second frame, a tick (the explainer's reading of overlay 63 and the action table at
overlay 104 + 0x022419A0, `~/pt-explainer/out/frontier-movement-timing.txt`).

| Codes | Action | Ticks per repeat |
|---|---|---|
| 0x04-0x07 | a walk | 8 |
| 0x08-0x0B | a walk | 16 |
| 0x0C-0x0F | a walk | 4 |
| 0x10-0x13 | a step in place | 8 |
| 0x14-0x17 | a step in place | 16 |
| 0x18-0x1B | a step in place | 2 |
| 0x1C-0x1F | a step in place | 4 |
| 0x20-0x26 | waits | 1, 2, 4, 8, 15, 16 and 32 ticks, once whatever the count |
| 0x27, 0x28 | show and hide the person (a `guess`) | none |
| past 0x28 | fail | |

The list's end takes 2 ticks.

The engine also counts these, fitted to the harness, not read (`guess`):
- 2 ticks for a face (codes 0-3; the explainer reads them as instant);
- one more tick for each 40 after the first in the same frame;
- 2 frames for 41 to let the script go on.

With these, `frontier_engine_test` runs file 6, and its first walk, its second and the pair after them end in the
frames `tools/harness/frontier_tower_scene.py` logs: 116, 154 and 276 from the scene's first frame.

## Text

The text commands use the field's kind of message box, in the scene's own message bank, and fill its words from the
scene's own word slots, not the field scripts' buffers. `likely`, from the explainer's reading
(`~/pt-explainer/out/factory-cmds.txt`, part 3), except the keys below. The engine keeps them in
`frontier::State` (`boxOpen`, `text`, `words`, `menu`, `yesNo`) for whoever draws the scene; play shows the
text in the field's box, and draws neither menu yet (O241).

| Command | Operands | What |
|---|---|---|
| 15 | h M | message M in the box (opened if shut) at once; runs on |
| 16 | h M | message M at the player's text speed; waits until it is all out, not for a key |
| 17 | h M | as 16, with the printer's flag 1 (`guess`: A hurries it) |
| 18 | - | the box closes; the game asserts when none is open |
| 26, 27 | b X, b Y, b R, b B, h V | a menu at tile (X, Y), cursor on row R, B allowed when B is 1; V := 0xEEEE; yields a frame |
| 26, 27 | | labels: 26's are message bank 361's, 27's the scene's |
| 28 | h L, h H, h V | a row: label L, H kept (`guess`: a help line), giving V (0xFA kept as -3, 0xFFFD); at most 28 rows |
| 202 | b E | with 1, the menu's X is its right edge (each menu in file 1 has 202 1) |
| 29 | - | the menu shows; waits until V is not 0xEEEE: A gives the row's value (sound 0x5DC), B gives 0xFFFE when allowed |
| 31 | h V, b C | the YES/NO box, cursor on C; waits: V := 0 for YES, 1 for NO or B |
| 122 | b S, x N | word slot S: N in as many digits as it has |
| 123, 124 | b S | the player's name; the link partner's |
| 125 | b S, x M | move M's name (bank 647) |
| 126 | b S, x P, h F, b C | species P's name (bank 412), with F and C (`guess`: gender and count) |
| 127 | b S, x E | entry E of bank 624 |

### Keys

The game runs the scene once a pass of two frames (the explainer: its main loop waits two vblanks a pass), so it
reads keys on every second frame. `confirmed` by `tools/harness/frontier_text_keys.py` (8 ok) on 31 and on a 27
menu:
- a one-frame A on a pass frame is answered, and one on the other frame is not read;
- the script runs on two frames after the key for the YES/NO box, and four for the menu;
- down then A gives the second row;
- B gives 1 and 0xFFFE.

Which frames are pass frames shifts when a pass takes longer (the menu's came a frame off the box's). So the engine
takes a press in any frame and keeps only the delays: a one-frame tap off a pass frame, which the game drops, is
answered.

The other waits already count in frames as the harness measures them, passes included:

| Wait | Run |
|---|---|
| 20 after 19 | `tools/harness/frontier_tower_scene.py` |
| 56 | `tools/harness/frontier_tower_scene.py` |
| the walks | `tools/harness/frontier_tower_scene.py` |
| 5 | `tools/harness/frontier_wait.py` |

### Text pace

A message can itself wait for A (file 1's 0x10 does). 16 keeps its script for:

    n L + 2 frames, rounded up to an odd number of frames after 16

n is the letters and L the text speed's wait (8, 4 or 1). The script goes on in a pass.

`confirmed` by `tools/harness/frontier_text_pace.py` for messages 1 and 2 of bank 365 at each speed, which
`play_test` repeats. Frames (speed order settled from `tests/play_frontier_test.cpp`):

| Message | Speed 0, L 8 | Speed 1, L 4 | Speed 2, L 1 |
|---|---|---|---|
| 1 | 171 | 87 | 23 |
| 2 | 107 | 55 | 15 |

- That is a letter's wait and 2 frames more than the field's printer takes for the same letters (options.md, Text
  speed in the field).
- The engine adds them after play's box says the message is out, so the box's letters show up to a letter's wait
  earlier than the game's.
- Message 3, with a line break, took 6 and 2 frames more than this rule at slow and mid, and matched it at fast
  (`guess`: a line break's own wait).
- 17's hurrying is not measured.

`guess`es of the engine's:
- how the cursor moves: up and down, one row, stopping at the ends; either flips the YES/NO box;
- the number of word slots: 8; file 1 uses 0-5.

## The pictures

The facility scenes run the upper screen in BG mode 5: BG2 and BG3 are extended affine layers of 8-bit tiles, whose
map entries pick one of 16 palettes of 256 colours. The room is drawn by `src/apps/play_frontier_view.cpp`.

More row fields of the scene table, from the explainer's reading (`~/pt-explainer/out/frontier-draw.txt`,
`frontier-camera.txt`) and `confirmed` by `tools/harness/frontier_scene_rooms.py` where the table at the end says 0 px:

| Row field | What |
|---|---|
| +0x16, +0x18, +0x1A | BG3's screen, tiles and palettes, members of `resource/eng/frontier_graphic/frontier_bg.narc` |
| +0x1C, +0x1E, +0x20 | BG2's, or 0xFFFF for no BG2 |
| +0x22 | 1 when BG3's scroll is the camera's point |
| +0x23 | 1 when BG2's is too |

**Layers.** The layers do not wrap, and the backdrop is black. The start hooks of some scenes change the priorities:

| Scenes | BG2 priority | BG3 priority | BG2 |
|---|---|---|---|
| the others | 1 | 3 | shown |
| 3 | 3 | 2 | shown |
| 10, 16 | 2 | 3 | hidden |
| 12 | 2 | 3 | shown |

**The camera.**
- Each pass the camera's point becomes the record point (36's x and y) of the person in slot 31, less (120, 112),
  with no clamp. With no person there it keeps its value.
- 76's shake is added to it (`likely`), so it moves only what follows the camera.

In scene 5 that gives (-64, -80), as the game's registers and `frontier_engine_test` show. The game follows the
person along its walk; the engine does not move people yet, so its camera stays where 36 put the player (O241).

**The Factory.**
- 103 31 starts a task that moves BG2 down one pixel a pass, wrapping at 256, until 103 32: one every second frame in
  the harness (`confirmed`).
- 103 30 A puts BG3's tiles 3-28 across and 10-20 down in palette A (`likely`; no compared frame shows it).

The check compares the engine's room (`pt_frontier_room`) with the game's upper screen 300 frames after 708, outside
the sprites and above the message box:

| Scenes | Pixels that differ | Why |
|---|---|---|
| 4-9, 11-13 | 0 | `confirmed`: the room is the game's, its camera, layers and priorities included |
| 3 (Factory) | 24 of 35,312, in the middle of the floor | not known; 103 30's tint is not on at that frame |
| 10 (Hall) | most | the room matches by eye; the game lights the player with the hook's helper object and blends it over BG0 (not drawn) |
| 15, 16 (Arcade) | most | the room matches by eye at half the game's brightness in 15 (a fade) and under 16's BG0 blend (not drawn) |
| 0-2, 14 | all | not facility rooms: rows 0-2 stream their pictures and 14 makes its own object (not drawn) |

At frame 600 the Arcade's 15 has gone on to 16 and the Hall's camera has followed the player to (0, 208), so one frame
of each is not a check of every scene's room.

## Effects

Waits, effects, records and sounds. `likely`, from the explainer's reading (`~/pt-explainer/out/factory-cmds-2.txt`),
except where marked. The engine keeps the effects and particles in `frontier::State` for whoever draws the scene;
play draws none and lets each be over at once (O241).

| Command | Operands | What |
|---|---|---|
| 3 | x K | the scene changes to K (a `guess`: at entry 0, the game's 0xFFFF being the default); the script ends, as 4's |
| 5 | h N, h V | V := N; V drops by 1 every second frame and the script goes on when it is 0, 2 N frames on (`confirmed` by `tools/harness/frontier_wait.py`, N = 1, 2, 30; the explainer read one drop a pass) |
| 53, 54 | x N; - | the link's sync N and its reset: with no link, 53 yields a frame and 54 does nothing |
| 58 | - | waits for a new press of A or B |
| 63 | x E | room effect E (0-5, overlay 104's table) with sound 0x45F; waits until it is over (`guess`: the walks between the Factory's rooms) |
| 65, 66 | x S, x R, x C; x S | a particle system in slot S (0-7) from frontier_particle.narc member R, setting C's low byte; 66 frees it. The game asserts on a slot in use or empty |
| 67, 68 | x S, x E; - | emitter E of slot S starts; 68 waits until no emitter runs |
| 71 | h E | battle-start effect E of field_encounteffect.narc with sound 0x4B2; waits until it is over |
| 72, 74 | h R; h K | game record R + 1; score event K's points join the trainer score |
| 76 | x X, x Y, x F, x N | a shake by (X, Y), the offsets negated every F + 1 frames, N + 1 times (F and N bytes); runs on |
| 87 | x N | waits until sound N's player is quiet |
| 88, 89 | h M; - | the music changes to M (`guess`: or fades); 89 waits until it has |
| 108, 111 | - | the battle video's work is made and freed; the engine keeps no video |
| 119, 120 | - | the box's waiting icon shows and goes |

## Saves

Saving, battle points and battle videos. `likely`, from the explainer's reading
(`~/pt-explainer/out/factory-cmds.txt`, part 2), and run by `frontier_effects_test`.

| Command | Operands | What |
|---|---|---|
| 109 | h K, x A, x B, v R | the battle video of kind K is saved (B at most 9,999); R := 1 when saved, 0 when not. The engine keeps no videos: R := 0 at once (O244) |
| 112, 113 | v R | R := whether a video is stored, and the video's state; file 1 passes the video offer by on 113's 0. The engine gives 0 for both (O244) |
| 115 | v R | the field's save is written, as 301's, and the script waits until it is; R is not written |
| 130 | x N | N battle points to the player's (at most 9,999), and to game record 0x44; the game also adds a journal entry, which the engine does not keep |

## The Battle Tower's 132

132 (h S, x V, v R) works on the Tower's work block W, which field command 475 makes (script-commands/400-499.md,
Commands 474-476). The cases files 6-9 use are 2, 0x21-0x29, 0x2B, 0x2C, 0x2E, 0x37 (V 0 and 1), 0x3A, 0x3B and
0x64 (the explainer's reading, `~/pt-explainer/out/tower-work-cases.txt`).

`confirmed` by `tools/harness/frontier_tower_cases.py`, in modes 0, 1 and 2. It overwrites the scene's first command
in RAM with a list of cases and copies each result into a field variable with 61.

| S | What it does |
|---|---|
| 0x21 | R = the battle, W + 0xC |
| 0x22 | W + 0xD gains 1, the Tower's generator W + 8 steps once (x · 0x02E90EDD + 1; 0 became 1), W + 0xC gains 1; R = the new battle |
| 0x23 | R = 1 when bit 0 of W + 0x10 (the set over) is set, or when W + 0xC is past 7, which sets it; else 0 (as 477 35) |
| 0x24 | R = the streak W + 0x1A plus W + 0xD, at most 0xFFFF |
| 0x25 | The set's end, lost; below |
| 0x26 | The set's end, won; below |
| 0x27 | The challenge record (section 23 + 0x8E0) from W: its first byte gets bit 1 (saved) over the mode in bits 2-4, + 2 the battle W + 0xC, + 8 the four party slots, + 0xC the fourteen trainers, + 0x28 the generator |
| 0x28 | The battle's foe team, below |
| 0x29 | R = foe V's look (V 0 or 1): its class (+ 4 of the foe entry) found in overlay 104's table at file offset 0x115B8, 63 (class, look) u16 pairs; a class not in it, such as the empty second entry's 0, gives 3 |
| 0x2B | R = the mode, W + 0xF |
| 0x2C | bits 1-2 of W + 0x10 = V |
| 0x2E | The set's battle points, below; R gets them |
| 0x37 | a person's look: V 0, 0x61 for a girl (W + 0x11), else 0; V 1, in mode 2 the partner's, row (bits 5-7 of W + 0x10) of overlay 104's table at file offset 0x11FB4 (8 u16), else 0; V 2, those bits |
| 0x64 | R = 1 with no work block, else 0 |

The explainer's reading only (`likely`):

| S | What it does |
|---|---|
| 2 | 477 5 (the return point and flag 0x966) |
| 0x3A | clears W + 0x884, link state the engine does not keep |
| 0x3B | sets W + 0x8D6, link state the engine does not keep |
| 0x37 1 outside mode 2 | reads W + 0x12 (`guess`: a link friend's gender), which play has none of |

Every case files 6-9 use is played in modes 0 and 1. The ARM9's copy of the class table (0x020EBD98) holds the same
bytes in RAM; field command 477 41 reads it.

### The set's end and its points

0x25, 0x26 and 0x2E. `confirmed` by `tools/harness/frontier_tower_records.py`, in five cases in modes 0 and 1. It
set the mode's records, the points record and W + 0xD, then ran the cases:

| Record | Where |
|---|---|
| the best streak | Frontier record 2 × mode |
| the current streak | Frontier record 2 × mode + 1 |
| the points record | section 23 + 0x954: battle points |
| the "streak runs" flags | points record + 8 |
| the mode's counter of sets played | points record + 0xA + 2 × mode |

With s = the streak W + 0x1A plus the set's wins W + 0xD:

| When | What changes |
|---|---|
| either way | the best streak becomes the larger of it and s; the current streak becomes s |
| lost (0x25) | the mode's "streak runs" bit and counter are cleared; game record 0x1D gains W + 0xD |
| won (0x26) | the bit is set; the counter gains 1 (at most 0xFFFE); game record 0x1D gains 7; the trainer score gains score event 0xE's points |
| either way | game record 0xF gains 1 |
| either way, modes 1-3 | an s of 50 or more sets bit 4 of W + 0x10 (`guess`: a ribbon, 477 49) |

The points, 0x2E, go by the counter after the end (the ARM9's table at 0x020EBD30):

| Sets (the counter) | 0 | 1 | 2 | 3 | 4 | 5 | 6 | past 6 |
|---|---|---|---|---|---|---|---|---|
| Points | 0 | 3 | 3 | 4 | 4 | 5 | 5 | 7 |

- 20 when a print is won (bits 1-2 of W + 0x10).
- They join the battle points, at most 9,999, and game record 0x44 gains all of them.

The explainer's reading (`likely`):

| Modes | Points |
|---|---|
| 3 and 6 | 0, 8, 9, 11, 12, 14, 15 and then 18 (0x020EBD28) |
| 4 | by the rank at + 3 of the points record (0x020EBD44) |
| 5 | none, and the set's end does nothing |

Not kept: the teams the game copies to section 23 + 0xA14 in mode 0 (bytes written there, `confirmed`, layout not
read), the TV records and mode 4's journal entry.

### The foe team

0x28, in modes 0 and 1. `confirmed` by `tools/harness/frontier_tower_team.py`: it ran 475, 477 57 and 477 52 with a
pinned day seed, then the case, and compared the work block with a prediction from the ROM's sets
([frontier-sets.md](frontier-sets.md)): every field below, for three teams of 3, 3 and 4 members.

1. The trainer is W + 0x3E's entry for battle W + 0xC.
2. The team's sets are drawn from the trainer's list with the Tower's generator until it has W + 0xE members:

       set id = list[draw % n]

   A set whose species is already in the team draws again. A set whose held item (not 0) is already held draws again
   too, until 50 such redraws. After 50, the item rule stops and every member holds the slot's replacement instead:
   213, 157, 234, 217 (the explainer's reading, `likely`).
3. Two draws make the team's trainer id (low half, then high half).
4. Each member in turn takes two draws a try for its personality (low half, then high half), until the personality's
   nature (personality % 25) is the set's and it is not shiny for the trainer id.

| Member value | Rule |
|---|---|
| IVs | all six the same, by the trainer: 3 below 100, 6 below 120, 9 below 140, 12 below 160, 15 below 180, 18 below 200, 21 below 220, else 31 |
| Effort values | each stat the set flags gets 510 / the flagged count, at most 255 |
| Friendship | 0 for a member that knows Frustration (218), any other 255 |
| Ability | the species' second ability when it has one and the personality is odd, else its first |

The foe entry is at W + 0x78, 0x110 bytes:

| At | What |
|---|---|
| + 0 | the trainer |
| + 4 | its class |
| + 8 | its name |
| + 0x30 | the members, 0x38 bytes each |

| Member + | What |
|---|---|
| 0 | species |
| 2 | item |
| 4 | moves |
| 0xC | trainer id |
| 0x10 | personality |
| 0x14 | IVs |
| 0x18 | effort values |
| 0x20 | ability |
| 0x21 | friendship |
| 0x22 | name |

Play keeps the trainer, class and each member's fields except the ability and the names, which follow from them. It
refuses 0x28 in modes 2, 3 and 6 (two foes a battle).

## The Battle Tower's battle

Commands 133-138 work on the Tower's work block W (the explainer's reading, `likely` unless marked):

| Command | Operands | What the engine plays |
|---|---|---|
| 133 | b K | foe K's opening line in the box: entry 3 × its trainer (W + 0x78 + 0x110 × K) of bank 614, the single-play trainers' lines; it yields once and 58 waits for the key. A custom phrase in place of the line (a record's) and bank 613 in modes 3 and 6 are not played |
| 134 | - | W is freed; with none, nothing happens |
| 135 | - | the battle, below; the script waits until it is over. Refused outside mode 0 |
| 136 | v | v := 1 for a won battle, 0 for a loss, a forfeit or a draw (the game keeps it at W + 0x8CC too, which the engine does not); the streak, records and points come from 132 0x22 or 0x25 afterwards |
| 137, 138 | x x v, x v | a link partner's choice: refused, as link play is not made |

135 in mode 0:

| Part | What |
|---|---|
| Battle type | 0x81, a single trainer battle with the facility bit 0x80 |
| The player's team | copies of the W + 0xE party members W + 0x2A names, in that order, not the party's |
| The player's levels | each above level 50 at 50, with its stats worked out again (`confirmed` below) |
| The foe | the battle's trainer of 132 0x28, its members at level 50 with full HP and PP, every IV the team's and the ability by the personality |
| The trainer AI's flags | 7 (`confirmed`) |

`confirmed` by `tools/harness/frontier_tower_battle.py`, which:
1. gives three Pokémon (levels 50, 60 and 40);
2. makes the work block in mode 0 and replaces the scene's first 132 with `132 0x28`, 135 and 136;
3. picks 1, 0, 2;
4. holds each foe at 1 HP and the player's battler at full;
5. logs the battle in four seeds.

What it shows:
- the battle type, from the battle start's argument, is 0x81, and the set-up's four AI words are 7;
- the level 60 member, picked first, fights at level 50 with its own moves and types;
- with seed 0x12345678 the battle is won and 136 gives 1; the foes come in 315, 402, 47;
- with seed 0x55AA55AA and the level 40 water Piplup picked first, the team 7, 322, 453 comes in 7, 453, 322: the
  type score of the trainer's next Pokémon (battle.md, The trainer's next Pokémon) passes over Numel (fire and
  ground), as a story trainer's; this battle is won too and 136 gives 1;
- over the battle the save changes only in section 20 (the encrypted records, which change every step), the result
  variable the harness set, and 2 bytes at section 1 + 0x28 (not read): the party, bag, money and Pokédex are as
  before.

Three of the other seeds, and a run with the player's battler held at 1 HP, did not end within 30,000 frames (the
harness's A presses do not answer something; not looked into), so 136's 0 is not run.

## The Frontier's battles

What a facility's battle does differently from a story trainer's (the explainer's reading of the battle with the
facility bit, `likely` unless marked; the engine plays the Tower's, `sim::wild::beginFacility`):

| Part | What |
|---|---|
| The party | the battle works on the copies; the party is set aside and comes back as it was |
| What comes back | the Tower, the Factory and the Hall take nothing back; the Castle takes its copies back whole (frontier-castle.md, The battle); the Arcade only held items (not played yet) |
| Rewards | no experience or effort values, no prize and no money lost |
| Not used | no bag, no Pokédex marks (the Pokédex `confirmed` above), no SHIFT question |
| Obedience | always |
| The foe trainer | no items and no lines in the battle |
| BAG | shows a line that refuses it (bank 368, 593) and goes back to the menu |
| RUN | asks yes or no (955, the answers 940 and 941): no goes back to the menu with no turn played; yes prints 956 with the player's name and is a loss, for which 136 gives 0 |
| A draw | both sides' last Pokémon falling together; it counts as a loss. Not run, as the synthetic test has no move that faints both |
| A loss | wakes nobody: the scene goes on to 136 |

The BAG and RUN rows: all `confirmed` by `tools/harness/frontier_tower_menu.py`. Play does the same.

The AI's flags:

| Facility | Flags |
|---|---|
| the Tower | 7 |
| the Factory, Castle and Arcade | by the sets cleared: 0 for 0-1, 1 for 2-3, 7 for 4 or more (the Brains 7, single battles only) |
| the Hall | by rank + 1: 0 below 4, 1 for 4-7, 7 for 8 or more |
| a double battle | adds 0x80 |

`frontier_battle_test` plays the sim's rules and 133-138 on synthetic data; `play_test` builds the copies and foes and
keeps the result for 136.
