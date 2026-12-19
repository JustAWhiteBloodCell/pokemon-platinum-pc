# The PC's boxes

What the game keeps in the boxes and what its box app (command 171, overlay 19) allows. The boxes' save layout is in
[saves.md](saves.md#boxes); this page adds the app's rules. How our code makes them:
[design/boxes.md](../design/boxes.md).

Evidence: the explainer's reading of the game's code (2026-12-14 and 2026-12-18), `likely`, unless a row says
otherwise. `tools/harness/box_deposit.py` confirms a deposit, the last member's refusal, a withdrawal and the full
party's refusal in the game; the other checks to run are at the end.

## Command 171

| What | Value | Confidence |
|---|---|---|
| Operand | One byte, the app's mode, kept at the app's context + 0x48. The PC's script passes 0-4 from its list: 0 deposit, 1 withdraw, 2 move Pokémon, 3 move items, 4 compare | `confirmed` for each by `box_deposit.py`, `box_move.py`, `box_items.py` and `box_compare.py` (each opens as below) |
| The wait | The script holds until the app has closed | `likely` |
| Written back | Nothing to a script variable. When the app reports that something moved, game record 11 counts one more (`guess`: what the result means) | `likely` |
| After | The PC's script runs 161 (the field starts again) and 779 | `likely` |

## The box block

Block 1 of the save, as [saves.md](saves.md#boxes) lays it out. The 18 boxes of 30 slots of 0x88 bytes follow each
other with no gap (30 × 0x88 = 0xFF0), and the names start where the last box ends, at 0x11EE4.

| Field | Rule | Confidence |
|---|---|---|
| Current box | The PC opens on it. A store into "any box" tries it first, then each next box, wrapping after the last; that store does not change it | `likely`; the catch's store, which does change it, is `confirmed` in [saves.md](saves.md#boxes) |
| Wallpaper | Values 16-23 are kept as 24-31 | `likely` |
| A new game | Every slot empty, box i's wallpaper i mod 16, current box 0 | `confirmed` for a new game in [saves.md](saves.md#boxes) |

## Into a box

A Pokémon put into a box:

- gets every move's PP back to its most (the PP field set from the field after it, which is a `guess` to be the most);
- if it is Shaymin (492), goes in as its Land Forme (form 0), its stats worked out again;
- keeps no HP or status, as the box form has neither; withdrawn, it has full HP and no status (`guess`).

## The app

What the app shows and how it is played (the explainer's reading, `likely`, but where marked):

- Its graphics are in `graphic/box.narc` (145 members: the screen's pieces, then 33 wallpapers of three members each
  from 0x1D), the Pokémon icons in `poketool/icongra/pl_poke_icon.narc`, held items' icons in
  `itemtool/itemdata/item_icon.narc`, the message window in `graphic/pl_winframe.narc`. Its text is message bank 19
  (46 messages) and bank 18 (80 labels).
- The box is 6 columns by 5 rows of 24 × 24 cells, the first icon's centre at (112, 40). The party panel has two
  columns: from slot 0, Right goes to slot 1 and Down to slot 2 (`confirmed` by `box_deposit.py`).
- The cursor opens on party slot 0 in mode 0 and on box slot 0 in mode 1 (`confirmed`), on the compare panel in mode 4,
  else in the box.
- A on a Pokémon shows a menu by mode, with message 0 and the species' name (the explainer's correction, `likely`:
  not message 7, as first read): deposit STORE, SUMMARY, MARK, RELEASE, CANCEL; withdraw
  WITHDRAW, SUMMARY, MARK, RELEASE, CANCEL; move MOVE (or PLACE, SHIFT when holding one), SUMMARY, ITEM (not for an
  egg), WITHDRAW or STORE, MARK, RELEASE, CANCEL. STORE asks the box (message 19, a chooser starting at the current
  box). The first entry is the first in the menu (`confirmed` for STORE and WITHDRAW).
- B asks "Continue Box operations?" (bank 19 message 12, read from the bank) with Yes and No; No closes the app
  (`confirmed`).
- The store and the withdrawal write the box block at once, not when the app closes (`confirmed`: box 1 slot 0
  holds the Pokémon on the frame after the store's A).

### Move

Mode 2 (`confirmed` by `tools/harness/box_move.py`, from box_deposit.py's start with `171 2`): the app opens on box 1
slot 0. Down from the last row goes to two buttons under the box, PARTY POKéMON and then (Right) CLOSE; their words
are pictures, not bank 18's. A on PARTY POKéMON opens the party panel, with EXIT under it (three Downs from member
0); A on EXIT goes back to the box's slot 0. A on a Pokémon and A on MOVE take it up: a party member leaves the
party at once (its count goes from 2 to 1) and the context's hold byte (+ 0x13) goes from 1 to 2. A on an empty slot
then opens the menu with PLACE first, and A on PLACE puts it there and the hold byte goes back to 1. Not run: SHIFT
on a full slot (a `guess`: the two change places and the other is held), B while holding, CLOSE (a `guess`: it asks
message 12, as B does), and the refusals when taking up the party's last able member or one holding Mail (a
`guess`: messages 6 and 30, as the deposit's).

### Move items

Mode 3 (`confirmed` by `tools/harness/box_items.py`, from box_deposit.py's start with Turtwig given holding a Potion
and `171 3`, the item in hand read at the app's context + 0x112): the app opens on the box, with move's buttons;
PARTY POKéMON, A on Turtwig and A on the first entry (TAKE) put the Potion in the hand and change Turtwig's party
entry at once; EXIT and B ask to put it away, and A (Yes) adds it to the Bag (one Potion became two) and empties the
hand; the hand set to the Griseous Orb, GIVE to Turtwig is refused, the hand and the entry unchanged.

The rest is the explainer's reading (`likely`):
- A on a Pokémon shows message 25 with the item in hand, else the one held, or 28 with neither, then the item menu
  (bank 18 labels: GIVE 70, TAKE 71, INFO 72, SWITCH 73, BAG 74, CANCEL 75). With an item in hand: SWITCH if it holds
  one, else GIVE; then BAG and INFO. With none: TAKE, BAG and INFO if it holds one, else GIVE; then CANCEL. An egg
  shows message 34 and no menu.
- TAKE refuses Mail (24). GIVE and SWITCH refuse the Griseous Orb (112) on a species other than Giratina (487) with
  message 45. SWITCH also refuses Mail held (24). GIVE with nothing in hand opens the Bag (pockets 0-4, 6 and 7);
  the item picked leaves the Bag and is given, message 16.
- BAG puts away the item in hand, else the held one: Mail is refused (24); message 26 asks Yes/No; Yes adds it to the
  Bag, message 27, or message 14 when the pocket takes no more and nothing changes. B or CLOSE with an item in hand
  runs the same, before message 11 or 12.
- Every change is written at once; the item in hand is only in the app's context. Giving or taking sets Giratina's
  form by the Griseous Orb and Arceus' by its plate.

### Compare

Mode 4 (`confirmed` by `tools/harness/box_compare.py`, from box_deposit.py's start with `171 4`, 60 frames after each
key; the context's area (+ 0xC), side (+ 0xA4) and the two records' species (+ 0xAC + 0x30 × side + 4) read): the app
opens on area 2 with both records empty, and Up reaches PARTY POKéMON (area 3); A opens the party,
and side 0's record takes member 0 at once; A, A (the menu's first entry) turn the side to 1, whose record takes
member 0; Right to member 1 refills side 1, side 0 kept; A, A turn the side back to 0, which takes member 1. So the
side the context names follows the cursor, and SET turns it. Area 2 is the box's title (the explainer, `likely`): A
there opens its menu (JUMP, WALLPAPER, NAME, CANCEL, message 7), which takes the keys, so the area, side and page
stayed as A was pressed there in the harness; L, R, Left and Right on it change the box.

The rest is the explainer's reading (`likely`): the menu is SET ON LEFT (label 76) while the side is 0, else SET ON
RIGHT (77), then WITHDRAW or STORE, MARK and CANCEL. A record holds the species, egg flag, level, the six stats, five
fields (a `guess`: the contest conditions), the four moves, the name and the nature's name (bank 202, by personality
mod 25). The panel has three pages
(+ 0xA5): labels 35-42 with each side's nature, level and stats; a graph (a `guess`: the conditions); label 43 and
each side's moves. An egg's side shows message 44. The panel's three buttons are touched (a `guess`): the left and
right sides and the page. Nothing is written but by MARK, WITHDRAW and STORE.

### The title

`confirmed` by `tools/harness/box_title.py` (from box_compare.py's start, which opens on the title; the box shown,
context + 0x40, and block 1's current box read after each key): R on the title shows box 1 and makes it the current
box; A, A (the title's menu, then JUMP) opens a chooser, where Right twice and A show box 3 and make it current; in it
Left four times and B keep box 3; L shows box 2, current. So the current box follows the box shown, and JUMP sets it.

The rest is the explainer's reading (`likely`, 2026-12-19). The title's menu is JUMP, WALLPAPER, NAME and CANCEL
(bank 18 labels 24-27), with message 7; B or CANCEL closes it. JUMP's chooser shows one box at a time with message 8:
Left or L one box down (0 wraps to 17), Right or R one up, A keeps the box, B gives none; the box already shown only
closes it. The setter of the current box is also called by the L and R scroll elsewhere in the app, so the current box
always follows the box shown. WALLPAPER lists themes (labels 28-33): SCENERY 1-3 and ETCETERA always, FRIENDS 1 with
at least one bit of block 1 + 0x121C6 set, FRIENDS 2 with more than four; each theme four wallpapers (labels 34 on),
a FRIENDS list the set bits in order, so it can be shorter. A choice writes the current box's wallpaper at block 1 +
0x121B4 + box (16-23 kept as 24-31). NAME runs the naming screen (kind 2, at most 8 characters) from the box's name
and writes the result to block 1 + 0x11EE4 + box × 0x28; an empty or unchanged name leaves the old one. None counts a
game record or refuses; each change marks the save to be written, but does not save.

## The rules

The app's messages are its own numbers, not message ids.

| Action | Refused when, in this order | Message |
|---|---|---|
| Deposit | The party's last able member: fewer than two members that are not eggs and have HP, and the one taken has HP (an egg or a fainted one goes) | 6, "That's your last Pokémon!" (`confirmed` for a lone member by `box_deposit.py`; the egg and fainted cases `likely`) |
| | It holds Mail (an item in the game's Mail list) | 0x1E |
| | The box chosen is full; nothing moves | 0xD |
| Withdraw | Six in the party | 5 (`confirmed` by `box_deposit.py`: both stay) |
| Release | An egg | 0x1F |
| | It holds Mail | 0x1E |
| | A party field (+0xA2) is not 0; what that field is was not read (`guess`) | 0x1D |
| | In the party and its last able member | 6 |
| | It knows Surf (57), Rock Climb (431) or Waterfall (127) and no other Pokémon in the party or the boxes does (`guess`: the search's outcome was not read) | — |

No rule refuses depositing or withdrawing an egg; eggs only do not count as able. Moving a Pokémon between slots has
no rule beyond the party's last able member when it leaves the party.

## Checks to run

- A deposit with one able member and an egg: refused (6). The able one fainted, with two others able: allowed.
- Mail held: deposit refused (0x1E); another item: allowed.
- A full current box: deposit refused (0xD); another box: allowed.
- Box a Pokémon with spent PP: the slot's PP is the most. Box a Sky Forme Shaymin: form 0.
- Release the only Pokémon knowing Surf: refused; teach Surf to another: allowed.
