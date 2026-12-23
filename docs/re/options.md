# Options

The player's options: the word in the save that holds them, what each setting is, and the OPTIONS screen the field
menu opens. Engine: `src/sim/options.*` reads and writes the word, `src/apps/options_screen.*` is the screen
([design](../design/options.md)). Platinum US rev 0.

Where to look came from the explainer session (`~/pt-explainer/out/options.txt`). The claims below rest on harness
runs unless they say otherwise.

**Runs.** `tools/harness/options_picture.py` starts from `grass-jit.dst`, may set the word first (WORD=), opens the
screen (X, four Downs, A), presses KEYS= 30 frames apart and compares the upper screen with `options_screen_view`'s
picture for the same word and keys, and prints the word at the end. o1-o8: 0 pixels differ and the words are
equal. o9-o11 end with the screen closed, so they compare the word only: equal.

| Run | Word | Keys | What it shows |
|---|---|---|---|
| o1 | 0x0001 | none | the new game's word |
| o2 | 0x4ED2 | none | every row on a value other than its first |
| o3 | 0x0200 | Down ×5, Right | L = A; the frame row: TYPE 2 shown, the help line's frame changes at once |
| o4 | 0x0001 | Down ×3, Right ×2, Down ×4 | Down wraps from CLOSE to the first row |
| o5 | 0x0001 | Right, Down ×2, B | the question at FAST |
| o6 | 0x0001 | Right, Down ×2, B, wait, Down | YES/NO with the cursor on NO |
| o7 | 0x0001 | Down, Right, B | the question part printed, at MID |
| o8 | 0x0001 | Down, Right, B, waits | YES/NO after the question at MID |
| o9 | 0x0001 | Right, Down ×5, Right ×3, B, wait, A | YES: the screen closes, the word is 0x0C02 |
| o10 | 0x0001 | as o9, then Down, A | NO: the word is 0x0001 again |
| o11 | 0x0001 | as o9, then B | B at YES/NO: the word is 0x0001 again |

Sounds were read from the sound call at 0x02005748 (r0) in a scratch run of the same openings.

## The word

A u16 at block 0 + 0x64 (RAM 0x0227E214). A new game writes 0x0001. `confirmed`: o1 reads 1 there in a new game's
state; o2 and o3 write the word before the screen opens and the screen shows those values; o9 reads back 0x0C02 after
YES (FAST and TYPE 4 chosen).

| Bits | Setting | Values |
|---|---|---|
| 0-3 | Text speed | 0 SLOW, 1 MID, 2 FAST |
| 4-5 | Sound | 0 STEREO, 1 MONO |
| 6 | Battle style | 0 SHIFT, 1 SET |
| 7 | Battle scene | 0 ON, 1 OFF |
| 8-9 | Button mode | 0 NORMAL, 1 START = X, 2 L = A |
| 10-14 | Frame | 0-19, shown as TYPE 1-20 |
| 15 | not used | the screen keeps it (`likely`, explainer) |

Each value's place: `confirmed` by o2 (each row shows the choice its bits give). Values past a row's count (text
speed 3-15, sound 2-3, buttons 3, frame 20-31) were not tried; the engine shows them as the row's last choice (a
`guess`).

## What each setting changes

- **Text speed**: a message waits 8, 4 or 1 frames between letters at SLOW, MID or FAST. `confirmed` for the
  options screen's question: YES/NO comes 263, 136 and 39 frames after B at SLOW, MID and FAST, which is 32 letters
  at 8, 4 and 1 frames and 7 frames more (MID one frame later, not explained). The field's messages use the same
  waits, with the rules under "Text speed in the field" (`confirmed`).
- **Frame**: the message box of the field and most menus uses `graphic/pl_winframe.narc` member frame + 2 for its
  tiles and member frame + 25 for its colours. `confirmed` for the options screen's help line (o3: TYPE 2's frame
  matches); the field's box uses the same art (`likely`, explainer).
- **Battle scene**: OFF skips the move animations in battle (`confirmed` for one damaging move: 74 frames shorter; design/battle-view.md, Battle scene).
- **Battle style**: SET skips the question to switch when the foe sends out its next Pokémon (`confirmed`, battle.md, Battle style).
- **Sound**: MONO puts every voice at the centre (`confirmed`, design/play-audio.md, Mono).
- **Button mode**: START = X makes Start also count as X; L = A is expected to make L count as A (`guess`,
  explainer).

## Text speed in the field

Observed on the rival's mother's first message (bank 555, message 0) with both names 7 letters long, in runs of
`.harness/scratch/speed/speed.py` (A or B held over chosen frames) whose box pictures `match.py` matched against
`pt_play --message 555,0,PAGE,LETTERS` pictures. Frame 1 is the talk's press; L is the wait, 8, 4 or 1. `confirmed`
by those runs unless said.

- The box shows at frame 7, empty. The first letter comes the next frame, the second L−1 frames after it, then one
  every L frames. A space takes its L frames like a letter. After a line break the next letter comes L−1 frames
  later, not L. At MID the first page is out at frame 126.
- A held from the talk's press does not speed the text.
- A fresh A or B press while a page prints, seen in a pass's keys on a frame the printer waits for its next letter:
  that letter prints on the next frame, and from then to the page's end every frame with the key held prints one. The
  key may be let go and pressed again: held again, it prints at once. A key held since before the page started does
  nothing. After the box's first letter and after a line break the wait is L−1 frames, begun on the same frame, so
  with the key held they take no frame of their own. `confirmed` at MID by `tools/harness/menu_legend_letters.py` on
  763's first message (script-commands/700-799.md, Command 763), whose rule gives every letter's frame in nine runs.
  In the runs of this section a tap at 30 gives 33, then 37; held 30-59 gives a letter every frame from 33.
- A page after a wait to scroll (0x25BD): the last line moves up to the box's top line in 4 frames, from the frame a new
  box's first letter would print on; the page prints under it, its first letter 5 frames after the move ends.
  `confirmed` at MID in 763's scene (entries 21 and 22: the box's ink read line by line on every frame, two scrolls in
  a run with A every 30 frames; play then starts every later message on the game's frame). `likely` in the field's
  other messages, which the same printer prints, and at the other speeds, where L + 1 is taken for the 5.
- The press that turns the page: the new page's first letter 3 frames later (2 at FAST), then as after a fresh
  press. A tap at 150 gives 153, 157, 161; held 150-155 gives 153, 154, 155, 156 (a space), 160. FAST: 152, 153.
  SLOW, a tap at 300: 303, 311.
- Held over 150-152 the game gives 153, 154, 158, a letter at 154 though the key was up at 153. Holding A from the
  page turn's press at 150 to each frame h from 150 to 160 (`speed.py ROM 1 a 150 h+1`), the letters after 153 come
  in pairs of h: 150 and 151 give the same, so do 152 and 153, 154 and 155, 156 and 157, 158 and 159 (`confirmed`,
  eleven runs). "A letter at f when the key was held at f−1" fits all of them when "held" is the key as it was on the
  last of every second frame (150, 152, ...): the printer sees a held key only every second frame. What sets the
  parity is the main loop's: by the explainer's reading (`likely`), the game runs a 30 Hz loop of two frames a pass,
  reads the pad once at a pass's start (held, new and repeat at 0x021BF67C + 0x44, + 0x48, + 0x4C), and steps the
  text printers on both frames of a pass, so both see the same keys. No counter keeps the phase: it is the loop's
  rhythm, and shifts only when a pass runs long (a load). The script runner, menus and the field's process step once
  a pass. Play's printer takes A and B held from a pass's first frame (`apps::Game`, `passHeld_`); the five holds
  above are in `tests/play_scripts_test.cpp` (O101).

## The screen

The art (all `confirmed` by o1-o11):
- `graphic/config_gra.narc`: member 0's colours (row 0), member 1's tiles (tile 1 fills the backdrop), member 2's
  256 × 32 screen, the cursor's bar, drawn at y 24 + 16 × row in front of the rows' window.
- The rows' window: `pl_winframe` member 0 with colours 24, the window's colours `pl_font` member 6, at tile (1, 3),
  30 × 14 tiles.
- Words from bank 220: the title (entry 0) at pixel (10, 2); the rows' labels (entries 3, 6, 4, 5, 7, 8, 42) at the
  window's x 4, y 16 × row; the choices from entries 10, 17, 13, 15, 19 and 22, choice i at x 100 + 48 i. Button
  mode's choices follow each other, each the last one's width + 12 further. The frame row shows only the chosen TYPE,
  at x 148. The chosen choice uses the window's colours 3 and 4, the others 1 and 2.
- The help line: entries 43, 46, 44, 45, 47, 48 and 52 by row, in a message box of the frame the row now shows, the
  letters 4 pixels to the right of the field's.

Keys (`confirmed`, o4 and the sound runs):
- Up and Down move between the seven rows and wrap. Left and Right change the row's choice and wrap; CLOSE has none.
  Each move and change plays 0x5DC.
- B, or A on CLOSE, leaves. With nothing changed: 0x5DC, and the screen closes.
- With a change: no sound; the question (entry 49) prints letter by letter at the text speed now chosen (o5, o7).
  Keys wait while it prints. YES/NO (entries 50 and 51) then opens in the YES/NO menu's window at tile (25, 13),
  cursor on YES (o6, o8).
- At YES/NO, Up and Down move the cursor without wrapping, with 0x5DC only when it moves. A on YES plays 0x5DC and
  0x61B and keeps the changes (o9). A on NO, or B, plays 0x5DC and puts the word back as it was (o10, o11).
- The text speed is written to the word as it changes: o5 and o6 read 0x0002 while the question shows. NO puts it
  back (o10). The frame is not written until YES (o3 still reads 0x0200 with TYPE 2 shown).
