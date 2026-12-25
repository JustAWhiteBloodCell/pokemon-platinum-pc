# The PC's boxes

What the game keeps in the boxes and what its box app (command 171, overlay 19) allows. The page does not name the
ROM revision; the runs start from `box_deposit.py`'s start, the house state of `script_commands.py`, and use the
interpreter (`jit=False`).

The boxes' save layout is in [saves.md](saves.md#boxes); this page adds the app's rules. How our code makes them:
[design/boxes.md](../design/boxes.md).

Evidence: the explainer's reading of the game's code (2026-12-14 and 2026-12-18), `likely`, unless a row says
otherwise. The other checks to run are in [Checks to run](#checks-to-run).

## Runs

| Tool | Start | Reads | Confirms |
|---|---|---|---|
| `tools/harness/box_deposit.py` | its start, above | | a deposit, the last member's refusal, a withdrawal and the full party's refusal |
| `tools/harness/box_move.py` | box_deposit.py's start, then `171 2` | | [Move](#move) |
| `tools/harness/box_items.py` | box_deposit.py's start, Turtwig given holding a Potion, then `171 3` | the item in hand at the app's context + 0x112 | [Move items](#move-items) |
| `tools/harness/box_compare.py` | box_deposit.py's start, then `171 4`; 60 frames after each key | the context's area (+ 0xC), side (+ 0xA4) and the two records' species (+ 0xAC + 0x30 × side + 4) | [Compare](#compare) |
| `tools/harness/box_title.py` | box_compare.py's start, which opens on the title | after each key: the box shown (context + 0x40) and block 1's current box | [The title](#the-title) |

## Command 171

| What | Value | Confidence |
|---|---|---|
| Operand | One byte, the app's mode, kept at the app's context + 0x48 | `confirmed`, with the modes below (the old row's scope) |
| The wait | The script holds until the app has closed | `likely` |
| Written back | Nothing to a script variable | `likely` |
| Game record 11 | Counts one more when the app reports that something moved | `likely`; what the result means is a `guess` |
| After | The PC's script runs 161 (the field starts again) and 779 | `likely` |

The PC's script passes 0-4 from its list. Each mode opens as its section says: `confirmed` by the tool named.

| Mode | App | Tool |
|---|---|---|
| 0 | deposit | `box_deposit.py` |
| 1 | withdraw | `box_deposit.py` |
| 2 | move Pokémon ([Move](#move)) | `box_move.py` |
| 3 | move items ([Move items](#move-items)) | `box_items.py` |
| 4 | compare ([Compare](#compare)) | `box_compare.py` |

## The box block

Block 1 of the save, as [saves.md](saves.md#boxes) lays it out. The 18 boxes of 30 slots of 0x88 bytes follow each
other with no gap; the names start where the last box ends, at 0x11EE4.

    box size = 30 × 0x88 = 0xFF0

| Field | Rule | Confidence |
|---|---|---|
| Current box | The PC opens on it | `likely` |
| Current box | A store into "any box" tries it first, then each next box, wrapping after the last; that store does not change it | `likely` |
| Current box | The catch's store does change it | `confirmed` in [saves.md](saves.md#boxes) |
| Wallpaper | Values 16-23 are kept as 24-31 | `likely` |
| A new game | Every slot empty, box i's wallpaper i mod 16, current box 0 | `confirmed` for a new game in [saves.md](saves.md#boxes) |

## Into a box

What happens to a Pokémon put into a box:

| Rule | Confidence |
|---|---|
| Every move's PP goes back to its most: the PP field is set from the field after it | `likely`; that field being the most is a `guess` |
| Shaymin (492) goes in as its Land Forme (form 0), its stats worked out again | `likely` |
| It keeps no HP or status, as the box form has neither; withdrawn, it has full HP and no status | `guess` |

## The app

What the app shows and how it is played. The explainer's reading, `likely`, but where a row is marked.

| What | Value | Confidence |
|---|---|---|
| Screen graphics | `graphic/box.narc`, 145 members: the screen's pieces, then 33 wallpapers of three members each from 0x1D | `likely` |
| Pokémon icons | `poketool/icongra/pl_poke_icon.narc` | `likely` |
| Held items' icons | `itemtool/itemdata/item_icon.narc` | `likely` |
| Message window | `graphic/pl_winframe.narc` | `likely` |
| Text | message bank 19 (46 messages) and bank 18 (80 labels) | `likely` |
| Box grid | 6 columns by 5 rows of 24 × 24 cells; the first icon's centre at (112, 40) | `likely` |
| Party panel | Two columns: from slot 0, Right goes to slot 1 and Down to slot 2 | `confirmed` by `box_deposit.py` |
| Cursor at open, mode 0 | party slot 0 | `confirmed` |
| Cursor at open, mode 1 | box slot 0 | `confirmed` |
| Cursor at open, mode 4 | the compare panel | `likely` |
| Cursor at open, other modes | in the box | `likely` |

### A on a Pokémon

A on a Pokémon shows a menu by mode, with message 0 and the species' name (`likely`; the explainer's correction: not
message 7, as first read). The first entry is the first in the menu (`confirmed` for STORE and WITHDRAW).

| Mode | Menu |
|---|---|
| deposit | STORE, SUMMARY, MARK, RELEASE, CANCEL |
| withdraw | WITHDRAW, SUMMARY, MARK, RELEASE, CANCEL |
| move | MOVE (or PLACE, SHIFT when holding one), SUMMARY, ITEM (not for an egg), WITHDRAW or STORE, MARK, RELEASE, CANCEL |

STORE asks the box: message 19, a chooser starting at the current box (`likely`).

### Closing and writing

| What | Rule | Confidence |
|---|---|---|
| B | Asks its question (bank 19 message 12, read from the bank) with Yes and No; No closes the app | `confirmed` |
| Store and withdrawal | Write the box block at once, not when the app closes | `confirmed`: box 1 slot 0 holds the Pokémon on the frame after the store's A |

### Move

Mode 2. `confirmed` by `tools/harness/box_move.py`, in these steps:

1. The app opens on box 1 slot 0.
2. Down from the last row goes to two buttons under the box: PARTY POKéMON, then (Right) CLOSE. Their words are
   pictures, not bank 18's.
3. A on PARTY POKéMON opens the party panel, with EXIT under it (three Downs from member 0). A on EXIT goes back to
   the box's slot 0.
4. A on a Pokémon and A on MOVE take it up: a party member leaves the party at once (its count goes from 2 to 1), and
   the context's hold byte (+ 0x13) goes from 1 to 2.
5. A on an empty slot then opens the menu with PLACE first. A on PLACE puts it there, and the hold byte goes back to 1.

Not run:

| Case | Expected | Confidence |
|---|---|---|
| SHIFT on a full slot | the two change places and the other is held | `guess` |
| B while holding | | not run |
| CLOSE | asks message 12, as B does | `guess` |
| Taking up the party's last able member | refused, message 6, as the deposit's | `guess` |
| Taking up one holding Mail | refused, message 30, as the deposit's | `guess` |

### Move items

Mode 3. `confirmed` by `tools/harness/box_items.py` (Turtwig holds a Potion), in these steps:

1. The app opens on the box, with move's buttons.
2. PARTY POKéMON, A on Turtwig and A on the first entry (TAKE) put the Potion in the hand and change Turtwig's party
   entry at once.
3. EXIT and B ask to put it away. A (Yes) adds it to the Bag (one Potion became two) and empties the hand.
4. With the hand set to the Griseous Orb, GIVE to Turtwig is refused; the hand and the entry are unchanged.

The rest is the explainer's reading (`likely`).

A on a Pokémon shows a message, then the item menu. An egg shows message 34 and no menu.

| Item in hand | Held item | Message | Menu |
|---|---|---|---|
| yes | any | 25, with the item in hand | SWITCH if it holds one, else GIVE; then BAG and INFO |
| no | yes | 25, with the one held | TAKE, BAG and INFO if it holds one, else GIVE; then CANCEL |
| no | no | 28 | |

The menu's labels in bank 18:

| Entry | Label |
|---|---|
| GIVE | 70 |
| TAKE | 71 |
| INFO | 72 |
| SWITCH | 73 |
| BAG | 74 |
| CANCEL | 75 |

| Entry | Rule | Message |
|---|---|---|
| TAKE | Refuses Mail | 24 |
| GIVE, SWITCH | Refuse the Griseous Orb (112) on a species other than Giratina (487) | 45 |
| SWITCH | Also refuses Mail held | 24 |
| GIVE, nothing in hand | Opens the Bag (pockets 0-4, 6 and 7); the item picked leaves the Bag and is given | 16 |
| BAG | Puts away the item in hand, else the held one; Mail is refused | 24 |
| BAG | Asks Yes/No | 26 |
| BAG, Yes | Adds it to the Bag | 27 |
| BAG, Yes | The pocket takes no more: nothing changes | 14 |
| B or CLOSE, item in hand | Runs BAG's steps, before message 11 or 12 | |

- Every change is written at once; the item in hand is only in the app's context.
- Giving or taking sets Giratina's form by the Griseous Orb and Arceus' by its plate.

### Compare

Mode 4. `confirmed` by `tools/harness/box_compare.py`, in these steps:

1. The app opens on area 2 with both records empty. Up reaches PARTY POKéMON (area 3).
2. A opens the party, and side 0's record takes member 0 at once.
3. A, A (the menu's first entry) turn the side to 1, whose record takes member 0.
4. Right to member 1 refills side 1; side 0 is kept.
5. A, A turn the side back to 0, which takes member 1.

So the side the context names follows the cursor, and SET turns it.

Area 2 is the box's title (the explainer, `likely`). A there opens its menu (JUMP, WALLPAPER, NAME, CANCEL, message
7), which takes the keys, so in the harness the area, side and page stayed as they were when A was pressed there. L,
R, Left and Right on it change the box.

The rest is the explainer's reading (`likely`).

| What | Value |
|---|---|
| Menu, side 0 | SET ON LEFT (label 76), then WITHDRAW or STORE, MARK and CANCEL |
| Menu, side 1 | SET ON RIGHT (77), then WITHDRAW or STORE, MARK and CANCEL |
| A record | the species, egg flag, level, the six stats, five fields (`guess`: the contest conditions), the four moves, the name and the nature's name |
| Nature's name | bank 202, by personality mod 25 |
| An egg's side | message 44 |
| Writes | nothing but by MARK, WITHDRAW and STORE |

The panel has three pages (+ 0xA5):

| Page | Shows |
|---|---|
| 1 | labels 35-42 with each side's nature, level and stats |
| 2 | a graph (`guess`: the conditions) |
| 3 | label 43 and each side's moves |

The panel's three buttons are touched (`guess`): the left and right sides and the page.

### The title

`confirmed` by `tools/harness/box_title.py`, in these steps:

1. R on the title shows box 1 and makes it the current box.
2. A, A (the title's menu, then JUMP) opens a chooser. Right twice and A show box 3 and make it current.
3. In the chooser, Left four times and B keep box 3.
4. L shows box 2, current.

So the current box follows the box shown, and JUMP sets it.

The rest is the explainer's reading (`likely`, 2026-12-19).

| What | Rule |
|---|---|
| The title's menu | JUMP, WALLPAPER, NAME and CANCEL (bank 18 labels 24-27), with message 7; B or CANCEL closes it |
| JUMP's chooser | Shows one box at a time with message 8 |
| JUMP, Left or L | one box down (0 wraps to 17) |
| JUMP, Right or R | one box up |
| JUMP, A | keeps the box |
| JUMP, the box already shown | only closes it |
| JUMP, B | gives none |
| The current box | Its setter is also called by the L and R scroll elsewhere in the app, so it always follows the box shown |
| WALLPAPER | Lists themes (labels 28-33); each theme four wallpapers (labels 34 on) |
| WALLPAPER, a choice | Writes the current box's wallpaper at block 1 + 0x121B4 + box (16-23 kept as 24-31) |
| NAME | Runs the naming screen (kind 2, at most 8 characters) from the box's name |
| NAME, result | Written to block 1 + 0x11EE4 + box × 0x28; an empty or unchanged name leaves the old one |
| All three | None counts a game record or refuses; each change marks the save to be written, but does not save |

Themes, by the bits of block 1 + 0x121C6:

| Theme | Listed |
|---|---|
| SCENERY 1-3, ETCETERA | always |
| FRIENDS 1 | at least one bit set |
| FRIENDS 2 | more than four bits set |

A FRIENDS list has the set bits in order, so it can be shorter than four.

## The rules

The app's messages are its own numbers, not message ids. Each action's refusals are checked in the order listed.

### Deposit

| Refused when | Message | Confidence |
|---|---|---|
| The party's last able member: fewer than two members that are not eggs and have HP, and the one taken has HP (an egg or a fainted one goes) | 6 | `confirmed` for a lone member by `box_deposit.py`; the egg and fainted cases `likely` |
| It holds Mail (an item in the game's Mail list) | 0x1E | `likely` |
| The box chosen is full; nothing moves | 0xD | `likely` |

### Withdraw

| Refused when | Message | Confidence |
|---|---|---|
| Six in the party | 5 | `confirmed` by `box_deposit.py`: both stay |

### Release

| Refused when | Message | Confidence |
|---|---|---|
| An egg | 0x1F | `likely` |
| It holds Mail | 0x1E | `likely` |
| A party field (+0xA2) is not 0 | 0x1D | `likely`; what that field is was not read (`guess`) |
| In the party and its last able member | 6 | `likely` |
| It knows Surf (57), Rock Climb (431) or Waterfall (127) and no other Pokémon in the party or the boxes does | — | `guess`: the search's outcome was not read |

### Eggs and moving

- No rule refuses depositing or withdrawing an egg; eggs only do not count as able.
- Moving a Pokémon between slots has no rule beyond the party's last able member when it leaves the party.

## Checks to run

| Case | Expected |
|---|---|
| Deposit with one able member and an egg | refused (6) |
| Deposit with the able one fainted and two others able | allowed |
| Deposit holding Mail | refused (0x1E) |
| Deposit holding another item | allowed |
| Deposit into a full current box | refused (0xD) |
| Deposit into another box | allowed |
| Box a Pokémon with spent PP | the slot's PP is the most |
| Box a Sky Forme Shaymin | form 0 |
| Release the only Pokémon knowing Surf | refused |
| Release it after teaching Surf to another | allowed |
