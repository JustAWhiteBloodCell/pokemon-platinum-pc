# The records screens

Script command 437 opens a records corner (script-commands/400-499.md, Command 437): a menu of records over the field and a page
for each, with the message box below. The script waits until the menu closes. Commands 712 (a Battle Frontier record)
and 473 (the Battle Tower's) open screens of their own; play does not draw them yet (O140, O142). This page says what
the game does, as the harness and the explainer showed it, and what the engine does: `src/apps/records_screen.*`
(`apps::stepRecords`, `apps::recordsPicture`, `apps::RecordsPlay`) and `src/apps/records_screen_tower.*`
(`apps::towerPicture`, `apps::TowerRecordPlay`) and `src/apps/records_screen_frontier.*` (`apps::frontierPicture`,
`apps::frontierShown`, `apps::FrontierRecordPlay`), tested by `tests/records_screen_test.cpp`.

How the runs open it: `tools/harness/records_shots.py` rewrites the test-bed script of `script_commands.py`'s house
state to the command and a cry, as `script_records_screen.py` does, and writes both screens after it opens and after
each key (pictures in `.harness/work`, not in the repository). Where to look (the windows, the tables, the text, the
cursor's place and where the values come from) came from the explainer, `likely` from its reading; what is
`confirmed` below was compared with those pictures.

## The menu

The operand V picks the menu by V modulo 3 (ARM9 0x020E5CD0): 6 records from record 0 (the Battle Tower's battles and
the average streak), 4 from record 6 (Pokémon defeated, caught, eggs, fished) and 3 from record 10 (contests), then
the way out. What V divided by 3 picks is the saved board's half (`guess`; not used).

- Text: bank 532 of msgdata/pl_msg.narc. Records 0-12 are entries 0-12, the way out 13, the question the message box
  asks 22, and each record's description 23 + the record.
- The window is the YES/NO menu's (`apps::readMenuArt`): 24 tiles wide at tile (4, 1), two rows a line; the letters
  8 pixels in, lines 16 apart.
- The cursor is graphic/ranking.narc's cell 0 (cells member 2, tiles 1, colours 0), a red bar centred at x 126 and 16
  pixels below its line's top. Up and down move it and stop at the ends (the explainer's reading is that the list
  does not wrap: `guess`, not pressed past an end in the runs).
- Each move, A and B play sound 0x5DC (`apps::kRecordsSound`). B, or A on the way out, closes the screen and the
  script goes on; A on a record opens its page. The message box keeps the question while the menu shows.

`confirmed`: `pt_menu --records V,CURSOR` drawn next to the game's pictures of V 0 (cursor on 0) and V 2 (cursor on 1):
the windows, letters and cursor fall on the same pixels, the colours the same but for how 5 bits widen to 8.

## A record's page

- The window: 24 x 12 tiles at tile (4, 1). The message box shows the record's description.
- Up to six lines, 16 pixels apart: entry 14 (the rank in buffer 0, the name in buffer 1) at x 8, and the value in the
  record's format, ending at x 184: entry 15 for the Tower's records, 16 for the average, 19 and 18 for
  the Pokémon records, 21, 20 (a percentage) and 17 for the contests (ARM9 0x020F0254, with each record's cap).
- Below, the delete hint: ranking.narc's cell 2 (the Select button's bar) centred at (74, 120) and entry 36 (its
  words) at tile (8, 14), in the menu's letter colours.
- A or B goes back to the menu, with 0x5DC.

`confirmed` the same way for the pages of records 0 and 6 with the player's own line, values 0.

## Values

The player's own line is built from the save as the page opens (the explainer's reading, `likely`), each value capped
by its format's cap:
- records 0-4: the Battle Frontier's u16s 0, 2, 4, 6 and 8 (save section 23, block 0 + 0x68E0, which the save reads as
  `formats::Save::starValues`);
- 5: game record 0x1D over record 0xF (0 when 0xF is 0), capped at 7;
- 6-9: records 0x29, 9, 0xB and 0xA;
- 10: records 0x5C + 0x5D; 11: that over 0x5A + 0x5B, as a percentage (0 with no contests); 12: record 0x5E.

`apps::ownRecord` gives them, from `Game::frontier()` and the script state's records. The pictures above show 0 for a
new game's save; no other value has been compared with the game.

## The Battle Tower's record

`473 A B` with A 0 shows two battle rooms' streaks: B 0 the single and double rooms, B 1 the multi and link rooms.
A or B closes it with sound 0x5DC and the script goes on; other keys do nothing. Play draws it in place of the field
(`apps::TowerRecordPlay`).

- The picture: graphic/btower.narc's screen 6 (tiles 5, colours 4) on the backdrop, colour 0 of the colours; the
  same screen for both values of B.
- Text: bank 22. The title is entry B (0 the single and double rooms', 1 the multi rooms'), centred on x 128 at y 16,
  in graphic/pl_font.narc member 6's colours 15 and 2. Each room's two-line name (single 3, double 6, multi 4, link 7)
  at x 8, the last streak's label (9) and the best's (11) at x 84, and the streak (13, its number in buffer 0) at x
  152 with the number ending at x 240. The rooms' first lines are at y 72 and 139, the best's line 24 below the
  last's. The letters take colours 2p + 1 and 2p + 2 of btower's colour row 1 for each colour command p in the entry.
- The numbers: room i's (single 0, double 1, multi 2, link 3) best streak is the frontier's u16 2i and its last
  2i + 1 (`apps::towerStreaks`; the explainer's reading, `likely`).

`confirmed`: `pt_menu --tower B` for B 0 and 1 falls on the game's pictures to the last pixel (colours compared at 5
bits), with every streak 0. Not compared: other numbers, and entry 10 in place of 9 for the last streak, which the
game shows while a challenge is under way (`guess`, not played).

A 1 shows a list of leaders from the save, with a cursor and two pages; play closes it at once (O142).

## The Battle Frontier's record

`712 A B C` shows one page: A the rules (0 single, 1 double, 2 multi, 3 multi with both kinds of partner), B the
facility (1 the Tower, 2 and 3 the Factory, 4 the Castle, 5 the Hall, any other the Arcade), C the Hall's species.
A or B closes it with sound 0x5DC (`apps::FrontierRecordPlay`). With A 3, only the Tower's page opens; at the other
facilities the game shows nothing in the runs, and play closes 712 at once (O140).

- The picture: resource/eng/frontier_graphic/frontier_bg.narc's screen 0x7B (tiles 0x7C, colours 0xAA) on the
  backdrop; the same for every page. The letters are in graphic/pl_font.narc member 6's colours 1 and 2.
- Text: bank 16. The title: the facility's name (21 + the facility, Tower first, Arcade last) at x 24 and the rules'
  (26-28, A 3 as A 2) ending at x 232, both at y 16. Rows are 24 apart from y 56 (16 within a pair): the last
  streak's label (29) and the best's (31) at x 16, the words (38) at x 84 and the number (40, buffer 0) ending at
  x 172.
- The Tower: one pair for rules A, or for A 2 and 3 two pairs headed by entries 32 and 33, the first for rules A and
  the second for rules 3.
- The Factory: headed by entry 36 ending at x 240, two parts (Level 50, entry 34, and Open Level, 35, 64 apart), each
  pair with a second number (40) ending at x 240. B 2 and 3 show the same page.
- The Castle: headed by entry 37 ending at x 240, a pair from y 80, each with a second number in entry 41 ending at
  x 240.
- The Hall: entry 39 with C's species name (bank 412) at y 56, then a pair from y 80.
- The Arcade: a pair with the words of entry 43 at x 74 and the number ending at x 181, from y 56 for B 0 and 7 and
  from y 64 for B 6.

The numbers, by record id of section 23 (saves.md; `apps::frontierShown`), last then best:
- Tower: 2r + 1 and 2r for rules r;
- Factory: from 0x0A + 8A + 4 × the level: + 1 and + 3 (streak, trades) on the last row, + 0 and + 2 on the best;
- Castle: from 0x46 + 8A: + 1 and + 2 (streak, points) on the last row, + 0 and + 4 on the best;
- Hall: from 0x23 + 12A: the last streak, shown only if the record after it holds C; the best streak of C's species
  is in another save block, not read: play shows 0 (O140);
- Arcade: from 0x5E + 2A: + 1 on the last row, + 0 on the best.

`confirmed`: `tools/harness/records_frontier_values.py` sets every record id below 0x64 to 1000 + the id (and 0x24 to
C) and takes 12 pages: the Tower for A 0, 2 and 3, the Factory for A 0, 1 and 2, the Castle for A 0 and 1, the Hall
for A 0 and 2, and the Arcade for A 0 with B 6 and A 1 with B 0. `pt_menu --frontier A,B --values 1` falls on each to
the last pixel (colours at 5 bits), and on the pictures with every record 0 for A 0 with B 0-7, A 1 with B 0-6, A 2
with B 1-6 and A 3 with B 1. Where to look came from the explainer (`likely`); the ids and the layout are what the
runs show. Not played: entry 30 in place of 29 as the last streak's label while a challenge is under way (the
explainer's reading: a bit of section 23 + 0x1618 by rules and level for the Factory, + 0x1620 for the Castle and +
0x1624 for the Arcade, `likely`), and A 3's records of 0x70 and above.

## Not done (O138)

- The saved board (save section 28: per record 6 lines of a name and a value) is not read, so a page shows the
  player's line alone, ranked 1; the game merges and sorts them, equal values sharing a rank.
- Deleting with Select (the game's states 6-9: pick a line, YES/NO, sound 0x5F2) is not played: the PC controls have
  no Select.
- The screen opens and closes at once, without the game's frames between the 437 and the menu, or between B and
  the script going on (6 frames after the sound).
