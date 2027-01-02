# Options

The options word in the save, what each setting changes, and the OPTIONS screen that the field menu opens.
Platinum US rev 0; runs start from `grass-jit.dst` unless a section names another start. The runs do not record the
CPU mode.

Code: `src/sim/options.*` reads and writes the word; `src/apps/options_screen.*` is the screen
([design](../design/options.md)). The explainer session said where to look (`~/pt-explainer/out/options.txt`); every
claim rests on a harness run unless its row names the explainer.

## Runs

`tools/harness/options_picture.py`:

1. Start from `grass-jit.dst`, and write the word if WORD= is given.
2. Open the screen: X, four Downs, A.
3. Press KEYS=, 30 frames apart.
4. Compare the upper screen with `options_screen_view`'s picture for the same word and keys, and print the word.

o1-o8 compare the picture and the word: 0 pixels differ, and the words are equal. o9-o11 end with the screen closed
and compare only the word: equal.

| Run | Word | Keys | Shows |
|---|---|---|---|
| o1 | 0x0001 | none | the new game's word |
| o2 | 0x4ED2 | none | every row on a value other than its first |
| o3 | 0x0200 | Down ×5, Right | L = A; the frame row at TYPE 2, and the help line's frame changes at once |
| o4 | 0x0001 | Down ×3, Right ×2, Down ×4 | Down wraps from CLOSE to the first row |
| o5 | 0x0001 | Right, Down ×2, B | the question at FAST |
| o6 | 0x0001 | Right, Down ×2, B, wait, Down | YES/NO with the cursor on NO |
| o7 | 0x0001 | Down, Right, B | the question part printed, at MID |
| o8 | 0x0001 | Down, Right, B, waits | YES/NO after the question at MID |
| o9 | 0x0001 | Right, Down ×5, Right ×3, B, wait, A | YES: the screen closes, and the word is 0x0C02 |
| o10 | 0x0001 | as o9, then Down, A | NO: the word is 0x0001 again |
| o11 | 0x0001 | as o9, then B | B at YES/NO: the word is 0x0001 again |

## The word

A u16 at block 0 + 0x64 (RAM 0x0227E214). `confirmed`:

| Fact | Evidence |
|---|---|
| The place | o2 and o3 write the word before the screen opens; the screen shows those values |
| A new game writes 0x0001 | o1 reads 1 there in a new game's state |
| YES writes the word | o9 reads back 0x0C02 after YES with FAST and TYPE 4 chosen |

Each row of the screen shows the choice that its bits give: `confirmed` by o2, except bit 15. Values past a row's
count were not tried; the engine shows them as the row's last choice (`guess`).

| Bits | Setting | Values | Not tried |
|---|---|---|---|
| 0-3 | Text speed | 0 SLOW, 1 MID, 2 FAST | 3-15 |
| 4-5 | Sound | 0 STEREO, 1 MONO | 2-3 |
| 6 | Battle style | 0 SHIFT, 1 SET | |
| 7 | Battle scene | 0 ON, 1 OFF | |
| 8-9 | Button mode | 0 NORMAL, 1 START = X, 2 L = A | 3 |
| 10-14 | Frame | 0-19, shown as TYPE 1-20 | 20-31 |
| 15 | not used; the screen keeps it (`likely`, explainer) | | |

## What each setting changes

| Setting | Effect | Confidence | Evidence |
|---|---|---|---|
| Text speed | a message waits 8, 4 or 1 frames between letters at SLOW, MID or FAST | `confirmed` | the screen's question, below; the field: [Text speed in the field](#text-speed-in-the-field) |
| Frame | the screen's help line uses `graphic/pl_winframe.narc` member frame + 2 for its tiles and member frame + 25 for its colours | `confirmed` | o3: TYPE 2's frame matches |
| Frame | the message box of the field and of most menus uses the same art | `likely` | explainer |
| Battle scene | OFF skips the move animations in battle | `confirmed` for one damaging move, 74 frames shorter | design/battle-view.md, Battle scene |
| Battle style | SET skips the question to switch when the foe sends out its next Pokémon | `confirmed` | battle.md, Battle style |
| Sound | MONO puts every voice at the centre | `confirmed` | design/play-audio.md, Mono |
| Button mode | START = X makes Start also count as X | `guess` | explainer |
| Button mode | L = A is expected to make L count as A | `guess` | explainer |

The screen's question has 32 letters. YES/NO opens this many frames after B (`confirmed`):

    frames = 32 × wait + 7

| Speed | Wait | Frames seen | Formula |
|---|---|---|---|
| SLOW | 8 | 263 | 263 |
| MID | 4 | 136 | 135; the extra frame is not explained |
| FAST | 1 | 39 | 39 |

## Text speed in the field

Seen on the rival's mother's first message (bank 555, message 0), with both names 7 letters long. The runs of
`.harness/scratch/speed/speed.py` hold A or B over chosen frames; `match.py` matched their box pictures against
`pt_play --message 555,0,PAGE,LETTERS` pictures. Frame 1 is the talk's press, and L is the wait (8, 4 or 1). Every
claim is `confirmed` by those runs unless it says otherwise.

### Letters

| Letter | Frame |
|---|---|
| none: the box shows, empty | 7 |
| first | 8 |
| second | first + L − 1 |
| each later one | previous + L |
| a space | previous + L, as a letter |
| first after a line break | previous + L − 1 |
| last of the first page, at MID | 126 |

### Keys while a page prints

| Key | Effect |
|---|---|
| A held from the talk's press | none: the text does not speed up |
| A key held from before the page started | none |
| A fresh A or B press, seen in a pass's keys on a frame where the printer waits for its next letter | that letter prints on the next frame |
| The key held after that press | one letter each frame, to the page's end |
| The key released and pressed again | prints at once when held again |
| The key held after the box's first letter or a line break | the wait of L − 1 starts on the same frame, so the wait takes no frame of its own |

Rows 2-6 are also `confirmed` at MID by `tools/harness/menu_legend_letters.py` on 763's first message
(script-commands/700-799.md, Command 763): its rule gives the frame of every letter in nine runs. In the speed runs,
a tap at 30 gives letters at 33 and 37; a key held 30-59 gives a letter each frame from 33.

### A page after a wait to scroll (0x25BD)

1. The last line moves up to the box's top line in 4 frames, starting on the frame a new box's first letter would
   print.
2. The new page prints under it. Its first letter comes 5 frames after the move ends.

| Where | Confidence | Evidence |
|---|---|---|
| MID, in 763's scene | `confirmed` | entries 21 and 22: the box's ink read line by line on every frame, two scrolls in a run with A every 30 frames; play then starts every later message on the game's frame |
| The field's other messages | `likely` | the same printer prints them |
| SLOW and FAST, with L + 1 frames for the 5 | `likely` | |

### The press that turns the page

The press counts on the frame that reads the keys (below). The new page's first letter comes 3 frames after it (2 at
FAST), or 2 after a page that a key had sped: `confirmed` at MID by `tools/harness/field_turn_page.py`, 14 runs that
turn the page with A held 1 to 6 frames, from both frames of a pass. That sped case at SLOW and FAST was not run; the
engine takes 2 there too. After the first letter, the letters come as after a fresh press. The speeds of these cases
are those of `tests/play_scripts_test.cpp`, which replays the runs.

| Speed | Key | Letters at frames |
|---|---|---|
| MID | tap at 150 | 153, 157, 161 |
| MID | held 150-155 | 153, 154, 155, 156 (a space), 160 |
| FAST | tap at 150 | 152, 153 |
| SLOW | tap at 300 | 303, 311 |

### Held keys are seen every second frame

A held 150-152 gives 153, 154, 158: a letter at 154, though A was up at 153.

Eleven runs hold A from the page turn's press at 150 to each last frame h from 150 to 160 (`speed.py ROM 1 a 150 h+1`).
The letters after 153 are the same for h in each pair (`confirmed`): 150 and 151, 152 and 153, 154 and 155, 156 and
157, 158 and 159.

One rule fits every run: a letter prints at f when the key was held at f − 1, where "held" is the key as it was on
the last frame of each pair, every second frame (150, 152, ...). So the printer sees a held key only every second frame.

The main loop sets the parity. By the explainer's reading (`likely`):

1. The game runs a 30 Hz loop of two frames a pass.
2. It reads the pad once at a pass's start: held, new and repeat at 0x021BF67C + 0x44, + 0x48 and + 0x4C.
3. It steps the text printers on both frames of a pass, so both frames see the same keys.
4. No counter keeps the phase: it is the loop's rhythm, and it shifts only when a pass runs long (a load).
5. The script runner, the menus and the field's process step once a pass.

The reads are `confirmed` by `field_match.py`, which writes down each frame on which the held keys are stored: every
second one. In its 24,256 frames the rhythm moves by a frame 28 times, among them 3 frames after each of the two YES/NO
choices (62) of Route 201's scene. Of that scene's 187 script words 161 are read on such a frame; the other 26 stand in
two bursts, at 12,038 and 17,108, and the rhythm moves at 17,110.

Engine: play's printer takes A and B held from a pass's first frame (`apps::Game`, `passHeld_`). The five holds
above are in `tests/play_scripts_test.cpp` (O101).

## The screen

### Art

`confirmed` by o1-o11.

| Part | Source | Place |
|---|---|---|
| Colours | `graphic/config_gra.narc` member 0 | row 0 |
| Tiles | `config_gra` member 1 | tile 1 fills the backdrop |
| The cursor's bar | `config_gra` member 2, a 256 × 32 screen | y 24 + 16 × row, in front of the rows' window |
| The rows' window | `pl_winframe` member 0, colours 24 | tile (1, 3), 30 × 14 tiles |
| The window's colours | `pl_font` member 6 | |

### Words

`confirmed` by o1-o11. All words are in bank 220.

| Text | Entries | Place |
|---|---|---|
| Title | 0 | pixel (10, 2) |
| Row labels | 3, 6, 4, 5, 7, 8, 42 | the window's x 4, y 16 × row |
| Choices | 10, 17, 13, 15, 19, 22 | choice i at x 100 + 48 i; Button mode's: each the last one's width + 12 further |
| Frame row's choice | | only the chosen TYPE, at x 148 |
| Help line | 43, 46, 44, 45, 47, 48, 52, by row | a message box in the frame that the row shows now; letters 4 pixels right of the field's |

The chosen choice uses the window's colours 3 and 4; the others use 1 and 2.

### Keys

`confirmed` by o4 and the sound runs, here and in Leaving and Sounds.

| Key | Effect |
|---|---|
| Up, Down | move between the seven rows, with wrap |
| Left, Right | change the row's choice, with wrap; CLOSE has no choice |
| B, or A on CLOSE | leave: see Leaving |

### Leaving

With nothing changed, the screen closes. With a change:

1. The question (entry 49) prints letter by letter at the text speed now chosen (o5, o7). Keys wait while it prints.
2. YES/NO (entries 50 and 51) opens in the YES/NO menu's window at tile (25, 13), with the cursor on YES (o6, o8).
   Up and Down move the cursor, without wrap.
3. A on YES keeps the changes (o9). A on NO, or B, puts the word back as it was (o10, o11).

| Setting | Written to the word | Evidence |
|---|---|---|
| Text speed | at each change; NO puts it back | o5 and o6 read 0x0002 while the question shows; o10 |
| Frame | only at YES | o3 still reads 0x0200 with TYPE 2 shown |

### Sounds

Read from the sound call at 0x02005748 (r0) in a scratch run of the same openings.

| Action | Sound |
|---|---|
| Move between rows, or change a choice | 0x5DC |
| Leave with nothing changed | 0x5DC |
| Leave with a change | none |
| Move the cursor at YES/NO | 0x5DC, only when it moves |
| A on YES | 0x5DC and 0x61B |
| A on NO, or B | 0x5DC |
