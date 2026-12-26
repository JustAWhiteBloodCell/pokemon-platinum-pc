# Field menus

The menus the field shows over the overworld, drawn by `src/apps/field_menu.*` from the player's ROM. They are
pictures only: what a menu does is the scripts' (`script::ScriptState`) or, for the field menu, play's. `pt_menu`
writes each picture for comparing with the game's; `tools/harness/menu_*.py` compares them.

What play shows of them: the field menu; the party screen (also a trade script's pick); the bag, with medicine,
repels and the Escape Rope ([pocket-screen.md](pocket-screen.md)); the mart and the shops of goods
([shop-screen.md](shop-screen.md)); the records corner and the Battle Tower's and Battle Frontier's records
([records-screen.md](records-screen.md)); the save prompt; the starter and nickname screens.

The README counts the screens `script::Screen` names that play draws and serves, but for `Reset`, which is no screen:
20 of 23. Served: 800's swirl, 782's phrases,
579's word and 580's two words (the same screen), 299's autograph, 428's hatch, 176's game clear, 548's
move-learning screen, 171's boxes in modes 0 and 1 ([boxes](boxes.md)), 170's Town Map to look at
([town-map](town-map.md), In play) and 376's two bags, for a mulch and for a berry ([pocket-screen](pocket-screen.md),
Picking for a script), 541's group name (The group name), 517's Geonet (Geonet), 278's contest record (The contest
record), 738's scratch cards, 763's scene (The Spear Pillar scene), 634's view from the Vista Lighthouse and 257's
contest stage ([contest](contest.md)), and 165's interview
([Command 165](../re/script-commands/100-199.md)). 435's mailbox ([mail.md](mail.md)) is made but
for writing a letter (O305), and counts once that is in.
`apps::serveAtOnce` closes the other two in the frame they open: 177's Hall of Fame records (O257) and 169's Ball
Capsule editor (O306). Neither needs link play or Wi-Fi.

Positions are on the DS's upper screen, in 8-pixel tiles of BG layer 3. Where a claim says `likely`, it is the explainer
session's reading of the game's code, not run here.

## The menus' window

The menus' window (`apps::MenuArt`, `apps::menuWindow`): for the YES/NO menu, `graphic/pl_winframe.narc` member 0's tiles 0-8 drawn
one tile outside the window, 0, 1 and 2 along the top, 3 and 5 down the sides, 6, 7 and 8 along the bottom, in member
24's colours, the frame's colour 0 clear; inside, the window is filled with its colour 15. The window's colours are
`graphic/pl_font.narc` member 6's: BG palette 13 in the game equals it (read in VRAM at command 62), not member 7,
which the message box uses. `confirmed` with the YES/NO menu below.

## YES/NO menu

Command 62 ([script-commands/000-099.md](../re/script-commands/000-099.md), Command 62) shows it (`apps::yesNoPicture`):
the window 6 x 4 tiles at tile (25, 13), so its picture 64 x 48 at (192, 96); bank 361 of `msgdata/pl_msg.narc`, entry
41 (YES) at the window's pixel (8, 0) and entry 42 (NO) at (8, 16), in font 0; the cursor is a letter of the font,
character code 0x11F (the right-pointing arrow), at (0, 0) or (0, 16). The question's message box stays drawn below it.

`confirmed` by `menu_yesno.py`: with 62 written into the test-bed script, every pixel of the engine's
picture, the cursor on YES and then, after Down, on NO, equals the game's (2,636 pixels each, 0 differ). Its sound
is the script menus' (Script menus, below).

## Script menus

The choice menu of commands 64-67 and 72 and the list of 68-71 ([game-scripts.md](../re/game-scripts.md), Choice
menus, List menus, Command 72) are drawn by `apps::scriptMenuPicture` in the YES/NO menu's window and colours, placed
by `apps::scriptMenuAt`. They and the YES/NO menu play sound 1500 the frame after a key that moves the cursor, after A,
and after B, a B that does not cancel too; a key that moves nothing plays none (`confirmed` by
`tools/harness/audio_menus.py`; in 64-71 the game starts it twice in one frame on A and on a B that cancels, which
the second start makes one). `script::askSound` asks for it as the runner reads the keys.

- The window is at the menu's tile (x, y); with 826 its right edge is at tile x, with 827 its bottom edge at tile y.
  The frame is a tile outside it.
- Each column is the widest option's width + 12 pixels, rounded up to whole tiles; a row is 2 tiles. 72's columns are
  filled down first, their letters the widest width + 22 pixels apart (not on the tiles), and letters past the
  window's right edge are cut.
- The choice menu's cursor (the font's 0x11F) is at the window's (0, 16 x row) and the option's letters at
  (11, 16 x row). The list's are a pixel lower, the cursor at x 2 and the letters at 12.
- A list shows at most 8 rows. Its top row moves only when the cursor leaves the rows shown, so after scrolling down,
  up keeps the list where it is (`apps::listTop`). Play keeps the top row with the drawing, as it changes no answer.
- The options' texts are their entries of the menu's bank, a buffer's letters where the entry names one.

`confirmed` by `tools/harness/menu_script.py`: with the menu written into the test-bed script, every pixel of the
engine's picture (pt_menu --script-menu) equals the game's in 14 cases (0 differ): two and three options, the cursor
on another, a list of 3 and of 10 scrolled down by 9 Downs and back up by 3 Ups, 72 with 2 and 3 columns and options
of three widths, and 826 alone and with 827. In play `FieldMenus` draws it while `ScriptState::menu` is shown
(`field_menu_test`, 0 pixels differ over Route 201). Not run: a list whose first cursor is past its 8 rows (the game
then showed the top rows and no cursor), 70's help texts (no script in the ROM gives one), options with buffers.

### The move tutors' list and costs

742's list of a tutor's moves and 748's window of a move's costs
([script-commands/700-799.md](../re/script-commands/700-799.md), Commands 742, 748 and 749) are drawn the same way,
with these differences:

- 742's list is at tile (20, 1) and always 11 tiles wide (`apps::kTutorListColumns`). Its rows but the last are its
  moves, named from bank 647 (`script::moveNameBank`), as the party's member menu names them; the last is
  bank 361's entry 5. It shows no scroll arrows.
- It scrolls to keep the cursor 3 rows from the top and bottom rows shown, but at the list's ends
  (`apps::kTutorListMargin`): from the top, 9 Downs show rows 5 to 12, and 3 Ups after them rows 3 to 10.
- 748's window is 10 x 16 tiles at the tile 748 gives, in the same frame and colours (`apps::tutorCostsPicture`).
  Its eight lines are 16 pixels apart at the window's left: each shard's name (bank 361's entries 273 to 276) over
  its count line, entry 277 with the cost in its buffer as three digits, right-aligned, the leading zeros left blank
  (character 0x1E2, a space as wide as a digit).

`confirmed` by `tools/harness/menu_tutor.py`: with 742, 748 and a wait for a press written into the test-bed script,
every pixel of the engine's picture (pt_menu --script-menu with --moves, or --tutor-costs) equals the game's in 8
cases (0 differ): the three groups' lists, group 1's scrolled down by 9, back up by 3 and to its end, and the windows
of group 0's first move and group 1's third. The window first shows 2 to 8 frames after 748 runs (not drawn later in
the engine, which shows it from 748's frame; the explainer reads a frame for the screen's update and one for the
list's closing, `guess`). In play `FieldMenus` draws both while `ScriptState::menu` and `ScriptState::tutorCosts`
are there (`field_menu_test`, 0 pixels differ). Not run: a cost of 10 or more.

## The swirl

Command 800 ([script-commands/100-199.md](../re/script-commands/100-199.md), Commands 169, 170, 800 and 738), at Spear
Pillar (zone 221's script 1, file 237), shows a vortex on the top screen and ends by itself. `apps::swirlAt` gives what
it shows a number of frames after 800, and `apps::SwirlDrawing` draws it. Frames count from 800's:

- `demo/title/titledemo.narc` member 0x10 is the model, posed by its joint animation (member 0x12) and texture move
  (member 0x11). The first picture is at frame 11 with the animations' frame 1; a picture every 2 frames after it
  moves them on a frame.
- The camera looks down from (0, 160, 0.234) at the model's origin, aspect 0x1555. Its perspective angle starts at
  4004 (65536ths of a turn) and falls each 2 frames by a speed / 256. The speed starts at 0x3C00 and falls by 0x80 a
  step to 0x1000. The angle stops at 84, at the fade out's end. The half field of view's sine and cosine are the
  game's table at the angle's 16ths.
- The screen fades in from black over 16 steps from frame 11, and out to black over 20 steps from 218, 2 frames a step
  (`fadeLevel`). Sound 0x5D3 starts at 76, and the script goes on at 266.

`confirmed` by `tools/harness/menu_swirl.py` (8 checks: the archive and model read, the 126 pictures' frames, the
camera block each picture, the master brightness, the sound and the cry). The explainer named the routines; the
camera's angle is a zoom, not the roll the explainer first read. `swirl_screen_test` checks the timeline against the
logged values. The game's far plane, 300, clips the funnel's tail in the engine's units, so the drawing uses one ten
times as far.

Beside the game's pictures (`menu_swirl.py ROM DIR`, `PT_SWIRL_PICTURES`), the shape, size, zoom, the dark ring's
soft edge and the highlights' turn match; the mean difference of a picture is 3% to 10% (frames 20 to 210), not pixel
for pixel (O167). Its translucent parts are drawn after the others, as the DS draws them (overworld-view.md, Translucent
parts last): drawn in texture order, the dark ring's depth hid the wall behind it, which made
its edge hard and the vortex look small. In play, `pt_play` draws it on the top screen from `ScriptState::screenFrames`, and
plays the sound, while the runner holds the script; `play_test` checks the script goes on 266 frames after 800. Not
checked in a window against the game beside it.

## The phrase screen

Command 782 ([script-commands/700-799.md](../re/script-commands/700-799.md), Command 782) opens a screen to edit a
phrase of two words, on both screens; 165's interview opens the same screen. `apps::readPhraseArt` reads its layers from
`graphic/pmsi.narc`, and `phraseTop` and `phraseBottom` draw them as the screen opens. On the top screen: member 4's
screen with tiles 5 is the backdrop (BG3), 2 with 3 the word list (BG1, 512 x 256) and 0 with 1 the frame (BG0), all
in palette 6. On the bottom screen: 11 with tiles 20, in palette 21. The explainer named the members and layers
(`likely`; it read the list as 256 x 512, the file says 512 x 256).

What the game draws over the layers, read in the harness from its registers, palette and screen memory in the "open"
case (`confirmed` for that run, then drawn and compared):

- The bottom screen shows only BG0. The game copies two of the eight 11 x 7-tile screens (members 12 to 19) into it:
  member 15, GROUP MODE chosen, at tile (3, 3), and member 16, ABC MODE not chosen, at (3, 14).
- The top screen shows BG0, BG1 and BG3. BG1, the list, stands 4 pixels right and 2 up, so its column 508 shows at
  the screen's left (scroll registers read back as 0 in the harness; the offset is read off the screen). It shows only
  inside window 0, x 0 to 254 and y 0 to 159 (WIN0H 0x00FF, WIN0V 0x00A0, WINOUT 0x3D), darkened there by 10
  sixteenths (BLDCNT 0x00C2, BLDY 10) while the phrase has the cursor.
- Text windows: the groups' names (bank 436 in the grid's order; 12 is ??? for a group not open yet) in 72 x 16
  windows on BG1 from (8, 72), 80 apart and 24 down, palette row 11, filled with colour 15, ink 1 and shadow 2, a
  locked one's ??? ink 3 and shadow 4, centred; CONFIRM and CANCEL (bank 438) in 80 x 16 windows on BG3 at (24, 48)
  and (152, 48), row 13, fill 14, centred; the message (bank 437 entry 0) at (16, 168), row 11, fill 9; the phrase's
  window at (24, 8), 216 x 32, row 0, fill 13. Palette row 14 is the window frame's (`graphic/pl_winframe.narc`
  member 24), row 15 not traced.

More of the "open" case, read the same way:

- Palette row 0 holds pmsi member 6's row 5 while the screen shows 782's phrase (the game's row 0 equals the
  file's row 5 at every index; `confirmed` for this kind, `guess` that other kinds pick other rows).
- The phrase: bank 449 entry 0 here, its word slot (command 0x11C, parameter the slot) a 96 x 16 fill of colour 14
  with 2 pixels clear at each side, the word in it with shadow colour 6, the sentence's other letters ink 1 and
  shadow 2, lines 16 apart, from the window's top left at (24, 8). The probe's save shows word 1281, bank 441
  entry 99. Word ids map to eleven banks by range: 412, 648, 624, 611, then 439 to 445, taking 496, 468, 18,
  124, 38, 38, 107, 104, 47, 32 and 23 ids (`likely` from the explainer; the one word shown agrees).
- The message box's frame is the field's, style 0 (readMessageArt), around a window of tile rows 21 and 22.
- The bottom buttons' labels (bank 437 entries 11 and 12, two lines) are in `graphic/pl_font.narc` member 2,
  glyph values 1, 2 and 3 in the button's row's colours 1, 2 and 3 (row 1 for GROUP MODE, row 0 for ABC MODE),
  centred in an 88-pixel button from 14 pixels down, a pixel higher on the chosen one.

- The arrows at the phrase's sides are pmsi's cells 9 (its OAM entry flipped, pointing left) and 8, from members
  7, 9 and 10, centred at (6, 24) and (250, 24): the game's OAM shows two 16 x 16 entries of tile 112 there.

- With the cursor on CONFIRM or CANCEL the arrows go, and cell 2 shows centred on the plate, (64, 56) or (192, 56), at
  priority 3, under the list's and frame's layers. Choosing a group (A) shows cell 1 around the slot and cell 3 on
  the groups' grid. In that state the list layer stands 26 pixels up (4 right still) and is not darkened (BLDCNT
  0x0082, BLDY 0), so its CANCEL row (bank 438, a 232 x 16 window at layer (8, 168), the text 4 pixels right of
  centre) shows above the message. Cell 1 is centred at (74, 16), over every layer; cell 3 at (48, 54) for the first
  group, 80 right a column and 24 down a row, at priority 1. The scroll registers cannot be read back; the offsets
  are fitted by matching the game's own layer memory, drawn in Python, to its screen. The cursor on the groups'
  CANCEL is not drawn yet.

- A group chosen, its words show as a list on BG2 (BG1 off; DISPCNT 0x5D10): a full-screen window of palette row 12,
  the words in two columns at x 32 and 144, rows 24 apart from y 48, five rows shown, in colours 1 and 2. The layer
  is blended over the ones below at 15 and 1 sixteenths (BLDCNT 0x3F44, BLDALPHA 0x010F) and shows only inside
  window 0 (WINOUT 0x3B). BG3 stands 40 up so its plates hide under the phrase (40 and 44 draw the same). A press
  past the fifth row moves the list a row (BG2's scroll, 24). Sprites at priority 2: cell 5 frames the word,
  centred at (72, 56) for the first shown row's left word, 112 right and 24 down; cells 6 and 7 point down at
  (240, 144) and up at (240, 64) while rows lie past the bottom or top, stepping outward (below). Cell 1 still
  frames the slot.
- On the bottom screen the list shows scroll buttons, `graphic/pmsi.narc` members 22 (cells), 24 and 25: cell 0
  (up) centred at (192, 56) and cell 2 (down) at (192, 136), each shown while rows lie past that end.
- Each group lists the word ids of its own list in ARM9, in that list's order (the lists are sorted already): a
  table at ARM9 + 0xF7864 (RAM 0x020F7864) of 12 rows of 12 bytes, a row's u32 at + 4 the list's RAM address and
  at + 8 its count of entries; an entry 0xFFFE is a run, a count n and n ids of which the first is listed (the
  explainer's reading, `likely` for the runs, which no list read here has). STATUS's count is 138
  (no types' entry 9 and no abilities' entries 0, 121 and 123), and its pages at the top, rows 16, 32 and 51 and the
  end ("status-list-end" and probes) equal the game's, as do the first pages of TRAINER, PEOPLE, GREETINGS,
  LIFESTYLE, FEELINGS and UNION (cases "trainer-list" to "union-list"): `confirmed`.
- Locks (the explainer's reading; `confirmed` where a case says): save section 34's u32 at + 0 has a bit per greeting
  of bank 441's first six entries (0 to 5, one per language; a new game sets its own language's, entry 1 in this
  one), and its u32 at + 4 a bit per trendy word (group 10, bank 444's 32). With + 0 set to 0x3F
  GREETINGS shows bank 441 entry 2 ("greetings-all"), and with + 4 set to 1 group 10 opens with its first word alone
  ("trendy-one"). Groups 0 and 1 list species and show those seen (`likely`); groups 2 and 3 list moves and show all
  of them once event flag 0x964 is set, else none (`likely`). Nothing else is locked. A group is open while its list
  keeps a word (`likely`: so in this save groups 0 to 3 and 10 show ???).
- ABC MODE (the bottom screen's ABC MODE touched, or `menu` on the phrase; sound 0x5E4) shows BG1's right half in
  place of the groups, at the same offsets: A to Z in 10 columns 16 pixels apart and rows 16 apart, A's glyph at
  (47, 92) of the half, then the font's ! (0x1AB) in the third row's last column for words that begin with anything
  else. A letter no open group's word begins with is in the locked ??? colours (X and Z here). On the bottom screen
  the chosen button's screen is member 15 and the other's 16, wherever each stands, the chosen in palette row 1 and
  its label a pixel higher; touching GROUP MODE (or `menu` again) goes back ("abc-mode", "abc-mode-back"). What
  the cursor does on the letters is not pressed yet.
- Layer offsets in each state are fitted by drawing the game's own layer memory in Python and matching it to its
  screen; the scroll registers cannot be read back.

Input (`stepPhrase` in `phrase_screen.h`; the drawing is `phrase_view.h`), each point pressed in a menu_phrase.py
case or in probes of the same start (presses at chosen gaps), `confirmed`:

- On the phrase (`confirmed` for 782, 165 and a letter in scratch runs, for 782 also "turn-*" and
  script_phrase_screen.py):

  | Key | Does |
  |---|---|
  | Right, Left | The next sentence or the one before: twenty a kind, then the next kind, round all five. The words stay in their slots and the cursor goes to the first |
  | Down, Up | The next slot or the one before; from the last, Down goes to CONFIRM, and Up comes back to it. Up on the first does nothing, no sound |
  | A | The groups, the cursor on the first, open or not; on a sentence without a slot, CONFIRM |

  Each move and each A plays 0x5DC. The frame is round the slot, wherever the sentence has it, and round the whole
  window (cell 10) for a sentence without one.
  A turn and a move between slots start the frame's blink again: in the game's OAM 4 frames after a turn's press, give
  or take one, and 1 after a move's. The arrows step on (a scratch run, `confirmed`). Until then the game shows the
  old frame, ours none.
- On CONFIRM, Right or Left goes to the other plate, either way round ("cancel", "cancel-right", "confirm-left").
- CONFIRM saves the kind, the sentence and the words shown: a word the sentence has no slot for is saved as 0xFFFF
  (script_phrase_screen.py).
- The mouse: a click on a slot opens the groups for it, and one on a side arrow turns the sentence (ours, not the
  game's).
- B on the phrase (0x5DC) asks at once, in the same frame's picture 2 frames on, whether to quit: bank 437 entry 8 in
  the message box and YES and NO (entries 9 and 10) in a window 8 x 4 tiles, its frame's top left at (176, 112),
  the cursor on NO. Its letters are row 11's colours 1 and 2, the words 14 pixels from the window's left, and the
  cursor's 6 x 12 cell row 11's colour 15. The arrows go on stepping and the slot's frame stays. A on NO and B go
  back to the phrase ("quit-no", "quit-back"); A on YES leaves the phrase as it was (not pressed in a case: the
  field follows).
- On CONFIRM or CANCEL, B and A on CANCEL ask the same question ("confirm-b", "cancel-a"); A on CONFIRM asks in its
  place bank 437 entry 6, the cursor on YES ("confirm-a"). The slot's frame and arrows go and the plate's frame
  stays, shown and not blinking while the question is asked (8 pictures in 60 frames). A on NO goes back to the plate, its frame's blink started again ("confirm-no", "confirm-b-no"); A on YES
  ends the screen, with the phrase or without it (script_phrase_screen.py's two A's on CONFIRM give 1). B on the
  answer question is not pressed (a `guess`: as NO).
- On the groups the arrows move over the 3 x 4 grid, and Down from the last row reaches the groups' CANCEL, framed by
  cell 11 centred at (132, 150) ("groups-cancel"). A on a group not open plays 0x5F2 and stays; on an open one it
  opens its list with the cursor on the first word.
- In a list the arrows move over the two columns; a move past the fifth shown row moves the list a row. A puts the
  word in the slot and goes back to the phrase ("word-chosen"); B goes back to the groups with the cursor on the
  group ("list-back"). Back on the groups after a list, BG1 stays blended at 15 and 1 sixteenths (BLDCNT 0x3F42,
  BLDALPHA 0x010F, read from 2 to 120 frames after B) and BG3 stays 40 up.
- Presses are dropped while a part opens: from the A that opens the groups, a press 27 frames later is dropped and 28
  taken; from the A that opens a list, 36 dropped and 37 taken (presses at gaps 4 to 58 frames). Moves take a press
  on the next frame.
- The sprites animate (member 8): the cursor in use blinks 16 frames shown and 16 hidden, and the arrows step a pixel
  outward every 4 frames, 5 steps, then back. Read from the game's OAM frame by frame, the clock that drives both
  restarts when the cursor moves or its part shows: 18 frames after the screen opens, 2 after a move on the phrase,
  plates or groups, 1 after a move in a list, 26 after the groups open, 35 after a list opens, 42 after a word is
  chosen and 29 after B in a list. A list's arrows step instead with the screen's own clock, opened or moved: in two
  lists opened 30 frames apart their steps fell on the same frames, the first 9 short of a multiple of 20 after the
  screen opens. The game's picture after a frame shows the sprites of the frame before.
- `phrase_screen_test` steps the screen through each case's presses from its opening and draws it at the case's
  frame; menu_phrase.py finds every pixel of both screens equal in all fifty-two cases, 782's and 579's and 580's
  (two cases set section 34 first, the test giving each its `PhraseLocks`).
- The mode buttons (touched on the DS) take `menu` on the phrase ([controls.md](controls.md)).

`phraseTop` and `phraseBottom` draw all of that, and `tools/harness/menu_phrase.py` finds every pixel of both
screens equal at 5 bits in each case with an engine picture (`confirmed`). Not done (O162): POKéMON's and MOVE's
lists opened in a case, the cursor on ABC MODE's letters and the fades.

Play (`FieldMenus`, `Game::closePhrase`): when 782 opens the screen, the field menus open it over the field with the
save's phrase (section 10 + 0x754: the kind, the sentence and two words; a new game's is kind 4, sentence 0, word 0x501;
`Save::phrase`) and the locks of section 34 (`Save::greetingsUnlocked`, `trendyUnlocked`), event flag 0x964 and the
species seen, step it with the field's keys and show its top screen. CONFIRM writes 1 to 782's variable and keeps the
phrase; quitting leaves both. The phrase and section 34 are in the game's state and written back on
saving (`play_test`'s `phraseServed`). From 782's one script, zone 28's person 12 at (12, 13), `pt_play --zone 28
--at 12,14 --facing up --talk --keys ... --picture OUT` (keys A every 40 steps) opens the screen at step 417; a
STATUS word, CONFIRM and YES close it with kind 4 and the word kept, and the script goes on with its message for 1,
while B, Up and A (YES to the quit question) close it with the phrase unchanged and the script's other message.

579's one word and 580's two (cases k0-... and k1-..., which run `579 0 0x4100 0x4101` and `580 0 0x4100 0x4101
0x4102` in place of 782; `confirmed` by menu_phrase.py, every pixel of both screens equal in each case):

- The top screen's window is green: palette row 0 as the file has it, where 782 shows the kind row's (`PhraseKind`,
  `PhraseArt::wordColors`). There is no sentence and there are no arrows at the sides. The slots are 96 x 16 at
  y 16, colour 14, one at x 80 for 579 and two at x 24 and 136 for 580, and empty as the screen opens. The slot's
  frame is cell 1 centred on the slot under the cursor, 2 pixels round it.
- With 580, Right and Left on the phrase move the frame between the two slots (0x5DC); with 579 they do nothing,
  no sound. A opens the groups for the slot under the frame.
- A on CONFIRM with every slot filled asks bank 437 entry 6 (YES closes the screen with the words). With no word it
  asks whether to quit, as B does ("k0-empty-a"). With one of 580's two it plays 0x5DC and puts bank 437 entry 7 in
  the message box, the plate's blink started again (shown from 6 frames after the A for 16, read 12 times in 160
  frames). The next press of A, B or an arrow only takes that message away: no sound, no move (the press 30 frames
  on, for each of them); L does not.
- After the screen closes, R (0x4100), A and B hold 1 and the words after YES (AIR LOCK, 0x422), and 0 and 0xFFFF
  after quitting (cases k0-yes, k0-quit, k1-yes, k1-quit).

Play opens the same screen for `Screen::PhraseWord` and `Screen::PhraseWords`, with the save's locks and empty slots,
and `Game::closePhrase` gives the words to `script::phraseWordChosen` or `phraseWordsChosen` (`play_test`'s
`phraseServed`: STATUS's third word and TRAINER's first written for 580, and 0 for 579 quit). Not run in play from a
story script: the TV interviewer (file 1116) and Jubilife TV's phrases (file 13).

`tools/harness/menu_phrase.py ROM DIR` takes the game's two screens in its cases (named above and in the script)
and compares each with the engine's pictures in DIR where they are there. What
it showed (`confirmed` for those runs, from the screens, the sounds 0x02005748 starts and the shown OAM entries):

- A on the phrase's word opens the groups: the plates lose their darkening, a CANCEL plate appears below them and a
  red frame marks the cursor. A on STATUS opens its words, ability names in alphabetical order, two columns of five
  rows; past the fifth row the list moves a row at a time, and the bottom screen shows up and down arrows, its only
  sprites. A on a group still shown as ??? starts sound 0x5F2 and nothing else.
- Each cursor move starts sound 0x5DC; touching a mode's button starts 0x5E4, swaps the two buttons' colours and,
  for ABC MODE, puts the letters A to Z in place of the groups.
- B asks the quit question in the message box, with a Yes and No menu at the right; A on CONFIRM asks whether the
  phrase is the answer, the same way.
- The GROUP MODE and ABC MODE buttons are not sprites (the bottom screen shows none outside a list): a layer, likely
  from the eight small screens, members 12 to 19 (a `guess`).
- The lists need more than 20 frames to open: a key 20 frames after A is lost.
- A phrase's kind picks its sentences' bank and palette row 0, the file's row kind + 1:

| Kind | Bank | Shown by | Confidence |
|---|---|---|---|
| 0 | 448 | 165, before a battle | the bank `likely`, the row `guess` from the others |
| 1 | 450 | 165, on winning and on being number one | `confirmed`: the sentence and the window's colour read off the screen |
| 2 | 446 | 165, on losing | `confirmed` the same way |
| 3 | 447 | the writing of a Mail, which play does not do yet | the row `confirmed` by the window's colour and the bank by its sentences on the screen, in scratch runs |
| 4 | 449 | 782 | `confirmed` |

- The mouse (`apps::pointedPhrase`), our own: moving over a plate, a group, a word or YES and NO puts the cursor there,
  a click takes it; a click on the phrase opens the groups; a click on a list's arrow moves the list a row. ABC MODE's
  letters take no click.

### The screens left, by how a story meets them

Which of these screens a story playthrough must pass; play serves them all. From a walk of the ROM's script and
event files (`likely`: static, every jump and call followed whether taken or not; not run): each command has one
use, in one entry, and no other entry reaches it.

| Command | Its entry | Started by | On the story's path |
|---|---|---|---|
| 299, autograph | common script 9011 (file 213, entry 11) | a person in each of 18 zones | no: talking to them is a choice |
| 165, interview | common script 2033 (file 211, entry 33) | a person in zone 326 | no: talking to them is a choice |
| 170, Town Map | common script 2508 (file 1, entry 8) | no event, sign, trigger or command 20: the code | not known |
| 782, phrases | zone 28's script file, entry 18 | zone 28's own script | no |

None is mandatory, so the order is the story's: 782's phrase screen in zone 28 comes first, and 165's interview
opens the same phrase screen for its answers.

## The autograph screen

Command 299 ([script-commands/200-299.md](../re/script-commands/200-299.md), Command 299) opens a screen to draw an
autograph by touch. `apps::stepAutograph` keeps its state (`autograph_screen.h`) and `autographBottom` draws its
bottom screen (`autograph_view.h`). Play serves it: the field menus open it over the field with the pen's keys, and
YES hands the canvas to `Game::closeAutograph`, which keeps it as the trainer card's signature (section 19 + 0x20,
written back on saving and kept in the game's state) and counts game record 0x72 one more, up to its cap
(`play_test`'s "autograph served"). Its script, common script 9011, is person 2's at tile (3, 4) in 18 zones; from
zone 7's, `pt_play --zone 7 --at 3,5 --facing up --talk --picture OUT --steps 900 --keys` with A every 40 steps to
400, then `480-489:r,480-489:a,500:m,600-619:u,620-657:r,700:a` (a stroke, DONE, the pen to YES), opens the screen
at step 421 and closes it at 749 with record 0x72 at 1, the script going on to its next message.
`tools/harness/menu_autograph.py` takes the game's screens, sounds and canvas in
its cases, `confirmed` where it shows:

- The canvas is 192 x 64 pixels at the bottom screen's (32, 72), paper (240, 240, 240) and ink black. YES writes it
  to save block 0 + 0x5BA8 as 0x600 bytes: one bit a pixel in 8 x 8 tiles, 24 tiles a row, a byte a tile's row, its
  leftmost pixel in the low bit (all 134 pixels a stroke set in the save lie on the line on the screen).
- Each frame touched draws Bresenham's line from the last frame's point to this one, the error starting at half the
  longer side, and inks a 2 x 2 square a pixel right of and below each of its points; the first frame of a touch only
  keeps its point. The harness's touches land a pixel right of and below where it touches. `autograph_screen_test`
  draws the cases' strokes (five slopes and ways, and a dot) and its canvas equals the save's byte for byte.
- The pen's sound 0x69A starts on a stroke's first move of 3 pixels or more, and again where it turns back on an axis
  (the explainer's reading; once a stroke in the cases).
- The screen fades in from black over 36 frames, from 8 frames after 299; touches count from 45. DONE (x 192 to 255,
  y 150 to 189, the explainer's reading) plays 0x5DD and asks at once, in the message box, whether the autograph is
  right (bank 425 entry 10); YES and NO (x 200 to 247, y 48 to 79 and 88 to 119) take a touch once it is printed,
  play 0x5E4 and take effect 17 frames after it. A question's first letter shows on its second frame, one each 4
  frames at mid text speed, and its buttons take touches 5 frames past its letters' frames: 49 frames for entry 10's
  11 letters, 155 into the redo question for entry 11's 38 (2 short of the rule; `likely`). YES fades the screen out over 32 frames and ends it with the canvas
  written; NO asks whether to redo it (entry 11), where YES clears the canvas and NO keeps it, both back to drawing.
  The keys do nothing (case "keys").
- The bottom screen: `graphic/mysign.narc` member 5's backdrop (tiles 3, colours 0); the canvas in member 0's row 1,
  its paper the backdrop until the first stroke or redo redraws the window in colour 2 (the game's 240 grey, then
  248); the title (bank 425 entry 9) centred in the font's row; DONE's sprite (members 7 to 9, colours 1) at (224,
  175), its animation 1 from DONE to NO on the first question and through YES's fade. A question's message box at
  tile (2, 1) is the field's in the options' frame style; its YES and NO are `graphic/touch_subwindow.narc`'s
  buttons (members 2 to 9, YES dark from 9 frames after its touch and light from 13). The fades darken by master
  brightness. DONE's lettering is bank 425 entry 12 in font 2 (letter colour 14, shadow 7, background 2), centred in a
  64 x 16 bitmap at y 1 and written over the sprite's first 16 tiles, which its first two OAMs show in colour row 1
  with row 0's colours (the explainer's reading; the pictures). `autograph_screen_test` draws nine of the harness's
  cases and each equals the game's bottom screen pixel for pixel.
- On the PC the pad moves a pen 2 pixels a frame and Confirm held touches where it is; `menu` touches DONE
  ([controls.md](controls.md)). Ours, as the engine has no pointer position yet.

## The hatch scene

Command 428 (script-commands/400-499.md, Command 428) plays the scene of the party's first egg whose counter is 0
(field-movement.md, Egg cycles), then asks whether to nickname it. In play the menus open it as 428 waits; YES then
opens the naming screen, and the name it returns, or none, closes the scene (`Game::closeHatch`): the egg hatches,
and a nickname with letters is kept and counts game record 0x31.

Its timeline, frames after 428 runs, `confirmed` by `tools/harness/menu_hatch.py` from script_hatch.py's set-up:

| Frame | What |
|---|---|
| +29 to +41 | the main engine, on the upper screen, fades in from black: brightness 16, 13, 10, 8, 5, 2, 0, every 2 frames |
| +97, +123, +159, +211 | sound 0x714, a shake each |
| +261 to +336 | the message window's layer (main BG1) off |
| +273 | sound 0x707, the egg breaks |
| +424 | the species' cry; the first message (the hatch line) prints |
| later | the nickname question, then a YES/NO list on its right; B or NO plays 0x5DC |
| answer + 8 to + 18 | the fade to black: 2, 5, 7, 10, 13, 16, every 2 frames; then the script goes on |

The harness also writes the game's upper screen at +60, +200, +300, +400, +600 and the frame after the answer, kept
in build/ for comparing the engine's pictures.

What the scene draws (`apps::HatchScreen`, `apps::hatchPicture`; `pt_menu --hatch SPECIES,FRAME` draws it):

- demo/egg/data/egg_data.narc (file 312): members 0 and 1, the tiles and screen of main BG3, in colours member 8;
  the egg, cells 3 on tiles 4 in colours 9, centred at (128, 120); the streaks, cell 0 of cells 6 on tiles 7 in
  colours 10, a black band 256 x 48 at rows -16 and 144, so the scene opens framed top and bottom.
- The egg's one animation sequence (member 2) holds its six stages as frames; the scene sets the stage, it does not
  play the sequence. Its sprite is 32 x 32, affine, in a box of 64.
- The four shakes come from overlay 119's tables: steps in x (s16, offset 0x16F8, 20 bytes a shake, 255 ends), in y
  (0x1748), and scales as floats in x (0x17EC, 40 bytes a shake, 0.0 ends) and y (0x188C). Each tick the egg moves by
  the next step and takes the next scale. Shake 0: x -1, 1, 1, -1, -1, 1, 1, -1, scale 1; shake 1: x by 2 and y
  0, 0, 1, 1, 0, -1, -1, 0, 0 with scales between 0.9 and 1.1; shakes 2 and 3: x -3, 3, 3, -3, -3, 3.
- The Pokémon's still front picture (as in battle) at (128, 96) lowered by its blank rows; the message window at tile
  (2, 19), 27 x 4, in the options' frame; bank 357 entries 0 and 1 for the messages, 2 and 3 for the list, which is
  command 62's YES/NO.

The frames below are those on which the game's pictures change, read with the registers, sprites and palettes each
frame (scratch probes on menu_hatch.py's run). The registers change 3 frames before the pictures show them; the
sounds above are at the frames the game starts them.

| Frame | What |
|---|---|
| +104, +126, +162, +214, +276 | the egg's next stage |
| +106, +128, +152, +204, +266 | a shake starts: shakes 0, 0, 1, 2, 3 |
| +286 | the egg hidden |
| +306 on | the streaks move apart 4 rows a tick; each is hidden past -48 or 192 (+322, +330) |
| +304 to +320 | the white flash: every colour but the streaks' toward white, 2 sixteenths a tick |
| +338 | the window (empty) and the Pokémon shown, all white |
| +388 to +404 | the flash back, 2 sixteenths a tick |
| +390 to +422 | the Pokémon back from white, 1 sixteenth a tick |
| +424 | entry 0 prints at the text speed |
| +736 | entry 1, once entry 0 has printed; then the list, the cursor on YES |
| answer + 9 to + 19 | the fade to black |

Entry 1 waits for the cry to end and then for fanfare 1156 (the explainer, `likely`); for Turtwig the fanfare
starts at +456 and entry 1 prints at +733 in the registers. The engine takes Turtwig's frame for every species and
plays no fanfare (O108). A or B held makes the next frame print a letter.

Checked against the game's pictures at 5 bits a colour (`confirmed` for these frames, from Turtwig): +60, +326, +334,
+386 equal; +200 differs in 24 pixels (a shell particle); +304 to +322 in the particles; from +390 the Pokémon
differs in 434 pixels, its head a pixel or two lower and left in the game's (O108); the messages are equal while
they print, but with the harness's B held 2 frames in 30, entry 1 ends 4 frames later than the game's. The list
is 62's YES/NO at the same place (tile (25, 13), 6 x 4), but the game draws its letters in other colours (its
window's palette 14): 224 pixels differ. YES opens
the naming screen; the name it returns is the nickname and counts game record 0x31 (`likely`, not run).

## The move-learning screen

Command 548 ([script-commands/500-599.md](../re/script-commands/500-599.md), Commands 548 and 549) opens overlay 91's
screen for one party member and one move. In play the menus open it as 548 waits (`FieldMenus::openMoveLearn`, with
the member's moves and nickname, the player's name and text speed) and draw it over the field; how it closes goes to
`Game::closeMoveLearn`: the move and the slot written, with the move's full PP and no PP Ups, or none. Command 545,
Pastoria's move relearner, opens the same screen on the member's moves to relearn (`Game::relearnable`) with the bank's
second set of messages; its timeline has not been measured against the game's. `apps::MoveLearnScreen`
keeps its state and `apps::moveLearnPicture` draws it; `pt_menu --learn FRAME,KEYS` draws it after keys such as
`60:a,200:a`, held for 2 frames as the harness holds them.

Its timeline, `confirmed` by `tools/harness/menu_move_learn.py` (script_teach_move.py's set-up: Swords Dance for a
level-5 Turtwig; frames after 548's handler, the registers as each frame ends):

| Frame | What |
|---|---|
| to +6 | the field |
| +7 | both screens black (brightness 16) |
| +36 to +46 | the fade in: 13, 10, 8, 5, 2, 0, every 2 frames |
| +60 | A picks the move: sound 0x5DD; its question prints a letter each 4 frames at mid speed, then YES/NO |
| +140 | A while letters print: no sound, no change |
| +200 | A on YES: sound 0x5DC; "learned" prints and waits for A |
| +320 | A at the wait: sound 0x5DC |
| +328 to +338 | the fade out: 2, 5, 7, 10, 13, 16, every 2 frames |
| +348 | the script goes on, 549 giving 0 |

The pictures show each change a frame later than the registers. The engine counts in the pictures' frames. Other keys (from
measuring runs): Up and Down move the list cursor and Left and Right turn the page, each with 0x5DD; B opens the
stop question. The messages are bank 645's: entries 0-10 for 548 (mode 0), 11-21 for 545's relearnable list (mode
1, not run). Their 0x0201 and 0x0202 codes (a pause, a sound or jingle) are not modelled.

What the screen draws (the explainer's reading of the art, `likely`; `confirmed` for the pictures listed below):

- graphic/waza_oshie_gra.narc: BG 2 from members 10-12 (tiles, a 512-wide screen, colours), scrolled 256 for the
  contest page; the cursor (members 0-2), the page arrows (3-5) and the scroll arrows (6-8), in member 9's colours.
  The arrows move by their animations' steps, 6 frames of 4 ticks, a tick every other frame, all the time; the
  cursor takes member 9's second row once a move or CANCEL is picked; the scroll arrows show only while browsing.
- The type and category icons from battle/graphic/pl_batt_obj.narc, chosen by ARM9's tables (0x020F0AF0 and
  0x020F0B4C by type, 0x020F0AE4 and 0x020F0AE0 by category), in member 74's colours with cells 242.
- The battle page: category, power, accuracy, PP (bank 645 entries 22-25, 29-31, "---" for none), the description
  (bank 646). The contest page: APPEAL PTS and six hearts on BG 2 (tile (34 + 2k, 5), 2 x 2 tiles; full from tile
  14, one for each 10 of appeal, the signed byte at +4 of ARM9's contest effect table 0x020F568C, 26 bytes an
  effect), the description (bank 210 entry effect + 45). Labels in member 12's row 15, letters 15 and shadow 14,
  values 1 and 2.
- The message box as play's, and YES/NO at tile (23, 13), 7 wide, in the message box's colours.

Checked against the game's pictures (both screens, 5 bits a colour): every changed picture of the YES run from +47
to +340 and of a run that turns the pages and moves to CANCEL equal the game's, but for: the ▼ of a page wait,
which play does not draw (52 pixels); a few letters printed a frame early (about 30 pixels at +106, +121, +133,
+202, +214, +238); and the page turns, which the game shows 5 frames (to the contest page) or 10 frames (back)
after the press, and a cursor move 2 frames after, where the engine changes at once. The hearts are equal for
Swords Dance's 0 full; a move with appeal was not seen. The forget pick (four moves known) goes to the summary
screen, which play does not draw: it answers as if closed with B, so the move is not learnt (O212).

## The Hall of Fame

Command 176 (script-commands/100-199.md, Command 176) opens the game clear, whose first screen is the Hall of Fame
entry (overlay 86). In play the menus draw it while the game clear is open (`apps::FameScreen`, `apps::famePicture`;
`pt_menu --fame FRAME[,PRESS]` draws it): each party member that is not an egg, then the player with the whole party,
until A or B. The music is 0x493; each member's cry plays as its lines start. The credits follow it (The credits);
the save's screen comes between them (The game clear's save).

Its timeline, frames after 176 runs, `confirmed` by `tools/harness/menu_fame.py` from script_fame_write.py's set-up
(Turtwig, an egg and Chimchar; the egg is left out). The pictures show each change a frame after the registers; the
engine keeps the pictures' frames.

| Frame (registers) | What |
|---|---|
| +15 | music 0x493 |
| +20 to +52 | the upper screen fades in from black, a 16th every 2 frames |
| +56 + 315n | member n's turn: over 28 frames its sprite's middle slides from x 192 to 72 (odd members 64 to 184), row 96, and window 0, 96 wide, rows 32-160, slides with it to 24-120 (odd 136-232) |
| +126 + 315n | its cry |
| +127, +171, +212 (+315n) | bank 351's entry 0 (two lines); its nickname and entry 1, 2 or 3 by its gender (species, level); entry 4 (the trainer's name) and its origin, entries 5-11. Each line centred in a 136-wide column at x 120 (odd members x 0), rows 16, 32, 48, 64, 96, 112 |
| +279 + 315n | over 28 frames the window and the text rise: the window's top from 32 to -160, the text 256 rows; the text is then cleared |
| +310 + 315n | the sprite hidden |
| last + 257 | the group: over 28 frames the player's picture rises from row 232 to 104 at x 128 while the window (88-168, 144 high) drops from -144 to 24 |
| + 70 | over 12 frames the window widens to the screen's width |
| + 82, + 85 | entry 12 at row 4 and entry 13 (name, id in 5 digits, hours, minutes) at row 172, centred |
| + 128 + 10n | member n slides in over 8 steps of 2 frames from x -40 (odd members 296) to 160, 96, 192, 64, 224, 32 by slot, rows 96, 96, 88, 88, 80, 80 |
| + 231 | a new A or B is read from here (two members; for other counts a guess) |
| press + 4 | the window closes, 3 rows a frame for 24 frames, from 24-168 to 96-96 |
| press + 31, + 33 | black 8, then 16; then the music fades for 30 frames and the save follows |

The art (the explainer's reading, `likely`; the pictures agree): graphic/dendou_demo.narc member 3's tiles for both
layers, screen 0 the members' backdrop (BG3), screen 1 the group's (its colour row 2), screen 2 the frame (BG2) that
hides all but the window, colours member 4, the text in row 1's colours 1 and 2. The Pokémon are their still front
pictures (as in battle) drawn as 80 x 80 sprites; the player's picture is poketool/trgra/trfgra.narc's first cell of
trainer class 0 (1 for a girl, not run), tiles member 5 x class, colours + 1, cells + 2.

Checked against the game's pictures at 5 bits a colour: +700 equal; at +260, +400 and +880 the text and the black
are equal, and the window differs in its spotlights (the 3D layer, not drawn) and, at +160, in the Pokémon's second
frame (its animation, not played). The origin line is drawn for another trainer's Pokémon (entry 7) and a catch's
place (entry 5) only; the game's rule (origin game, fateful encounters, eggs' places) is the explainer's, not run
(O183). The confetti, the spotlights, the second frame and the music's fade are not drawn or played (O183).

## The game clear's save

After the Hall of Fame, command 176 shows the save on the upper screen: black, then the field's message box (27 x 4
tiles at tile (2, 19), in the player's frame style) prints bank 213's entry 15 at the player's text speed, with no key
to press, while the clock turns at the box's right edge. The engine writes at once and turns the clock once (128
frames) after the line is out, its own choice. When the write ends, entry 16 (the player's name in buffer 0) prints
in the same box, or entry 18 if the write failed; sound 0x61B plays, the screen fades to black and the credits start. By the explainer's reading (`likely`) 176's field task draws it, not an overlay; the clock is member
23 of graphic/pl_winframe.narc, 8 pictures of 2 x 2 tiles in the frame's colours. In play `apps::ClearSaveScreen`
and `apps::clearSavePicture` draw it (`pt_menu --clear-save FRAME`), with no music, and the result line follows
`ScriptState::saveWritten`.

Its timeline, frames after A ends the scene (P), `confirmed` by `tools/harness/menu_clear_save.py` from menu_fame.py's
set-up: the engine's pictures and the game's agree at 5 bits a colour on all 19 frames it checks. The engine counts
from the scene's end, P + 62.

| Frame | What |
|---|---|
| P + 33 to + 115 | black (the game fades in from black over 16 frames from +97, on a black screen) |
| P + 116 | the box, empty |
| P + 117 | the first letter, then one every 4 frames at the mid speed; the clock's first picture, the next every 16 |
| write's end | the game's lasts as long as its flash (the saved line at P + 1655 here); the engine's clock turns once |
| + 0 | the saved line's first letter replaces the saving line; the clock stays one more frame |
| last letter + 5 | sound 0x61B |
| last letter + 48 | the fade out, two 16ths every 2 frames, black at + 62 |
| last letter + 69 | the credits' music; the credits start |

## The credits

After the Hall of Fame and the save, 176 runs the credits (overlay 99). In play the menus draw them when the Hall of
Fame ends (`apps::CreditsScreen`, `apps::creditsPicture`; `pt_menu --credits FRAME[,GIRL]` draws one frame), with
music 0x4A2. PC rule R2: of the two screens only the lower one is drawn, where the game's backdrops, pictures and
text are; the text rises from it into the upper screen, which shows more of the backdrops. After FIN fades out the
game resets to the title: `pt_play` goes back to it, with the battery save as the file then holds it. Play draws a
frame only when it changes (every second frame), and each backdrop's layer once (`apps::CreditsLayers`), as their
software drawing was too slow in the sanitized build.

Their clock is a pass of their main, which runs every second frame: the first pass 4 frames after music 0x4A2, the
second 7 later, then one every 2. In DeSmuME about 1% of the passes take 3 frames or more (10,129 passes in 20,404
frames); the engine keeps 2, so it runs about 1% faster than the emulator and the scenes stay in step with the text.
`confirmed` by `tools/harness/menu_credits.py`, which counts the passes before each register write, and the skip and FIN's
fade out by `menu_credits_skip.py`:

| Pass | What |
|---|---|
| 1 to 26 | scene 0: backdrop 0 fades in from black (a 16th every 1.5 passes) |
| each pass | the text rises a row: the screen's top is row (pass − 242) along the scroll |
| 1832 to 1855 | scene 0 fades out |
| 1857 + | scene 1: pictures 0-6 at passes 1857, 2322, 2723, 3124, 3525, 3926, 4327; each fades in (24 passes the first, 31 the others), holds, and fades out over 30 from 2260, 2661, ... 4666 |
| 4817 | scene 2: backdrop 1, fading in and out over 24 passes, until 6025 |
| 6027 | scene 3: pictures 7-9 at 6027, 6392, 6693, leaving at 6329, 6630, 6931 |
| 6964 | scene 4: backdrop 2 until 8005; from 7620 its colour row 1 steps through member 17's 8 palettes, one each 4 passes |
| 8006 | scene 5: the text is gone; last pictures 0-3, each mixing into the next over 16 passes from 8036, 8081, 8126; fades out from 8172 |
| 8204 | scene 6: FIN (bank 548's last entry) on black, centred at row 80, letters 3 apart, fades in over 30 passes |
| 10082 or A/START | FIN fades out over 45 passes; the reset 47 passes on (pass 10129) |
| START before 8204 | only when flag 0x964 was set before this clear: both screens go to black, text too, at 2, 5, 7, 10, 13 and 16 16ths one pass each; then FIN fades in, and leaves at 10082 or a key as above |

The text (the explainer's reading, `likely`; the pictures agree): bank 548, one line per entry, its row along the
scroll in overlay 99's line table (offset 0x3F64: entry, row, centred; 6 bytes each). Entries 0 and 1 are centred,
the others start at x 32; the window hides rows 168 and below. Colour command 0xFF00 with n draws in the text's
colours 2n+1 and 2n+2 (member 85). The fades darken all but the text.

The art: graphic/ending.narc. The lower backdrops are colours, tiles and screens 18/9/3, 19/10/4 and 20/11/5; they
drift by 0x40/4096 of a pixel each pass to the right (scenes 0 and 4) and 0x60/4096 up (scene 2). The pictures are
256-colour tiles 38-47 and colours 48-57 (a girl's 58-67 and 68-77) through screen 37, moved by overlay 99's table
(0x4614: x and y, the layer's reference point); the last ones 87-90 and 91-94 (a girl's 95-98 and 99-102) through
screen 86. Fades and mixes are computed on 5-bit channels as the console does.

Checked against the game's lower screen at 5 bits a colour, at the same pass: scenes 1, 3 and 5, the mixes and FIN
are equal (the mixes within a pass); in scenes 0, 2 and 4 the backdrops, the fades and the text are equal and the player's sprite, the 3D
trees, the lamp and the streaks are missing (the 3D layer and the sprites, not drawn). The text is one row off at a
few passes. A girl's pictures, the colour cycle of scene 2's
upper screen and entries 29 and 30's pen command (0x0203) are not run or drawn (O183).

## Field menu

X opens it in the field (`apps::fieldMenuPicture`, `apps::FieldMenus::step`). Its words are bank 367's entries: 0
POKéDEX, 1 POKéMON, 2 BAG, 3 the player's name (buffer 0), 4 SAVE, 5 OPTIONS, 6 EXIT, 7 CHAT, 8 RETIRE; the game lists
those it shows in the order 8, 7, 0, 1, 2, 3, 4, 5, 6, hiding 7 and 8 in normal play, and the cursor goes round from one
end to the other; B and X close it, and it opens on the entry chosen last, with sound 1533 (0x5FD; its sounds are in
[play-audio.md](play-audio.md), Menus). The window is 11 x 3n tiles for n entries at tile (20, 1), so its picture 104 x (24n + 16) at (152, 0); each
entry's words at the window's (28, 4 + 24 x row). Its frame is `graphic/pl_winframe.narc` member 1's nine tiles, not
member 0's, in member 24's colours (BG palette 11), and its window's colours are `graphic/pl_font.narc` member 7's (BG
palette 12): both read in palette RAM with the menu open and found in the ROM by their bytes (`apps::MenuStyle::List`).

`confirmed` by `menu_field.py`: from a save state on Route 201 with one Pokémon, X shows POKéMON, BAG, the player,
SAVE, OPTIONS and EXIT, and every pixel of the engine's picture (`pt_menu --field 0`) equals the game's. Fonts 0 and 1
of `pl_font.narc` draw these words the same; the engine uses 0; which one the game uses is open (not run).

The icons and the highlight of the cursor's row are sprites (`apps::FieldMenuSprites`), found by reading the game's
OAM, sprite VRAM and palette RAM with the menu open and finding the bytes in the ROM: `graphic/menu_gra.narc` member 6
holds ten 32 x 32 blocks of 16 tiles; the game loads blocks 0-6 and shows block n for entry n (Pokémon 1 to Exit 6
seen; the Pokédex as 0 is a `guess`, as are Chat and Retire; the girl's Bag is block 9, below), each at the screen's (158, 4 + 24 x row), over the
window. Member 2's three blocks are the highlight, 2, 1 and 0 from the left at (156, 188, 220; 4 + 24 x cursor), below
the icons. Member 5's colours: row 1 for the highlight and the chosen icon, row 0 for the others. The chosen icon is an
affine sprite in its own 32 x 32 box: member 3's animations, three for block n from 3n, at rest, growing and rocking.
Growing is 1, 1.1, 1.3, 1.1 and 1 times its size for 1, 3, 3, 3 and 1 ticks; rocking turns it 0, 4, 8, 10, 8, 4, 0,
-4, -8, -10, -8 and -4 degrees, 2 ticks each, round and round; a tick is 2 frames. The menu opens rocking; when the
cursor comes to an entry it grows, then rocks from the start. The sprite's matrix is the sine and cosine of the turn
(a table of 4096 steps in 20.12), times 4096 over the size, shifted down 4 bits (OAM read each frame: `confirmed`).
`fieldMenuPose` gives the pose; play counts the frames in `FieldMenu::chosenFrames`.

`confirmed` by `menu_field.py ROM STATE PPM CURSOR FRAMES` (`pt_menu --field CURSOR,FRAMES`): 0 of 15,588 pixels differ,
opened on row 0 at frames 2, 47, and after Down to rows 2 and 5 at frames 2, 30 and 50; a sweep of every frame 2-60,
opened and after two Downs, matched the engine's frame for frame. The game shows the menu, and a moved cursor, 2 frames
after the animation starts (6 frames after X's first frame, 2 after Down's), `kFieldMenuShownFrom`: before it no menu,
or the cursor where it was, its icon still turning (`fieldMenuShown`). `confirmed`: after a third Down, frames 0 and 1
equal `pt_menu --field 2,22` and `2,23` (row 2, 22 frames on), frame 2 equals `--field 3,2`; 0 pixels differ.

The girl's Bag is block 9 of member 6, with animations 27-29 (`fieldMenuBlock`; the other entries are the boy's).
`confirmed` by `menu_field.py` with `PT_GIRL=1`, which sets the profile's gender byte (0x0227E230) before X: rows 0
and 1 at frame 10 equal `pt_menu --field C,10 --field-girl 1`, 0 pixels differ; without the byte set, 458 differ.
Play takes it from the scripts' gender (`ScriptState::gender`).

In play, `FieldMenus::step` opens it on X when the field is still (no battle, script, message, motion or scripted
move); while it is open the field waits, as for a battle. It shows the Pokédex first once it is given (`ScriptState::dexGiven`,
section 7 + 0x31A), and Pokémon when the party has a member. Exit, B and X close it; the Pokédex opens its screen
([pokedex-screen.md](pokedex-screen.md)), in the national order when + 0x31B is 1; Pokémon opens the party screen
and Bag the bag's screen ([pocket-screen.md](pocket-screen.md)); the player's entry opens the trainer card
([trainer-card.md](trainer-card.md)), whose Down shows the badge case in its place; Options opens the options screen ([options.md](options.md)); Save closes the menu and starts the save script
(Save, below); each other entry draws a plain window over the message box's place with our own words saying it is not there yet. The game's field
goes on behind its menu (its clock and generator); ours waits (O49). `field_menu_test` opens it over Route 201 with a
party of one, moves to Bag, finds every opaque pixel of its picture in place, chooses Bag and closes it with B; with the Pokédex given, it opens
the list page, Turtwig's entry page and its area page and goes back, each drawn as the Pokédex's pictures draw them
with Turtwig's sprite. The menu's
Pokédex row in first place and A opening the list are what `tools/harness/dexscreen_picture.py` does from
`grass-jit.dst`; the game's sounds and timing on the way in and out are not measured.

## Party screen

The field menu's Pokémon entry opens it (`apps::partyPicture`, `src/apps/party_screen.*`). On the DS it is the upper
screen, the main engine (POWCNT1 bit 15 set); the lower screen's art is not drawn. Its background layers, from the
harness's reads of the game's registers, screen maps and palette RAM with it open (the explainer pointed at the
members):

- BG 3: `graphic/pl_plist_gra.narc` member 17's screen, member 15's tiles, member 16's colours.
- BG 2: the panels, 16 x 6 tiles each, two columns of three, the right one a tile lower, at tiles (0, 0), (16, 1),
  (0, 6), (16, 7), (0, 12), (16, 13). A member's panel is member 22's block at its (0, 0) for the first panel and
  at (0, 6) for the others, drawn in colour row 3 + panel; an empty one is its block at (0, 12) as it is. A member's
  row is member 16's row 3, plus 4 for the chosen panel and 2 for a fainted member, with entries 9-12 from row 3, 4
  or 5 by the HP bar's colour class (green, yellow, red; the HP box's rule). Seen: row 3 of the game's palette RAM
  with the first member chosen at full HP is row 7's with row 3's 9-12. The blocks are `confirmed` by
  `tools/harness/menu_party.py` with 1, 3 and 6 members (the first copied into the next slots: 0 pixels differ); the
  fainted row is a `guess`, not run.
- BG 1: each member's words, in tiles from its panel's place: the name at (6, 1) in font 0 (colours 15 and 14 of row
  0), the gender sign 64 pixels on (bank 453, 27 male in colours 3 and 4, 28 female in 5 and 6); the level at (0, 4):
  the level sign (`pl_font.narc` member 4's small tiles 11 and 12) at pixel (5, 2), the level in three left-aligned
  small digits from 21; the HP at (7, 4): now right-aligned in three digits from pixel 4, the slash (tile 10) at 28,
  the full HP from 36, all 2 down; the HP bar at (8, 3), 48 pixels at most, its rows 2 and 5 in colour 10 and 3-4 in 9
  of the panel's row. CANCEL (bank 453, 1) centred in a window of 5 x 2 tiles at tile (26, 21).
- BG 0: the field's message box frame (`MessageArt`) around a window of 20 x 2 tiles at tile (2, 21), 2 frame tiles
  on its left and 3 on its right, with bank 453's 29, the prompt.

Sprites, read from the game's OAM, OBJ VRAM and OBJ palette RAM with the screen open, each placed by its cell's
centre (the explainer pointed at the templates and tables):

- CANCEL's box: `pl_plist_gra.narc` member 11's tiles, member 10's cells, member 8's colours, centred at (232, 176),
  cell 0, or cell 1 (lit) while the cursor is on CANCEL. OBJ priority 2: under BG 1, so CANCEL's word shows on it.
- The cursor's frame: members 7 and 6, centred at (64, 25), (192, 33), (64, 73), (192, 81), (64, 121), (192, 129) by
  panel; cell 1 on the first panel, cell 0 on the others; hidden on CANCEL.
- Each member's ball: members 2 and 1, centred at (16, 14), (144, 22), (16, 62), (144, 70), (16, 110), (144, 118);
  cell 1 (open) on the cursor's panel, cell 0 on the others.
- Each member's icon: `poketool/icongra/pl_poke_icon.narc` member species + 7's tiles, member 4's cells, member 0's
  colour row given by the species' byte in the ARM9 code's table at 0x020F0780, centred at (30, 16), (158, 24),
  (30, 64), (158, 72), (30, 112), (158, 120). On the cursor's panel it sits 2 right and 2 down, and, unless
  fainted, 3 up on its first frame and 1 down on its second (a hop). Its two frames change every 8 frames at full HP,
  12 in the green, 24 in the yellow and 40 in the red, the first frame 2 short; a fainted icon holds its first frame
  (seen on the game's OAM tile with the HP written to 23, 22, 12, 11, 5, 4, 1 and 0 of 23).
- Priority 1, over BG 1 and under BG 0, the lower OAM entries on top: the icons, then the balls, then the cursor.

`confirmed` by `menu_party.py`: from a save state on Route 201 with one level-6 Turtwig, copied into the next slots,
the game's BG layers and sprites, composed by priority on a frame where the icons show their first frame, equal the
engine's picture (`pt_menu --party COUNT --cursor N`) in every pixel (49,152, 0 differ) with 1, 2, 3 and 6 members,
the cursor on the first, second and fourth panel and on CANCEL; with the icons' second frame or another cursor, the
check finds 390 and 9,498 pixels apart. Not compared: lower HP on the panel's words and bar, a female or genderless
member, an egg or a form (their icons are not read: none is drawn), another species' icon colour row, a status
(open, `guess`: whether it takes the level's place and changes the icon's animation), the status sprite,
the lower screen. When the screen opens is not matched: the game takes about 38 frames to show it.

In play, its keys are ours (the game's cursor is not read): Up and Left go back through the members and CANCEL, Down
and Right on; B, or A on CANCEL, goes back to the field menu. `field_menu_test` opens it
from the field menu over Route 201 and finds the picture in place on a software device.

### The mouse

Our own (controls.md, Party, bag, Pokédex, boxes, the trainer card), hit by where the screen draws things; the right
button is Cancel. Moving over a member's panel (16 x 6 tiles at `kPartyPanels`) puts the cursor there; a click on one,
or on CANCEL's box (48 x 24 round (232, 176)), puts it there and presses Confirm (`pointedParty`, in every pick that
moves the members' cursor: the menu's, GIVE's, medicine's, TMs'). A click on a row of a member's menu chooses it.
The contest's and Day Care's menu and a TM's moves' list (at the top right) take a row the same way; YES/NO
(GIVE's switch, a TM's questions) takes a click on either; a message waiting for A goes on at a click. Tested in
`pointing_test`, and in play by `field_menu_test` (`teachByMouse`: HM06 from the bag to Bidoof by clicks alone).

### A member's menu

A on a member opens its menu (`apps::MemberMenu`, `src/apps/party_member.*`): the game's window of 12 tiles and two
rows an item at the bottom right, the question "Do what with" its name (bank 453, 37) in a box of two lines, and the
cursor's frame grey. The game's items, in this order: SUMMARY (146), the member's field moves in the order of its
moves, in the blue of the male sign, SWITCH (145), ITEM (147; MAIL, 148, for a member that holds one: `likely`) and
CANCEL (152). An egg's are SUMMARY, SWITCH and CANCEL. In zone 493 there is no SWITCH and no ITEM (`likely`, the
explainer's reading). Ours shows the items that work: the field moves that play starts from here (not Cut,
which the game lists too), SWITCH, ITEM and CANCEL; SUMMARY and MAIL are to come (O49), so a member that holds a letter
has neither ITEM nor MAIL.

Up and Down move round the items, from the first to the last too. B, or A on CANCEL, goes back to the members with
the cursor on the same one. Every press that does something has sound 0x5DC. A on a move hands it to play, which asks
the game's check (`Game::checkUse`, field-movement.md, From the party menu): allowed, every menu closes and the use
starts on that frame (`Game::use`); otherwise the menu stays open, without the game's message.
Every field move the party menu uses is offered; Fly opens the town map first ([town-map.md](town-map.md)). Teleport goes to the outside tile of
the place to wake (`sim::wild::respawnOf`), and a white-out in play sets `FieldState::escape`, Dig's way out, to that
tile facing down, as the game does (field-movement.md, The saved words). `field_menu_test` picks Teleport on Route 201 and finds the player at
home's outside tile on frame 405. At Sweet Scent's end (`FieldState::scented`), `Game::step` asks `sim::wild::scent`:
on an encounter tile a battle starts, otherwise script 2028 runs; `play_test` finds both on frame 320 on Route 201.

### A member's item

ITEM asks its question (bank 453, 38) over a menu of three: GIVE (160), TAKE (161) and CANCEL. B or CANCEL
goes back to the members with the cursor on the same one.

- TAKE prints one answer: 81, the member holds nothing; 82, taken, buffer 0 its name and buffer 1 the item's; 83, no
  room, where the bag has 999 of the item, and nothing changes. A or B then goes back to the members, without a sound.
  In the game the bag has the item one frame before the member loses it; ours does both at once (`Game::takeItem`).
- GIVE opens the bag on the pocket it was left on. A on an item picks it at once, without the item's menu, and the
  party screen gives it to the member as the bag's GIVE does (Giving an item): the question about a held item included.
  A key item cannot be held: bank 7's text 46 (buffer 0 the item), closed without a sound, and the bag stays. B or CLOSE
  BAG goes back to the members.

MAIL, for a holder of a letter, opens READ, TAKE and CANCEL under text 39. READ shows the letter. TAKE asks whether it
goes to the PC (43): YES sends it there (46); NO or B asks whether the letter may be lost (47), and YES gives the paper
back to the bag (51). Not built: play's state has no letters (O49).

`confirmed` by `tools/harness/menu_item.py`, seven cases, each checking its texts, the held items and the bag;
`field_menu_test` plays the first five. Text speed MID; the frames were not compared.

### Switching two members

SWITCH asks its question (bank 453, 30) with the picked member's panel green (member 16's row 10) and a thin light
line round it, over the cursor's frame (member 6's cells 2, and 3 for the first panel); the panel under the cursor is
green too, a fainted member's as well. B, A on the same member and A on CANCEL give up, with the cursor on the picked
member. A on another member trades their places. Both panels slide out, those of the left column to the left and those
of the right one to the right, each to its own column's side also when both are in one column, and come back with each
other's member. Counted in frames from the A's sound:

| Frame | What |
|---|---|
| 0 | sound 0x5DC |
| 2 | sound 0x6A0 |
| 3 | both frames are gone |
| 7-35 | the panels, 8 pixels further out every second frame; gone at 37 |
| 38 | sound 0x6A0 |
| 41-71 | the panels come back, 8 pixels every second frame; in place at 71 |
| 71 | the two party entries change places, once and whole; the panels are no longer green |
| 72 | the first prompt |
| 73 | the cursor's frame, on the second place |

`apps::PartySwitch` counts these, `Game::swapMembers` makes the trade. Keys do nothing meanwhile. An egg or a fainted
member can stand first. What a save keeps by member is found by the member, not by its place, so nothing else moves
with it; while a battle or what follows it is on, which names members by their place, the trade is refused.

`confirmed` by `tools/harness/menu_switch.py` (the menu, the egg's menu, both slides, the three ways to give up), and
`field_menu_test` plays the same keys. Its pictures of the slide (`menu_switch.py --compare`) are the game's but for
the FNT badge, which is not drawn yet (O49), and the icons, which move on their own clock. Ours, not measured: how the
cursor moves from panel to panel.

### Picking a member

Command 677 (an in-game trade's script, script-commands/500-599.md, Commands 550-554), and 401
(script-commands/400-499.md, Command 401), open the same party screen over the field while its script waits
(`ScriptState::partyScreen`), with `FieldMenus::picking()` set. The cursor moves as above. A on a member closes it with
that member picked, and B or A on CANCEL with none: `stepMenusInPlay` hands the answer to `Game::choosePartyMember`, and
the script goes on at the next step. No member menu opens. `field_menu_test` picks the second member, and leaves with B.
Ours, not measured: the game's screen in this mode (its prompt, and any menu on A) was not read, so the field menu's
prompt and picture are shown (O104).

### The contest's pick

Command 404 (script-commands/400-499.md, Commands 404 and 405) opens the same screen with its terms in
`ScriptState::contestPick` (`src/apps/party_screen_contest.*`). As it is drawn, each member is checked with
`script::mayEnter`: whether it can fight, its moves, and its ribbon word of section C + 0x18. In each member's panel,
bank 453's entry 0xB4 (the able label) or 0xB5 (the unable label) takes the HP's place at tile (6, 4) from the panel,
in the names' colours. The HP numbers and bar are not drawn, and the bar's box is not either: columns 6-14 of its tile
row in sheet 22 are tile 0x17, the panel's plain fill (the explainer: the game fills that strip after the panel;
`confirmed` below). The level and gender stay.

A on a member plays 0x5DC and opens its menu: the cursor's frame turns grey as in GIVE, and the box at the bottom is
replaced by a smaller one, 13 tiles wide, that prints entry 0x25, the question naming the member, whole. At the bottom
right, a window of the YES/NO menu's frame, 12 tiles wide and two rows of tiles an item, lists ENTER (0x9A), SUMMARY
(0x92) and CANCEL (0x98) for a member that may enter, and SUMMARY and CANCEL for one that may not. Its letters are in
the party screen's font and colours 1 and 2 of its colour row 0; the cursor's arrow is at the window's left and the
items 8 pixels on. The cursor starts on the first item and wraps. ENTER closes the screen with the member picked, as
677's A does. SUMMARY closes it with the member and `summary` set (`Game::choosePartyMember`), which 405 gives; script
file 212 then shows the summary and opens the screen again, not run in play (O190). CANCEL or B closes the menu and keeps the
cursor. Ours, not measured: 0x5DC on each move and choice in the menu.

Evidence: the explainer gave the entries, places and colours (`likely`). `tools/harness/menu_contest.py` makes them
`confirmed`: the screen as it opens, Turtwig's menu and Chimchar's (may not enter) against `pt_menu --contest`, every
pixel equal. `field_menu_test` opens both menus, cancels each, enters Turtwig and picks its SUMMARY.

### The Day Care's pick

Command 656 (script-commands/600-699.md, Commands 656 and 657) opens the same screen in the game's mode 18, with
`ScriptState::contestPick` marked `dayCare`. The cursor starts on 656's slot. The panels are mode 0's, with the HP
(the explainer's reading, `likely`; not compared in pictures). A on a member opens the contest's question and menu,
with bank 453's entry 0x97 in place of ENTER; an egg's menu has only SUMMARY and CANCEL. The pick and SUMMARY close the
screen with the member, B on the list with none; 657 tells them apart. `tools/harness/day_care_pick.py` confirms the
answers. The game asks before it picks a member that holds a Ball Capsule; the engine does not (O214).

### The Tower's team pick

Command 477's case 30 (the Battle Tower) opens the screen in the game's mode 0x11 with `ScriptState::teamPickScreen`:
the team's size and a level cap of 100 (`script::TeamPickAsk`). `apps::FieldMenus` steps it in `field_menu_team.cpp`;
its parts are `src/apps/party_screen_team.*`. All of it is the explainer's reading of the game's code (`likely`), not
yet compared with the game in the harness; the words are bank 453's.

- A member may be picked unless it is an egg, its level is over the cap, or its species is one of the 18 in ARM9's
  list at offset 0xF05BE (`Game::frontierBanned`). Each panel shows, where the HP is, its order in the team (entries
  0xA9 to 0xAE), else 0xA7 for one that may be picked and 0xA8 for one that may not.
- A on a member plays 0x614 and opens the contest pick's menu: ENTER (0x9A), SUMMARY (0x92) and CANCEL (0x98); NO
  ENTRY (0x9B) in place of ENTER for a picked member; SUMMARY and CANCEL only for one that may not be picked. ENTER
  puts the member last in the team; NO ENTRY takes it out and the later ones move up (a `guess`: the game's order
  of its pick bytes is not traced). SUMMARY only closes the menu: play has no summary screen (O190).
- The cursor's stops past the members are CONFIRM (entry 0) and CANCEL. CONFIRM's box is CANCEL's sprite a box higher,
  at (232, 152) (a `guess`: where the game draws it is not read). A on CONFIRM checks the team: too few picks gives
  the message by the size (0x6B for 2, 0x77 to 0x7A for 3 to 6, 0x1D else), then two of a species 0xB6, then two
  holding the same item 0xB7, each with the buzzer (0x5F2); the screen stays, the message until the next key or
  click. A team that passes plays 0x614 and closes the screen with the picks (`Game::chooseTeam`,
  `script::teamPicked`). B, or A on CANCEL, closes it with none at once, the picks dropped.
- The mouse: a panel, CONFIRM's box or CANCEL's puts the cursor there and a click presses A on it; the menu's rows
  as the contest pick's. The refusal's window is ours, 22 tiles wide from tile column 2, its frame touching the boxes.

The Battle Hall's, Castle's and Arcade's counters (commands 716, 722 and 729 in mode 4) open the same screen in the
game's modes 0x16 and 0x17 (`script::TeamRule`). In the harness (`confirmed` by
`tools/harness/script_frontier_counters.py`) it has the same six panels, their labels, the prompt and CONFIRM over
CANCEL. The Hall bars a member below level 30; the others take any level. After the size, the Hall's CONFIRM wants
every pick of one species (message 0xC9), and the others' wants different species (0xB6) and lets two hold the same
item. Too few picks says 0x1D for a team of 1, 0x6B for 2 and 0x77 for 3.

Not done (O240): the game's prompt for the mode, the pictures compared with the game's, and the harness runs the
explainer named (the labels' window over the HP, the menu's words, too few picks, B, SUMMARY's return to the screen
with the cursor and picks kept).

### Giving an item

GIVE in the field bag's item menu opens the party screen in its give mode over the bag (`apps::Give`,
`src/apps/party_give.*`), with bank 453's entry 31, the give prompt, as the prompt. The cursor moves as
above. B, or A on CANCEL, plays 0x5DC and goes back to the bag's list. A on an egg plays the buzzer (0x5F2) and the
prompt stays. A on another member plays 0x5DC, the cursor's frame turns grey (its colours from the sprites' next row,
row 1's colour 15), and:

- holding nothing: the item leaves the bag and the member holds it on that frame (`takeGive`, `Game::giveItem`); the
  box prints entry 118, naming the member and the item it now holds (buffer 1 from bank 392);
- holding an item: entry 78, naming the member and the item it holds (buffer 1 from bank 393, the names with their
  article). A or B on its printed first page plays 0x5DC and prints its second, which asks whether to switch the
  items, then YES/NO opens at tile (23, 13), 7 x 4, as TRASH's. YES plays 0x5DC, gives the item and puts the old
  one back in the bag, and prints entry 84, naming the old item and the new; NO or B plays 0x5DC
  and goes back to the bag;
- holding Mail: entry 77, which says the Mail must come off first.

Once a message is done, A or B goes back to the bag's list, without a sound. The message prints in the field's box
(tile (2, 19), 27 x 4), as TRASH's first page prints; a later page prints evenly, its letter k on frame 2 + k x L
after the press (L the frames a letter), and YES/NO opens L + 3 frames after its last letter. The fades between the
bag and the party screen are not drawn.

The held-item mark: `pl_plist_gra.narc` members 20 (tiles) and 19 (cells: 0 an item, 1 Mail), in member 21's
colours, its cell's top left 8 below the member's icon's centre ((30, 24) on the first panel), over the icons.

Evidence, `confirmed` by `tools/harness/party_give.py` from `grass-jit.dst`, Turtwig and 15 Repels and 5 Super
Repels, at each text speed: the sounds of B, the pick, the page and YES, and none on the closing A; the Repels' count
on the A's frame or the next (the next at SLOW and FAST), the Super Repels' on YES's and the Repel back two frames
later; the first page's letters from frame 3 (4 at SLOW and FAST); the second page's letters and YES/NO at SLOW (317
frames after the A); at MID and FAST YES/NO opens a frame from the rule (162 and 43; the engine 161 and 44). At MID,
the engine's pictures (`pt_menu --party 1 --give ITEM,STAGE,OLD`) and the game's upper screen: the prompt, the
answer, the question with YES/NO and the swap's answer, 0 of 49,152 pixels differ; the question's first page, 52, the
page arrow the box does not draw (O35). Where to look came from the explainer (the mark's members and place, when the
item moves, B and NO, the egg and Mail cases). Not run: the egg, a member holding Mail, the old item not fitting
in the bag (the game says entry 83 and undoes both: refused here), giving Mail (the game opens the mail writer: here
the bag stays), the Griseous Orb's form change. A held item the battles do not play refuses their turns
([battle.md](../re/battle.md), Held items).

### Medicine

USE in the field bag's item menu on medicine or a berry (field use 1 or 8; `sim::medicine::played`: HP, cures, revives
and effort values, with friendship) opens the party screen in its medicine mode over the bag (`apps::Medicine`,
`src/apps/party_medicine.*`), with bank 453's entry 32 as the prompt. The cursor, B and CANCEL are as in give mode. A
on a member plays 0x5DC, and `sim::medicine::effect` decides from the item's record ([items.md](../re/items.md), Party
use) and the member:

- no effect (an egg, HP full for an HP item, a status it does not cure, a revive on a member with HP, no
  room for effort, an effort berry at 0 effort and 255 friendship): entry 105
  prints from the pick, nothing is used and no other sound plays;
- else the item leaves the bag on frame 3 after the pick (frame 1) (`takeMedicine`, `Game::useMedicine`) and the
  member's HP and status change then. For HP, 0x5EC plays on frame 5 and the panel's HP rises a point then and
  every 2 frames; the answer, entry 64 (the HP restored, buffer 1 the N) or 70 for a revive,
  prints from frame 3 + 2N. For a cure without HP, 0x5EC plays on frame 6 and the answer prints from frame 4: 65
  poison, 66 paralysis, 67 burn, 68 freeze, 91 sleep, 71 (healthy again) for an item that cures more than one;
- an effort value raised: entry 75, buffer 1 the stat (bank 551, entries 0-5), prints from frame 6 and 0x5EC plays on
  frame 7. One lowered by a berry has no 0x5EC, and entry 110 when friendship rises too, 111 when it does not, 112 for
  friendship alone. The stats are worked out again, and HP rises with its maximum. A friendship rise gains by the Soothe
  Bell, the Luxury Ball and the egg place (`friendshipAfter`), a fall does not. The amounts are the item's
  ([items.md](../re/items.md), Party use).

Once the answer is printed, A or B goes back to the bag's list, without a sound. The box and its letters are as
GIVE's.

Evidence, `confirmed` by `tools/harness/menu_medicine.py` from `grass-jit.dst` at MID, Turtwig (23 HP) with one item
in the medicine pocket a case: Potion at full HP, at 20 and at 5 HP; Revive at 0 (11 HP after); Antidote on a poisoned
and a healthy member; Burn Heal, Ice Heal, Awakening and Parlyz Heal on their statuses; Full Heal and Full Restore on
a poisoned member, and Full Restore at 10 HP. The sounds, the count's frame and the letters' first frame are as above,
except that Full Heal's and a Full Restore's entry 71 prints a frame later in the game (from frame 7: the engine 6 for
Full Heal; Full Restore at full HP matches, 7). The entries were found by drawing them (`pt_menu --medicine
ENTRY,HP,POINTS`) against the game's upper screen at frame 160: the message box 0 of 49,152 pixels differ in each case
but the Potion at 5 HP, still printing there; the icons differ only by their frame. Where to look came from the
explainer (field use 1, the record's bytes). Not run: Max Revive, a revive or Full Restore on a fainted member past
Revive, an egg, confusion's cure (not a field status). Berries, vitamins and herbs: `tools/harness/menu_bag_items.py`,
same state and speed.

**Evolution items** (field use 20, byte 1's 0x08; `sim::medicine::evolves`). Each panel says ABLE! or UNABLE! (entries
178 and 179) in place of its HP. A on a member plays 0x5DC. One that cannot gets entry 105, and the item is kept. One
that can: the item leaves the bag on the next frame, the screen fades out, the evolution scene begins 18 frames after
the A, and the bag's list comes back after it (`confirmed` for one member: 25 with items 83 and 84, by
`tools/harness/evolution_items.py`'s cases with the sounds, the messages and the pictures watched). Ours begins the
scene at once, with no fade. An egg shows UNABLE! (`guess`).

**A level** (Rare Candy: byte 1's 0x04; `sim::medicine::raisesLevel`, `Game::useLevelItem`). A on a member below
level 100, a fainted one too, takes the item and gives the level at once ([evolution.md](../re/evolution.md#by-an-item));
at level 100 entry 105 prints and nothing is taken. Then, each going on with A or B, which plays 0x5DC:

1. Entry 193, the member and its new level, prints from frame 4 or 5. Its jingle (code 0x0202) is not played, and the
   game takes no press before the jingle ends.
2. A window of 14 by 12 tiles at the top left: HP, Attack, Defence, Sp. Atk, Sp. Def and Speed, entries 185 to 190,
   each with a plus and what it gained; then the same with the new values.
3. For each move of the level in the learnset's order: entry 194 for one that took an empty slot. With four known, the
   machines' screens ask (entries 52 to 61, TMs and HMs), and "no" gives the move up.
4. The member evolves if it does at that level, by the scene, which B stops. Then the bag.

`confirmed` by `tools/harness/menu_candy.py`, 6 cases: a free slot, four moves with yes and with no, no move, a
fainted member (13 of 43 HP after a rise of 13) and level 100. Ours starts the line on the A's own frame, 3 or 4 earlier (from the code, not run side by side).

**PP items.** A on a member for an Ether, a Max Ether or a Leppa Berry plays 0x5DC and prints entry 40, which move,
over the list of its moves. A on a move plays 0x5DC; on the next frame the item leaves the bag, the PP rises, 0x5EC
plays and entry 69 prints, or entry 105 at full PP. An Elixir asks for no move: frames as a cure's, entry 69
(`confirmed`, `menu_bag_items.py`). The list is drawn in our window at the top right, not as the game draws it, and B
on it goes back to picking a member (`guess`).

**PP Up and PP Max** (byte 4's 0x40 and 0x80; `sim::medicine::kPpUp`). They ask for a move as an Ether does; the answer
is entry 72, or 105 when nothing is done. `confirmed` by `menu_bag_items.py`, 10 cases:

| Fact | Seen |
|---|---|
| A move's most PP is its base and a fifth of it for each PP Up, up to three (`sim::battle::mostPp`) | base 35 with two: a Max Ether fills to 49; base 40 with one: an Elixir to 48 |
| PP Up adds one, PP Max makes them three | from 0, 2 |
| The PP rise by what the most PP rise | base 35, 3 PP: 10 after PP Up, 24 after PP Max; base 5, 2 PP: 3 |
| The friendship rises | 78 to 81 |
| None at three, or for a move of 1 PP (Sketch); the item is kept | entry 105 |

The least base PP is 5 by the explainer's reading (`likely`); no move has 2, 3 or 4. A battler keeps its PP Ups
(`Battler::ppUps`), and a slot that takes a new move starts with none (`sim::battle::setMove`).

**Sacred Ash** asks for no member (`sim::medicine::wholeParty`, `FieldMenus::stepAsh`). The fainted members come in
order: each goes to full HP with 0x5EC, the count and entry 70, and A or B plays 0x5DC and goes on. After the last
press one Ash is taken and the bag comes back. A member with HP is left as it is, and with none fainted entry 105
prints and none is taken (`confirmed` for three members, the first and third fainted, by the same tool; the pace of
the first one's count is taken as a Revive's, `likely`).

The panel's status mark (O49) is not drawn, so a cure does not change the panel.

### TMs and HMs

USE on a TM or HM (items 328-427, the machines pocket) is made by the bag and the party screen together
(`apps::Teach`, `src/apps/party_machine.*`; `sim::machine`). The machine's move is the ARM9 table's
(`formats::item::kMachineMoves`). In the bag, bank 7's entry 58 (a TM) or 59 (an HM, a move among the table's last
8) prints in the message box, the move in buffer 0; A or B then prints entry 60, two pages, and YES/NO opens after it
as GIVE's. NO or B goes back to the list. YES opens the party screen in its teaching mode, bank 453's entry 33 the
prompt, each panel labelled where its HP would be by `sim::machine::fit` (`Game::machineFit`), in this order: an egg
UNABLE (entry 176); a member that knows the move LEARNED (177); else ABLE (175) if its species' bit for the machine
is set (personal +0x1C, [species.md](../re/species.md)), UNABLE if not. A on a member:

- ABLE with a free move slot: entry 61 (learned; buffer 0 the member, 1 the move) prints, and the move goes into the
  first empty slot with its base PP (`takeTaught`, `Game::teachMachine`). A TM is used up; an HM stays (the game
  tests the move, not the item). Friendship rises by 1 below 200 and 0 above (`kTaughtFriendship`), with the Luxury
  Ball's, the egg place's and the Soothe Bell's bonuses as 442's.
- LEARNED: entry 63; UNABLE: entry 62 (two pages). Nothing changes.
- An egg: nothing happens.
- ABLE with four moves: entry 52 asks whether to forget a move (two pages), then YES/NO. NO asks entry 55 (stop
  trying?) with YES/NO: YES prints entry 58 (did not learn), NO asks 52 again. YES on 52 prints entry 59 over a list of
  the member's four moves and the new one last (`apps::TeachStage::Picking`). Up and Down move its cursor, not round
  (0x5DC); A (0x5DD) on the new move, or B, asks 55; A on an HM's move prints bank 455's entry 156 (HM moves can't be
  forgotten) until A or B; A on another prints entry 60 (three pages, buffer 1 the move forgotten), and A or B after
  its last writes the new move into that slot as above (used up, friendship) and prints entry 61. Nothing is taken
  unless a move is replaced.

The game's list is the summary screen's move page (its template 0x020F410C, the fifth row the new move); play draws
the rows in the menu frame's window at the screen's top right instead, as the contest's menu, and Left and Right
(the page turn) do nothing.

Once the answer is printed, A or B goes back to the bag. Sounds: the pick and YES/NO play 0x5DC, a page 1500.

Evidence: the friendship rise is `confirmed` by `tools/harness/bag_tm_friendship.py` (TM06 from the bag on member
0 at friendship 50, 99, 150, 199, 200, 254 and 255: one change of event 4 a teach, 1 below 200 and 0 from 200).
The rest is `likely`, from the explainer's reading of the bag and the party screen (`bag-tm-teach.txt`,
`bag-tm-forget.txt`), not yet run
in the harness: the entries, the labels' order, the use-up test on the move, the friendship event and that no RNG is
drawn. Our harness has not checked the frames (the letters' timing is GIVE's), the sounds, or whether the game goes
back to the bag or to the field after the answer. The species record is the base form's: a form with its own record
(Wormadam, Deoxys, Rotom, Giratina, Shaymin) is not told apart.

### Poké Radar

USE on the Poké Radar (item 431), in the bag or by Y, asks `Game::checkRadar`: off grass, on the bicycle or with a partner
along it is refused with a rod's messages (`likely`). Allowed, the bag closes and `Game::useRadar` shakes the grass, or
starts the script that tells the steps missing (re/encounters.md, The Poké Radar).

### Repel

USE on a Repel, Super Repel or Max Repel (items 79, 76 and 77) is made in the bag, as the game makes it for these
items by their number (the explainer's reading). A pick plays 0x5DC. While a repel's steps are left, bank 7's entry
62 (a repel is still working) shows and nothing is used. Otherwise the steps become the item's record
byte 3 (100, 200, 250: `Game::useRepel`, `sim::wild::State::repel`), 0x600 plays and entry 61 (the player used the
item) shows; the item leaves the bag as the message closes (`takeUsedUp`). The bag stays open, and A or B closes
either message without a sound. Each step that ends on a tile takes a step off (`sim::wild::repelStep`); the step that
ends them meets nothing and starts script 2032, which plays 1500 and prints bank 213's entry 79 (the repel has
worn off). While steps are left, a wild Pokémon whose level is below the lead's (the first member with HP that is not
an egg) is kept off after the step's draws (`sim::wild::arrive`).

Evidence, `confirmed` by `tools/harness/bag_use.py` from `grass-jit.dst` at MID, a frame counting the A on USE as 1:
the step byte (RAM 0x02286223, the byte that went from 0 to 100, which the explainer places at save block 0x19
+ 0x14F) is 100 and 0x600 plays on frame 9, the message's letters from 10; on the closing A the count drops on frame 3,
with no sound; a Super Repel then shows entry 62, nothing taken, no sound but the pick's, nor on its closing A; with
the byte 2 a step left makes it 1, and with 1 makes it 0 on the step's frame 25 (the walk's last), playing 1500 then,
and the field shows entry 79. The entries match the game's upper screen by eye (`pt_menu --board 0,0 --message
BANK,ENTRY`). `likely`, from the explainer's reading, not run: the level rule and the fainted lead, no encounter on the
step that ends it, and a repel's count replacing rather than adding. The engine shows the messages whole at once
(the game prints them from frame 10), sets the steps on the pick's frame and plays 1500 from the script. A battery
save's repel byte (saves.md, 0x8073) is read on load and written on save.

### Escape Rope

USE on the Escape Rope (item 78) makes Dig's check (`sim::PartyUse::EscapeRope`; field-movement.md, From the party
menu): in a zone whose header has map type 3 and bit 14 it closes the bag and the field menu, takes one Escape Rope
(`Game::useRope`) and warps to Dig's escape tile on frame 289, the pad read again from frame 289 + 140
(`sim::kRopeFrames`, `kRopeArrivalFrames`), with none of Dig's cut-in. Elsewhere bank 213's entry 36 (the
professor's words, as the Bicycle's) shows in the bag; with someone along (flag 0x961) bank 7's entry 111. A or B
closes it without a sound.

Evidence, `confirmed` by `tools/harness/bag_use.py` (as Repel's): on Route 201 entry 36 from frame 8, nothing taken,
no sound but the pick's, nor on the closing A; with the RAM zone header's map type 3 and bit 14 the count drops on
frame 33, 0x603 plays on 107, the location becomes the escape location (411, 105, 876) on 289, and with left held from
10 frames after, the facing first changes on frame 430. Not run: someone along (with flag 0x961 set the field menu did
not open, so entry 111 is the explainer's reading, `likely`). The engine takes the Escape Rope on the A's frame (the
game after its bag closes, on 33).

The sequence, `confirmed` by `tools/harness/bag_use_rope.py` (the same cave case, every frame to 650): the bag fades
to black over frames 1-19, stays black, and the field fades back in over 92-102. 0x603 starts on 107. The player then
spins down, left, up, right: a turn every 10 frames from 108, every 6 from 148, every 2 from 172; from 190 the turns
come in tens (up, right, down and left 2 frames apart, left held 4), the last on 272, and up again on 287. The screen
fades to white over 262-272 (mean brightness 148, 168, 183, 203, 224, then all white), stays white through the warp on
289, and fades back in over 430-440, two frames a step, as the pad is read again. After the warp the player faces the
escape location's way (0, up, here). The engine plays the spin from `sim::kRopeSpin`, 0x603 on 107
(`sim::kRopeSoundFrame`), and the fades in six steps of two frames each way (`apps::useFade`; the steps' levels are
`likely`, from the brightness): the field to black on frames 9-19 (the game fades the bag, which the engine has closed
already), back on 92-102, to white on 262-272 and back after the rope ends.

### Naming a member

Command 187 (script-commands/100-199.md, Command 187) opens our naming screen ([intro.md](intro.md), Our screen) over
the field for a party member's nickname: ten letters, the prompt bank 422 entry 1 with the member's species' name, and
OK with nothing typed closing it (`NamingScreen::emptyKeeps`). `FieldMenus::naming()` is the screen while it is open,
and `takeName()` the name it closed with, once: `stepMenusInPlay` hands it to `Game::nameMember`, which writes it into
the member unless it is empty or only spaces, and answers the script. `play_test` names a member from a save and saves
it, and keeps a name with nothing typed. Letters typed on the PC's keyboard go to it (`FieldMenus::type`), as on the
opening's naming screen, while the keys that type are not the controls'.

The screen keeps 187's timing (script-commands/100-199.md, Command 187; `naming_screen.h`): black for 25 frames, then
lighter by a sixteenth every 2 frames; keys and typed letters only from kNamingKeysFrom (73) frames after it opens.
After OK the name goes to the script at once, and the screen stays over the field for kNamingClosing (68) frames while
it fades out: our prompt box (the game's top screen) first, then the rest (its bottom screen). `namedMemberPicture` adds
what the game shows beside the name, in our layout: the member's party icon (frame 0, as the party screen reads it) left
of the name's window and its gender sign right of it, in the party screen's blue or red. `field_menu_test` checks the
key timing, the closing frames, and that the icon, the sign and the fades are drawn; `menu_naming_fade.py` is the
harness's side. Ours, not measured: whether the game's icon moves, and where the game's screen comes from before
frame 25 (its display shows no picture; ours is black).

### The group name

Command 541's mode 4 (script-commands/500-599.md, Command 541), from a person in Jubilife City (script 9300, file 406),
opens the same naming screen for record 0's group name, starting with that name: seven letters, the prompt bank 422
entry 5, and bank 422 entry 7, the label, right of the name's window (`groupNamePicture`). OK with nothing
typed, only spaces, or the name as it started closes it and the script's variable keeps 1; another name goes to
`Game::nameGroup`, which answers the script by `script::groupNamed`. The game's kind, length, prompt, word and its
behaviour with nothing typed are the explainer's reading of the code (naming kind 5, `likely`); the harness showed
the prompt, the word and the two-person icon on the game's screen once (`group541.py`, in `.harness/scratch`). The icon
(sequence 54 of the naming graphics archive 159) is not drawn (O235). `field_menu_test` names a group and closes the
screen with nothing typed.

### Geonet

Command 517 (script-commands/500-599.md, Command 517) opens `GeonetScreen` (`field_menu_geonet.cpp`) over the field.
It follows the steps the harness walked (`tools/harness/menu_geonet_register.py`): the greeting (bank 356 entry 0),
then with no place saved entry 1 and the menu SEE LIST, REGISTER, EXIT (entries 10-12; B leaves); REGISTER asks
entry 2 on YES/NO, lists the countries (entry 3; bank 694's names in the order the ARM9 table at 0x020F6FB0 gives,
`readGeonetPlaces`), then a region list for the 18 countries that have one (entry 4), shows the place in a window
at the top and asks entry 5. YES writes the place into the script's `GeonetRecord` (save section 30, saves.md),
marked 3, and opens the globe; NO or B goes back to the menu, B on a region list to the countries. On the globe the
help line (entry 14) shows first and Confirm, Cancel or Menu (the DS's X) hide it; then Cancel leaves when a place is
saved (back to the menu when not), Menu shows the help again and Confirm toggles the zoom. With a place saved, 517
opens on the globe. Each text prints at the player's speed and its waits take a press.

Our one screen keeps the game's upper screen: the grid (members 5-7 of wifi_earth.narc), the windows at the game's
tiles (the place window at (2, 1), the menu at (19, 11), the lists at (3, 2) with seven rows, YES/NO at (25, 13)),
the message box, and on the globe the place line (entry 13, then the country and region). The globe the game shows
on its lower screen is not drawn (O242). `field_menu_test` registers the first country in play and checks the record
and the screen closing.

### The scratch cards

Command 738 (script-commands/700-799.md, Commands 738, 739 and 740), at the Battle Frontier, opens three scratch cards
over the field (`field_menu_scratch.cpp`). `ScratchScreen` holds the game's states with their times (40 frames of fade
in, 70 for the strip, 52 for a picked card, 128 for a win, 186 for a loss); `sim::scratch` makes the cards from the
field's generator and says what three spots win. As it closes, `Game::closeScratchCards` writes the prizes for 740 and
gives the generator back as the cards' draws left it.

The game takes only the pen. On our one screen the picture is twice as wide and high as a DS screen, the game's upper
screen over its lower one, and the mouse is the pen. The pad moves over the strip, the spots and the answers, its place
outlined; Confirm picks, and held it rubs the spot it is on; Cancel asks whether to give the card up.

`scratch_cards_test` checks the cards and the rule, `scratch_screen_test` the states with the pad and the pen, and
`field_menu_test` a card won in play. What is not as the game's is in O255.

### The contest record

Command 278 (script-commands/200-299.md, Commands 278 and 634), from the sign in the Contest Hall, shows the player's
link contest record over the field in one window until A or B (`field_menu_record.cpp`). The window is at tile (1, 3),
30 x 17, in the menus' frame; the texts are bank 208's in the message font and the message box's letter colours,
printed whole: the title with the player's name centred at x 120, entry 1 under it, the five categories' names
(entries 2-6) at x 8 from y 56, 16 apart, the four places' headings (entries 7-10) ending at x 112, 152, 192 and 232
on y 40, and each count (entry 11 + 4 x category + place, its buffer the number, at most 9999) ending at its column on
its category's row. The counts are save section 33's (saves.md), read from the save play started from. The explainer
read the layout from overlay 6's tables (`likely`); the screenshot `tools/harness/menu_contest_record.py` takes of 278
with counts 1-404 written to section 33 matches `contestRecordPicture` at 0 px inside the frame, compared by hand in
5-bit colour.
Nothing is written. `field_menu_test` opens and closes it in play and checks a count's cell.

### The Vista Lighthouse view

Command 634 (script-commands/200-299.md, Command 634), from the sign in zone 164, is no screen of its own: play makes
the game's trip to zone 172 and back on its frames (`apps::stepLighthouseView`). Both screens fade to black, flag
0x97C is set and the player warps to (847, 561); the view wipes in with sound 0x679; from frame 98 A or B is taken;
then the wipe out with the sound again, the flag cleared, the warp back to the tile the player left, facing up, a fade
in, and the close 104 frames after the key. The tile and whether the key was taken are in the saved state
(`script::LighthouseView`). The wipes are drawn as fades; the game's fixed camera and hidden player are not made, so
the view shows zone 172 around the player (O246). `play_served_test` runs the trip a frame at a time.

### The Spear Pillar scene

Command 763 (script-commands/700-799.md, Command 763), at Spear Pillar, covers the field with a scene of about 11,000
frames: three sub-scenes, bank 234's entries 14, 16 and 18-26, the cries of six species, and the LCRNG draws of three
sprites. The simulation runs it (`sim::stepLegend`, called by `apps::stepLegendScene` while the script's screen is
open), so play goes on frame by frame as in the game and the random numbers after it are the game's:

- `script::LegendRun` in the script state is all it keeps: the part of the timeline, the frames into it, the key that
  ended the message out, and the sprites. A saved state keeps it.
- The timeline is one table of parts, each some of the game's states: its frames, whether it waits for the message out,
  and what it does on which frame (prints, closes, cries, the sprites' changes). A message's end is seen at the first
  pass, every second frame, at least 2 frames after its last key.
- The messages print in the field's message box at the player's text speed; A or B turns a page. The words are the
  player's name, whatever the script's buffers hold.
- The sprites' ten targets are read from the ROM's overlay 100.

`legend_scene_test` checks the prints, the cries and every draw against two runs of the game with different keys, and
`play_test` the same in play.

The field darkens over 10 frames, and from frame 51 `apps::LegendDrawing` draws the 3D view in its place
(`src/apps/legend_drawing.*`), posing the models of demo_tengan_gra.narc a frame at a time (`assets::PosedModel`).
`apps::legendShot` (`src/apps/legend_shot.*`) says what stands where, each animation's frame, the camera and how white
or black the picture is, from the run and a clock of its own (`LegendClock`): the run keeps no time for what loops or
walks on through a message, and the picture's clock is not saved. `legendSounds` gives the sounds but the cries, with
their pans. The menus put the message box over the picture (`field_menu_legend.cpp`).

Of the DS's two screens the one with the 3D view is drawn: the top one in the first of the three sub-scenes, the bottom
one after. Not made (O245): the other screen's pictures (three small lights over a dark sky), the trail each picture
leaves on the next after the second message, and the pitches of sound 0x5C5. The layout is the explainer's reading,
`likely`, compared by eye with the game's pictures of `menu_legend_scene.py`.

## Signboard

Commands 54-57 ([game-scripts.md](../re/game-scripts.md), Signboards) build, open, close and remove a board in the
message box's place, the screen's tile rows 18-23 (`apps::boardPicture`). Its art is `graphic/field_board.narc`'s:
member 0's frame tiles, member 1's colours, 16 a style (the style's row is BG palette 9). The tilemap the game writes,
read in VRAM with a board open:

- the top row: frame tiles 0 and 1, then 2 to column 28, then 3, 4 and 5; the bottom row the same with 12-17;
- rows 19-22: 6 and 7 on the left, 9, 10 and 11 on the right;
- styles 0 and 1: the picture's 6 x 4 tiles in columns 2-7, tile 8 in column 8, and the text window, 20 x 4 tiles, in
  columns 9-28; the picture is member picture + 33 (style 0) or picture + 2 (style 1);
- style 2 and up: no picture, the text window 27 x 4 tiles from column 2;
- the window filled with the style's colour 15, the letters in its colours 1 (ink) and 2 (shadow).

`confirmed` by `menu_board.py` for styles 0 and 2 with picture 0: every pixel of the frame, the picture and the
fill outside the text window equals the game's (5,848 and 4,056 pixels, 0 differ), and the letters on the game's board
are the style's colours 1 and 2. The letters' font (font 1 in the game, `likely`; the engine draws them with the message
box's font 0) and the text's place in the window are not compared.

The board is built 48 pixels down, under the screen's edge, and slides up as it opens and down as it closes, 16 pixels
every second frame (`script::boardUnder`). `confirmed` by `field_sign_pictures.py`: after the open is asked for it
stands 32 pixels under on the first frame, 16 on the third and in place on the fifth; the same back, from the frame of
the ask on.

## In play

`apps::FieldMenus` gives `pt_play` the menus to draw over the field (`PlayDrawing::at`'s overlays, in the DS screen's
pixels, drawn after the message box, their clear pixels showing the field):

- while `ScriptState::choice` is set, the YES/NO menu with its cursor at (192, 96); the scripts move the cursor and
  take the answer from A, B, up and down;
- while `ScriptState::board` is set and a message is shown, the board with the message's page in the message box's
  place, and no message box, from 56's open until its close or removal;
- while `ScriptState::fade` is set and not at level 0, the fade's colour over all of it (Screen fades).

Each picture is made again only when what it shows changes. `field_menu_test` draws both over Route 201 on a software
device with PlayDrawing and finds every opaque pixel of each picture in its place (0 differ). Not seen in a window.

## Screen fades

Command 188 (script-commands/100-199.md, Command 188) leaves `ScriptState::fade`: in or out, black or white, the steps,
the step frames and the frames since 188. `apps::fadeLevel` gives the master brightness it shows on that frame, in
sixteenths toward the colour (`confirmed`: `tools/harness/menu_fade.py` reads 0x0400006C on each frame of six fades, out
then in, of 1, 3, 4, 5, 6 and 7 steps of 1 to 3 frames, black and white, and the rule gives every value of all twelve):

- each step is a share of 4096 / steps, rounded down; step k shows from frame 2 × step frames × k − 1 after 188's;
- a fade out shows (k × share) / 256 rounded down, and 16 at the last step; a fade in, (4096 − k × share) / 256 rounded
  down, and 0 at the last step. A fade in shows 16 on 188's own frame.

Seen in the runs: a level changes only on odd frames after 188's and holds for 2 × step frames; the levels between
the ends are those of the rule above, not 16 × k / steps rounded down or to nearest (6 steps give 2, 5, 7, 10, 13;
those would give 2, 5, 8, 10, 13 and 3, 5, 8, 11, 13). The explainer pointed at where the game steps the fade; the
rule here is from the runs alone.

The DS's master brightness moves each 5-bit colour c toward white by (31 − c) × level / 16, or toward black by
c × level / 16. Play draws it as the colour at alpha level / 16 over the whole DS screen, after the message box and
the menus, so a mix with the 8-bit colours that may differ from the DS's by one step of 31 (not compared). Nothing is
drawn at level 0, and the colour stays after a fade out until a fade in. `field_menu_test` checks the twelve measured
sequences and that a whole black fade over Route 201, the board and the YES/NO menu leaves every pixel black.

## Save

The field menu's SAVE runs common script 2005 (from where the explainer said to look; `likely` until the script's
commands are confirmed one by one, game-scripts.md). Its lines are bank 213's; it opens the info window, asks YES/NO,
writes the save with a clock in the message box, says the saved line with sound 0x61B, and closes the window. B
counts as NO.

The info window (`apps::saveInfoPicture`; `pt_menu --save-info`): a window 13 tiles wide and 8 rows high (10 with the
Pokédex row) at tile (1, 1), in the YES/NO menu's frame and colours. Row 0 is bank 534 entry 0, the place's name in
red: its colour command 1 picks the window's colours 3 and 4, and 255 (or 0) goes back to 1 and 2. The place's name is
bank 433's entry named by the byte at +0x12 of the zone's header (`apps::placesOfZones`). Then rows 16 pixels apart:
labels 1, 2, (3), 4 at x 0, and values 5, 6, (7), 8 ending at x 104, for the player's name (buffer 1), the badges
(buffer 2), the Pokédex (buffer 3) and the time, hours and minutes in 2 digits (buffers 4 and 5).

Evidence, `confirmed` by `tools/harness/menu_save.py` from `grass-jit.dst` (Route 201, no Pokédex, 0 badges, 0:13):
the engine's window and the game's top screen agree at 5 bits a colour, 0 of 8,812 pixels differing. The harness also
showed (screens and the sound hook, not kept): A on SAVE plays 0x5DC; the saving line with the clock lasts about 1,500
frames on that state; then 0x61B and the saved line; A goes back to the field with the menu closed. The Pokédex row
(it counts the species seen) is drawn but not compared: no state with a Pokédex was run.

In play, Save closes the menu (`FieldMenus::takeSave`) and `pt_play` starts the script with `Game::startScript`, its
reply 0 (game-scripts.md, The SAVE script). Play answers 300 with 1 when it started from no battery save and 3 when it
did. `FieldMenus` draws the info window while `ScriptState::saveInfo` is set: the place of the zone the player stands
in, the player's name, the badges, and the play time as the save play started from holds it. At 301's request
(`saveAsked`) `pt_play` writes `Game::saveBytes` to the `--save` file at once, beside it and then renamed over it, and
answers with `Game::saveFinished`; while `savingLook` is set, `PlayDrawing::wearSavingLook` draws the player in the saving
look, but for on the bike (looks.md, The player's looks); the written bytes are the next save's
base, so the halves alternate as the game's do. The game holds its loop for the write (about 1,250 frames on a first
save); play does not wait. Started with no `--save` file, the write fails and the script says its error line.
`play_test` runs the script through twice from a synthetic save, answering every question with A: each time the window
shows, the file is asked for and written to the other half, and the reply is 1.


## Money box

Command 114 opens it and 115 closes it ([script-commands/100-199.md](../re/script-commands/100-199.md), Commands 114,
115 and 116). `apps::moneyBoxPicture` draws the menu's window, 10 x 4 tiles and its frame, with bank 543's entry 18 on
the top line and the money after entry 19's letters, right-aligned in six digits' room, on the next. `FieldMenus` puts
it with its frame a tile up and left of `ScriptState::moneyBox`'s tile. It reads the money as 114 opens the box and at
each 116, so a purchase shows only after the script's 116, as in the game. Not compared with the game's picture yet.

## Floor box

Command 285 opens it in the lifts' scripts ([script-commands/200-299.md](../re/script-commands/200-299.md), Command
285). By the explainer's reading (`likely`) the box is a window of 11 x 4 tiles at 285's tile, with its frame. Bank
361's entry 15 sits at the window's (0, 0), and the template's word 0, buffer 0, at (32, 16), printed once as the box
opens. A task closes it in the first frame its variable reads 0xFFFF.

`confirmed` by `tools/harness/field_floor_box.py`, in the TV station's lift:
- The variable reads 0xEEEE as 285's frame ends, whatever it held before; the script later sets it to 0xFFFF.
- The box's window goes in the frame the variable first reads 0xFFFF, whether the script or the harness writes it.
- `pt_menu --floor-box 116` (bank 361's entry 116, the floor 839 names there) matches the game's box 60 frames after
  285, every one of its 4,396 pixels at 5 bits a colour, placed a tile up and left of the box's tile (20, 1).

`apps::floorBoxPicture` draws it in the menu's window. `FieldMenus` takes buffer 0 as `ScriptState::floorBox`
appears and puts the box a tile up and left of its tile. Play closes the box in the step its variable reads
`kFloorBoxClosed`.

## Not done

Eggs' and forms' icons, the status sprites, and SUMMARY and MAIL of a member's menu are not done (O49). A fade
is not drawn over the battle or the party screen, and a script stopped by an error after a fade out leaves the screen
at the colour (O52).
