# The intro

What the game does between NEW GAME and the bedroom: Rowan's talk, the choice of look and the naming screen, which
runs twice (the player, then the rival). The engine's screens are in [design/intro.md](../design/intro.md).

Where the code is came from the explainer session (rule 2), `likely` until a harness run below checks it: the talk is
overlay 73, and the naming screen is an app in the ARM9 code. Each claim says how the harness checked it.

## Flow

Observed in harness runs from a boot with no battery save, pressing A through the talk (`confirmed` for this order;
the talk's steps are in Talk below):

1. Rowan's talk, then a menu of control info, adventure info or no info.
2. More talk; a Poké Ball on the bottom screen must be touched (A shows a "not that button" line instead).
3. Buneary, then the choice of look (boy or girl), a YES/NO, and the naming screen for the player.
4. "Your name is ...?" with a YES/NO; the rival's menu (a new name or four given names); the naming screen for the
   rival; a YES/NO; Rowan's closing talk; the scene before the bedroom.

## Talk

`tools/harness/intro_talk.py` drives the talk without the JIT (the talk's work moves between JIT and interpreter runs)
and checks the claims marked `confirmed` below in one run.

| What | Where and how |
|---|---|
| Talk step | 0x021D2318, called each frame with the talk's work as its first argument; the work's state is at +0x0C. The talk ends at state 109 (`confirmed`) |
| A line | 0x021D1510 prints a line, its entry in r1, from bank 389 (`confirmed`: each logged entry is the text on screen) |
| A menu | 0x021D1648 opens the info, yes/no and rival menus; it can run before overlay 73 is loaded, so the checker ignores it while the state is -1 |

Lines in order with no info, the boy, YES each time and a given rival name (`confirmed`): 0, 1, the info menu, 16, 17,
the ball, 19, 20, 21, the choice of look, 22, a YES/NO, 24, the naming screen, 25, a YES/NO, 27, 28, the rival menu,
29, a YES/NO, 30. Line 0 shows on black and Rowan comes in at state 3.

- **Info menu**: three rows from entry 31 (control info, adventure info, no info). Adventure info prints line 9;
  control info prints 6, 7 and 8 with touch tests between them (states 21-27). Both return to the menu (`confirmed`
  for the lines; the prompt shown again with the menu is line 1's last page, a `guess`).
- **Ball**: a Poké Ball on the touch screen; only a touch on it goes on (`confirmed` in the flow above).
- **Choice of look**: lines 22 and 23 ask about the boy and the girl, 25 and 26 say the name back (+1 for the girl);
  the girl's lines are from the bank, not seen in a run (`likely`).
- **YES/NO**: the words are entries 34 and 35. NO on the look's question goes back to the two figures; NO on the
  name's goes back too, and the naming screen opens empty (a `guess`: no run has pressed NO).
- **Rival menu**: five rows from entry 36: row 0 opens the naming screen for the rival; rows 1-4 are given names
  (`confirmed` for row 1, whose name line 29 then shows).
- **Buffers**: lines 25 and 26 put buffer 0, the player's name; line 29 puts buffer 1, the rival's (`confirmed`).

### Pictures

Archive 0x7D of the ARM9 table at 0x02100498 is `demo/intro/intro.narc`. Members (`confirmed`: the engine's pictures
from them match the game's, Checked in [design/intro.md](../design/intro.md)):

| What | Members |
|---|---|
| Background | tiles 0, screen 4, palette 3 |
| Figures | screen 23; Rowan tiles 19 palette 20, screen row 7; the boy 9 / 13, row 7; the girl 14 / 18, row 8; the rival 21 / 22, row 7 |
| The closing's shrink | the boy's four steps, tiles 42-45, on screen 23 with his colours (row 7) |
| The ball's Pokémon | not in intro.narc: species 427's front picture (The ball) |
| Not drawn by the engine | the boy's animation (tiles 10-12), the bottom screen's ball (0x1C, 0x1F-0x22, 0x28) |

- Both figures stand 48 pixels either side of the centre (`confirmed` for the girl's box; the boy's is 5 pixels off
  while he animates).
- While a list menu (info or rival) is open, the figure stands 48 pixels right of the centre (`confirmed`).
- The menus' window picture is at (8, 16) for the yes/no and rival menus and at (0, 16) for the info menu; the info
  menu is 16 tiles wide and the rival menu 14; a row's words start 20 pixels into the window (`confirmed`).
- The message box is the field's, at rows 144-191.

### Timing

`confirmed` by `tools/harness/intro_timing.py` (from a boot, NEW GAME, line 0 and the fade before line 1; frames are
counted from a press's first held frame, P):

- A page prints a letter every 4 frames; a space prints nothing to see but takes its 4 frames. A line's first letter
  after a line break comes 3 frames after the break's turn, as does a new page's first letter after its press. Line 0's
  first letter shows as its box first shows.
- While A stays held, a letter a frame, from 2 or 3 frames after the hold; a tap of A neither turns nor speeds the page.
- After line 0's last press, the screen fades in from black by 16 steps on the frames P + 9 + 8L (L 1 to 16), under 2% of the full
  light before (a faint change at P + 10 was not looked into), and line 1's first letter shows at P + 141 (Rowan comes in at state 3; intro_talk.py).

Not run: the timing of the other lines and menus, which the engine takes to be the same as line 0's (`guess`); when
the box leaves at the start of the fade (between P + 3 and P + 9).

### Figure changes

`confirmed` by `tools/harness/intro_changes.py` (from the rival's YES/NO: YES, then line 30 to the closing) unless
marked. B is the frame the talk's state moves after the press P: P + 1 after a menu's press, P + 4 or P + 5 after a
line's last press (the game reads keys every other frame, so the press's frame parity decides).

- The old figure fades out by 16 steps on B + 5, 7, ..., 35, leaving the background. The new one fades in by 16 steps
  from B + 45, and the next line's first letter shows on B + 81. Each step changes the light above the box, and
  nothing else changes it.
- After a menu's press the box is empty from P + 2; after a line's press it keeps the page until the next line.
- After the rival's YES, Rowan comes back and line 30's first letter waits 63 frames more (P + 145), in a state that
  ends by itself.
- The closing, after line 30: the box empties on B + 39, the player fades in from B + 107 (62 frames later than the
  others), and the state reaches 107 on B + 202 (The closing).
- `likely`, from one survey run from a boot (frames from P, B = P + 5): the rival after line 27 fades in the same way,
  with line 28's first letter on P + 86. Both figures after line 20: Rowan fades out, the boy fades in from B + 45 and
  the girl from B + 83, and line 21's first letter shows on B + 119. The mix of a fading figure with the background
  is not measured. The engine takes each colour channel as k/16 of the figure plus the rest of the background, in
  5 bits (`guess`).
- Not run: the info menu's light dip (states 41-42).

### The ball

`confirmed` by `tools/harness/intro_ball.py` (from talk-s047, the ball touched on P) unless marked; the explainer's
reading said where to look (species, layer, tint colour and the motion's formulas).

- The box is empty from P + 2. The Pokémon is species 427's front picture (pl_pokegra), on main BG2 above the other
  layers; the engine's pictures on P + 56, 66, 86, 98, 126 and 150 match the game's top screen with 0 pixels that
  differ at 5 bits a colour.
- The flashes are the DS's brightness up (BLDCNT 0x8B: BG0, BG1 and BG3, not the Pokémon's BG2), each 5-bit channel
  c becoming c + ((31 - c) * y >> 4). BLDY shows 16 on P + 28-29, 0, then 4, 8, 12 on P + 32, 34, 36, 16 on
  P + 38-41, and 15 down to 1 by one every 2 frames from P + 42, 0 from P + 72.
- The coloured part of the picture (32 by 57 pixels, from (23, 16) in the 80 by 80 picture) moves a tick every 2
  frames. Thrown up and falling back from P + 52: tick t (0-17) has its top at 88 - (v >> 1), v = 81t - 104 -
  floor(9t^2 / 2) (88 at t = 17), and its left at 104 - min(t, 16). Then two hops of ticks k (0-9), top 88 - (27k -
  3k^2): from P + 88, left 88 + 2 min(k + 1, 9); from P + 108, left 106 - 4 min(k + 1, 9). It stands at (70, 88) from
  P + 126. The checker finds these on every frame from P + 52 to 130 with the picture wholly on the screen.
- The tint: each of row 8's colours is (c (16 - e) + p e) >> 4 per 5-bit channel, p = (28, 17, 26). From P + 52,
  e = 13 - floor((f - 52) / 6), down to 1 on P + 124, and stays at 1 (the steps the checker sees are P + 52, 58, ...,
  124); e is 15 and 14 before the Pokémon shows.
- Line 19's first letter shows on P + 213. After line 19's last press, B as in Figure changes: the box is empty from
  B + 1, the Pokémon fades out by 16 steps on B + 5, 7, ..., 35 (the light above the box changes on those only), and
  line 20's first letter shows on B + 103. The mix of the fading Pokémon is the figures' (`guess`).
- Not drawn by the engine: the bottom screen's ball opening (sub BG2, members 0x21 then 0x22) and the Pokémon's copy
  that rises out of the bottom screen first (`likely`, the explainer's reading); the cry.

### The closing

`confirmed` by `tools/harness/intro_changes.py` (the boy, from line 30), frames from S, the frame the talk's state
reaches 107:

- The player's figure gives way to the shrink's four steps (members 42-45, largest first) on S + 3, 21, 39 and 57.
  Each step uses only colours 14 and 15 of the player's row; the engine's pictures of the four steps match the game's
  top screen with 0 pixels that differ at 5 bits a colour. `likely`, from one probe run: the state moves to 108 on S + 74 and 109 on S + 76.
- Both screens then darken by the DS's master brightness, each 5-bit channel c becoming c - (c * level >> 4), at
  levels 2, 5, 7, 10, 13 and 16 on S + 79, 81, ..., 89: black from S + 89.
- `guess`: the girl's steps are members 46-49. They are made like 42-45 (16 by 8 tiles, colours 14 and 15 with
  counts close to the boy's), but the girl's closing is not run.
- Not run: what the game shows after the black (the bedroom's fade in).

### Sound

`confirmed` by `tools/harness/intro_audio.py`, which drives the talk as `intro_talk.py` does and logs each call of the
sound routines (the explainer named them and the ids): sequence start 0x0200549C, sound effect 0x02005748, music fade
0x0200564C and cry 0x02005844, with the frame, the talk's state and the caller.

- The music is sequence 0x405. It starts 6 frames after line 0's last page sound, and nothing else in the talk starts
  one (a start in state 0 is stopped 2 frames later, so it is not heard). 4 frames after line 30's last page sound the
  music fades to 0 over 50 frames; nothing starts it again, so the closing is silent.
- The press that ends each page of every line plays 0x5DC (SEQ_SE_DP_SELECT, from the message printer), the last page
  too: each line gets as many as it has pages. So does each cursor move and choice in the info menu, the YES/NO menus
  and the rival menu. Each comes while the press is held: on its first or second frame (keys are read every other
  frame), but for 2 of 39 on its third, presses that came as a page's last letters printed (not looked into).
- The ball: 0x706 23 frames after the touch, then the cry of 427 (Buneary), with no pan, volume or pitch given, 127
  frames after it, as its last hop lands. Nothing plays for the touch itself.
- The naming screen plays its own 0x5EB (a letter) and 0x5E2 (OK); those are the naming screen's, not the talk's.
- `likely`, the explainer's reading, not run: Left and Right in the choice of look play 0x5DC, and so do the info
  pages' turns, B included.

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

- The first press only shows the cursor.
- On key rows Left and Right wrap over 13 columns. Up and Down keep the column and wrap over the six rows; under the
  gap they pass the button row.
- On the button row Right goes to the next item's first column and Left to the previous item's last, passing the gap
  and wrapping.
- A types the key under the cursor into the next slot; the seventh letter puts the cursor on OK, and A on a key then
  types nothing. A on a tab shows its page; on BACK it deletes the last letter; on OK it ends the screen.
- B deletes the last letter. SELECT shows the next page. START puts the cursor on OK.
- OK with no letters ends the screen with a given name: the next line names the player (seen once, the boy's screen).
  The explainer says it is a name from bank 427 picked with one draw of the game's RNG (boy: the draw mod 18; girl:
  18 + the draw mod 18; rival: 88 + the draw mod 2), `likely`; not checked (O82).

The names reach the save at block 0 offset 0x68 (the player) and 0x27E8 (the rival), as [new-game.md](new-game.md)
says: a run that typed C, M and OK saved 0x12D 0x137 0xFFFF there, and the rival's B saved 0x12C 0xFFFF (`confirmed`,
one run each).

The checker presses START and SELECT by their bits in the library's keypad word: bit 2 is SELECT and bit 3 START.
