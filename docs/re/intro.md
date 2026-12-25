# The intro

What the game does between NEW GAME and the bedroom: Rowan's talk, the choice of look and the naming screen, which
runs twice (the player, then the rival). The page does not record the ROM revision; start states and CPU modes are in
Runs. The engine's screens are in [design/intro.md](../design/intro.md).

The explainer session (rule 2) said where the code is: the talk is overlay 73, and the naming screen is an app in the
ARM9 code. That is `likely` until a harness run below checks it; each claim says how the harness checked it.

## Runs

Every checker boots with the harness's fixed clock and an empty battery folder, or starts from a state that one of
them saved.

| Checker | Start | CPU | Checks |
|---|---|---|---|
| `tools/harness/intro_talk.py` | a boot, NEW GAME; saves `talk-sNNN-interp.dst` at states 2, 7, 90 and 96 | interpreter | Talk |
| `tools/harness/intro_timing.py` | a boot, NEW GAME, line 0 and the fade before line 1 | interpreter | Timing |
| `tools/harness/intro_changes.py` | `talk-s096-interp.dst`, the rival's YES/NO | interpreter | Figure changes, The closing |
| `tools/harness/intro_ball.py` | `talk-s047-interp.dst`, the talk at state 47 | interpreter | The ball |
| `tools/harness/intro_audio.py` | drives the talk as `intro_talk.py` does | interpreter | Sound |
| `tools/harness/intro_naming.py` | a new game; saves `intro-naming.dst` | JIT | Naming screen |

The talk's checkers run without the JIT because the talk's work moves between JIT and interpreter runs.

## Flow

Observed in harness runs from a boot with no battery save, pressing A through the talk (`confirmed` for this order;
the talk's steps are in Talk below):

1. Rowan's talk, then a menu of control info, adventure info or no info.
2. More talk; a Poké Ball on the bottom screen must be touched (A shows a "not that button" line instead).
3. Buneary, then the choice of look (boy or girl), a YES/NO, and the naming screen for the player.
4. "Your name is ...?" with a YES/NO; the rival's menu (a new name or four given names); the naming screen for the
   rival; a YES/NO; Rowan's closing talk; the scene before the bedroom.

## Talk

`tools/harness/intro_talk.py` checks the claims marked `confirmed` below in one run.

| What | Address | How | Confidence |
|---|---|---|---|
| Talk step | 0x021D2318 | called each frame with the talk's work as its first argument; the work's state is at +0x0C | |
| End of the talk | | state 109 | `confirmed` |
| A line | 0x021D1510 | prints a line, its entry in r1, from bank 389 | `confirmed`: each logged entry is the text on screen |
| A menu | 0x021D1648 | opens the info, yes/no and rival menus | |
| A menu before overlay 73 | 0x021D1648 | can run before overlay 73 is loaded, so the checker ignores it while the state is -1 | |

Lines in order with no info, the boy, YES each time and a given rival name (`confirmed`):

1. 0 (on black)
2. 1
3. the info menu
4. 16
5. 17
6. the ball
7. 19
8. 20
9. 21
10. the choice of look
11. 22
12. a YES/NO
13. 24
14. the naming screen
15. 25
16. a YES/NO
17. 27
18. 28
19. the rival menu
20. 29
21. a YES/NO
22. 30

Rowan comes in at state 3.

| Part | Fact | Confidence |
|---|---|---|
| Info menu | three rows from entry 31: control info, adventure info, no info | |
| Info menu | adventure info prints line 9; control info prints 6, 7 and 8, with touch tests between them (states 21-27); both return to the menu | `confirmed` for the lines |
| Info menu | the prompt shown again with the menu is line 1's last page | `guess` |
| Ball | a Poké Ball on the touch screen; only a touch on it goes on | `confirmed` in Flow |
| Choice of look | lines 22 and 23 ask about the boy and the girl | |
| Choice of look | lines 25 and 26 say the name back, +1 for the girl | |
| Choice of look | the girl's lines are from the bank, not seen in a run | `likely` |
| YES/NO | the words are entries 34 and 35 | |
| YES/NO | NO on the look's question goes back to the two figures | `guess`: no run has pressed NO |
| YES/NO | NO on the name's question goes back too, and the naming screen opens empty | `guess`: no run has pressed NO |
| Rival menu | five rows from entry 36 | |
| Rival menu | row 0 opens the naming screen for the rival | |
| Rival menu | rows 1-4 are given names | `confirmed` for row 1, whose name line 29 then shows |
| Buffers | lines 25 and 26 put buffer 0, the player's name | `confirmed` |
| Buffers | line 29 puts buffer 1, the rival's name | `confirmed` |

### Pictures

Archive 0x7D of the ARM9 table at 0x02100498 is `demo/intro/intro.narc`. Members `confirmed`: the engine's pictures
from them match the game's, Checked in [design/intro.md](../design/intro.md).

| What | Members |
|---|---|
| Background | tiles 0, screen 4, palette 3 |
| Figures | screen 23 |
| Rowan | tiles 19, palette 20, screen row 7 |
| The boy | tiles 9, palette 13, row 7 |
| The girl | tiles 14, palette 18, row 8 |
| The rival | tiles 21, palette 22, row 7 |
| The closing's shrink | the boy's four steps, tiles 42-45, on screen 23 with his colours (row 7) |
| The ball's Pokémon | not in intro.narc: species 427's front picture (The ball) |
| Not drawn by the engine | the boy's animation (tiles 10-12), the bottom screen's ball (0x1C, 0x1F-0x22, 0x28) |

| Place | Value | Confidence |
|---|---|---|
| Each figure | 48 pixels either side of the centre | `confirmed` for the girl's box; the boy's is 5 pixels off while he animates |
| The figure while a list menu (info or rival) is open | 48 pixels right of the centre | `confirmed` |
| The message box | the field's, at rows 144-191 | |

### Menus

`confirmed`.

| Part | Value |
|---|---|
| The window picture of the yes/no and rival menus | at (8, 16) |
| The window picture of the info menu | at (0, 16) |
| The info menu's width | 16 tiles |
| The rival menu's width | 14 tiles |
| A row's words | start 20 pixels into the window |

The menus' entries are in Talk.

### Timing

`confirmed` by `tools/harness/intro_timing.py`. P is a press's first held frame.

| Event | Frame |
|---|---|
| A page's letters | one every 4 frames |
| A space | prints nothing to see, but takes its 4 frames |
| A line's first letter after a line break | 3 frames after the break's turn |
| A new page's first letter | 3 frames after its press |
| Line 0's first letter | as its box first shows |
| Letters while A stays held | one a frame, from 2 or 3 frames after the hold |
| A tap of A | neither turns nor speeds the page |

After line 0's last press P:

1. Before the fade's first step, the screen is under 2% of the full light (a faint change at P + 10 was not
   looked into).
2. It fades in from black by 16 steps, on the frames

       P + 9 + 8L, L = 1 to 16

3. Line 1's first letter shows at P + 141 (Rowan comes in at state 3, Talk).

Not run:
- the timing of the other lines and menus, which the engine takes to be the same as line 0's (`guess`);
- when the box leaves at the start of the fade (between P + 3 and P + 9).

### Figure changes

`confirmed` by `tools/harness/intro_changes.py` (from the rival's YES/NO: YES, then line 30 to the closing) unless
marked. P is the press; B is the frame the talk's state moves after it:

| Press | B |
|---|---|
| A menu's press | P + 1 |
| A line's last press | P + 4 or P + 5: the game reads keys every other frame, so the press's frame parity decides |

| Event | Frame |
|---|---|
| The old figure fades out by 16 steps, leaving the background | B + 5, 7, ..., 35 |
| The new figure fades in by 16 steps | from B + 45 |
| The next line's first letter | B + 81 |
| The box after a menu's press | empty from P + 2 |
| The box after a line's press | keeps the page until the next line |

Each fade step changes the light above the box, and nothing else changes it.

After the rival's YES, Rowan comes back and line 30's first letter waits 63 frames more (P + 145), in a state that
ends by itself.

The closing, after line 30:

| Event | Frame |
|---|---|
| The box empties | B + 39 |
| The player fades in | from B + 107, 62 frames later than the others |
| The state reaches 107 (The closing) | B + 202 |

`likely`, from one survey run from a boot (frames from P, B = P + 5):

| Change | Event | Frame |
|---|---|---|
| The rival, after line 27 | fades in the same way | |
| The rival, after line 27 | line 28's first letter | P + 86 |
| Both figures, after line 20 | Rowan fades out | |
| Both figures, after line 20 | the boy fades in | from B + 45 |
| Both figures, after line 20 | the girl fades in | from B + 83 |
| Both figures, after line 20 | line 21's first letter | B + 119 |

The mix of a fading figure with the background is not measured. The engine takes each colour channel as k/16 of the
figure plus the rest of the background, in 5 bits (`guess`).

Not run: the info menu's light dip (states 41-42).

### The ball

`confirmed` by `tools/harness/intro_ball.py` (from talk-s047, the ball touched on P) unless marked. The explainer's
reading said where to look: species, layer, tint colour and the motion's formulas.

| Fact | Value |
|---|---|
| The box | empty from P + 2 |
| The Pokémon | species 427's front picture (pl_pokegra) |
| Its layer | main BG2, above the other layers |
| The engine's pictures | match the game's top screen with 0 pixels that differ at 5 bits a colour, on P + 56, 66, 86, 98, 126 and 150 |

**Flashes.** The DS's brightness up, BLDCNT 0x8B: BG0, BG1 and BG3, not the Pokémon's BG2. Each 5-bit channel c
becomes

    c + ((31 - c) * y >> 4)

| Frames | BLDY |
|---|---|
| P + 28-29 | 16 |
| then | 0 |
| P + 32, 34, 36 | 4, 8, 12 |
| P + 38-41 | 16 |
| from P + 42 | 15 down to 1, by one every 2 frames |
| from P + 72 | 0 |

**Motion.** The coloured part of the picture is 32 by 57 pixels, from (23, 16) in the 80 by 80 picture. It moves a
tick every 2 frames. The checker finds these on every frame from P + 52 to 130 with the picture wholly on the screen.

1. Thrown up and falling back, from P + 52, tick t = 0 to 17:

       v = 81t - 104 - floor(9t^2 / 2)
       top = 88 - (v >> 1), except top = 88 at t = 17
       left = 104 - min(t, 16)

2. Two hops, ticks k = 0 to 9, each with

       top = 88 - (27k - 3k^2)

   | Hop | From | Left |
   |---|---|---|
   | First | P + 88 | 88 + 2 min(k + 1, 9) |
   | Second | P + 108 | 106 - 4 min(k + 1, 9) |

3. It stands at (70, 88) from P + 126.

**Tint.** Each of row 8's colours, per 5-bit channel c, is

    (c (16 - e) + p e) >> 4, p = (28, 17, 26)

| Frames | e |
|---|---|
| before the Pokémon shows | 15 and 14 |
| from P + 52 (f frames from P) | 13 - floor((f - 52) / 6) |
| P + 124 | 1 |
| after P + 124 | stays at 1 |

The steps the checker sees are P + 52, 58, ..., 124.

**After the ball.**

| Event | Frame |
|---|---|
| Line 19's first letter | P + 213 |
| After line 19's last press, with B as in Figure changes: the box is empty | from B + 1 |
| The Pokémon fades out by 16 steps; the light above the box changes on those frames only | B + 5, 7, ..., 35 |
| Line 20's first letter | B + 103 |

The mix of the fading Pokémon is the figures' (`guess`).

Not drawn by the engine:
- the bottom screen's ball opening (sub BG2, members 0x21 then 0x22) and the Pokémon's copy that rises out of the
  bottom screen first (`likely`, the explainer's reading);
- the cry.

### The closing

`confirmed` by `tools/harness/intro_changes.py` (the boy, from line 30) unless marked. S is the frame the talk's
state reaches 107.

| Event | Frame |
|---|---|
| The player's figure gives way to the shrink's four steps (members 42-45, largest first) | S + 3, 21, 39 and 57 |
| The state moves to 108 (`likely`, one probe run) | S + 74 |
| The state moves to 109 (`likely`, one probe run) | S + 76 |
| Both screens darken | S + 79, 81, ..., 89 |
| Black | from S + 89 |

Each shrink step uses only colours 14 and 15 of the player's row. The engine's pictures of the four steps match the
game's top screen with 0 pixels that differ at 5 bits a colour.

The darkening is the DS's master brightness, at levels 2, 5, 7, 10, 13 and 16 on S + 79, 81, ..., 89. Each 5-bit
channel c becomes

    c - (c * level >> 4)

`guess`: the girl's steps are members 46-49. They are made like 42-45 (16 by 8 tiles, colours 14 and 15 with counts
close to the boy's), but the girl's closing is not run.

Not run: what the game shows after the black (the bedroom's fade in).

### Sound

`confirmed` by `tools/harness/intro_audio.py` unless marked. It drives the talk as `intro_talk.py` does and logs each
call of the sound routines with the frame, the talk's state and the caller. The explainer named the routines and the
ids.

| Routine | Address |
|---|---|
| Sequence start | 0x0200549C |
| Sound effect | 0x02005748 |
| Music fade | 0x0200564C |
| Cry | 0x02005844 |

| What | Sound | When |
|---|---|---|
| Music | sequence 0x405 | starts 6 frames after line 0's last page sound; nothing else in the talk starts one |
| A start in state 0 | | stopped 2 frames later, so it is not heard |
| Music fade | to 0 over 50 frames | 4 frames after line 30's last page sound; nothing starts it again, so the closing is silent |
| The press that ends each page of every line, the last page too | 0x5DC (SEQ_SE_DP_SELECT, from the message printer) | each line gets as many as it has pages |
| Each cursor move and choice in the info menu, the YES/NO menus and the rival menu | 0x5DC | |
| The ball's touch | nothing | |
| The ball | 0x706 | 23 frames after the touch |
| The cry of 427 (Buneary), with no pan, volume or pitch given | cry | 127 frames after 0x706, as its last hop lands |
| A letter on the naming screen | 0x5EB | the naming screen's, not the talk's |
| OK on the naming screen | 0x5E2 | the naming screen's, not the talk's |
| Left and Right in the choice of look (`likely`, the explainer's reading, not run) | 0x5DC | |
| The info pages' turns, B included (`likely`, the explainer's reading, not run) | 0x5DC | |

Each 0x5DC of a press comes while the press is held: on its first or second frame (keys are read every other frame),
but for 2 of 39 on its third, presses that came as a page's last letters printed (not looked into).

## Naming screen

`tools/harness/intro_naming.py` checks each claim below in one run from a new game (`confirmed` for every row).

| What | Where and how |
|---|---|
| Name buffer | 0x022DFA60: seven u16 slots, 0x0001 when empty, then 0xFFFF. A deleted letter's slot becomes 0xFFFF |
| Cursor | x at 0x022DF9A4 (0-12), y at 0x022DF9A8 (0 the button row, 1-5 the keys); starts at (0, 1), hidden |
| Live key grid | 0x022DF9C2: 6 rows of 13 u16; row 0 the buttons, rows 1-5 the page's keys |
| Button row | Three page tabs of two columns each, a gap of two columns, BACK over three, OK over two |
| Prompt | Bank 422: entry 0 for the player, 3 for the rival, in the field's message box on the top screen |

### Keys

Each page is five rows of 13 character codes in the ARM9 code, read where the code is loaded (0x02000000). 0x1DE is a
space key, which types 0x1DE.

| Page | Rows (RAM addresses) | What they hold |
|---|---|---|
| Capitals | 0x020F261C, 0x020F2638, 0x020F2654, 0x020F25C8, 0x020F2600 | A-Z and six signs; a row of spaces; 0-9 |
| Small letters | 0x020F268C, 0x020F26A8, 0x020F27F8, 0x020F26FC, 0x020F27C0 | a-z and the same signs; spaces; 0-9 |
| Others | 0x020F2734, 0x020F276C, 0x020F2788, 0x020F27A4, 0x020F27DC | signs |

### Cursor and keys

| Key | Where | Effect |
|---|---|---|
| The first press | | only shows the cursor |
| Left, Right | key rows | wrap over 13 columns |
| Up, Down | key rows | keep the column and wrap over the six rows; under the gap they pass the button row |
| Right | button row | to the next item's first column, passing the gap and wrapping |
| Left | button row | to the previous item's last column, passing the gap and wrapping |
| A | a key | types the key under the cursor into the next slot |
| A | a key, after the seventh letter | types nothing (the seventh letter puts the cursor on OK) |
| A | a tab | shows its page |
| A | BACK | deletes the last letter |
| A | OK | ends the screen |
| B | | deletes the last letter |
| SELECT | | shows the next page |
| START | | puts the cursor on OK |

OK with no letters ends the screen with a given name: the next line names the player (seen once, the boy's screen).
The explainer says it is a name from bank 427 picked with one draw of the game's RNG, `likely`; not checked (O82):

| Screen | Entry |
|---|---|
| Boy | the draw mod 18 |
| Girl | 18 + the draw mod 18 |
| Rival | 88 + the draw mod 2 |

The names reach the save at block 0 offset 0x68 (the player) and 0x27E8 (the rival), as [new-game.md](new-game.md)
says (`confirmed`, one run each):

| Typed | Saved |
|---|---|
| The player: C, M, OK | 0x12D 0x137 0xFFFF |
| The rival: B | 0x12C 0xFFFF |

The checker presses START and SELECT by their bits in the library's keypad word: bit 2 is SELECT and bit 3 START.
