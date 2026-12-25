# Items

ROM as in [rom.md](rom.md). The item records.

**Evidence.** `tools/re/check_battle_data.py ROM.nds` (static, 2026-12-06) passes every claim marked `confirmed`
here, on every record. `confirmed` covers which file, the layout and the ranges; what a field does is a `guess` unless
marked, until the harness shows it. No data is written here: ids, offsets and counts only.

## Which file

Entry 15 of the game's table of archive paths (ARM9 0x02100498, see [moves.md](moves.md)) is
`itemtool/itemdata/pl_item_data.narc` (FAT id 402). No entry names the older `itemtool/itemdata/item_data.narc` (399)
(`confirmed`, static; that the game reads only the first is `likely`).

**Item numbers and records.** The archive has 446 records. Item *n*, 0-467, reads the record named by the first u16
of entry *n* of an ARM9 table at 0x020F0CC4 (`formats::item::kTable`, ARM9 offset 0xF0CC4; 8 bytes an entry; the other three u16 are not known). The layout and
ranges are `confirmed` (static): every entry names a record, item 0 names record 0, and every record is named. That the
game reads the record this way is `likely`: the explainer's reading, and the pockets below agree with the bag. Entry 468
names record 1027, which does not exist, so the table ends at 467 (`likely`). Reader: `formats::item::readTable`.

## Item record

446 members of 34 bytes. Member 0 is all zero (`confirmed`).

| Offset | Size | Field (guess unless said) | Ranges (`confirmed`) |
|---|---|---|---|
| 0x00 | 2 | Price | |
| 0x02 | 1 | Hold effect | |
| 0x03 | 1 | Hold effect's parameter | |
| 0x04 | 1 | An effect number, small, mostly 0 | |
| 0x05 | 1 | An effect number, small, mostly 0 | |
| 0x06 | 1 | Power when thrown | |
| 0x07 | 1 | Natural power (berries) | 0 exactly when bits 0-4 of 0x08 are 31 |
| 0x08 | 2 | Bits 0-4: a type for the natural power, 31 for none. Bits 5-15: flags and the bag pocket | bits 0-4 a type or 31 |
| 0x0A | 1 | Use in the field | |
| 0x0B | 1 | Use in battle | 0-3 |
| 0x0C | 1 | Usable on a party Pokémon | 0 or 1 |
| 0x0D | 1 | Unused | zero |
| 0x0E | 18 | Party-use parameters: flag bytes, then amounts (signed for some), [below](#party-use) | |
| 0x20 | 2 | Unused | zero |

Reader: `formats::item::readItem` (`src/formats/item.h`). It keeps the bytes as numbers.

What the field bag's item menu reads ([pocket-screen.md](../design/pocket-screen.md#the-item-menu)), `confirmed` by
`tools/harness/pockets_menu.py`: the game built the menu each of 16 items predicted from these fields:

- bit 5 of 0x08: set, no GIVE or TRASH (HM01, the key items);
- bit 6 of 0x08: set, REGISTER (the Bicycle, the Poffin Case, the Vs. Seeker, the Coin Case, the Town Map, the Old
  Rod);
- 0x0A, the use in the field: not 0, a use entry (USE, CHECK, OPEN or WALK). Nugget, Poké Ball and X Attack have 0.

## Bag pocket

Bits 7-10 of the word at 0x08 are the item's bag pocket, numbered as the bag's tabs ([saves.md](saves.md#the-bag)):
0 Items, 1 Medicine, 2 Poké Balls, 3 TMs & HMs, 4 Berries, 5 Mail, 6 Battle Items, 7 Key Items. Every item's is 0-7
(`confirmed`, static). That the game files an item by it is `likely`:
- the explainer's reading;
- the items per pocket fit the pockets' sizes: 100 in pocket 3 (100 slots), 64 in pocket 4 (64), 12 in pocket 5 (12);
- the Potion (17) reads 1 and the Poké Ball (4) reads 2. `tests/wild_items_test.cpp` checks these two on the ROM.

123 with one item of each pocket (68, 17, 1, 328, 149, 137, 55, 428) put it in the pocket this rule names
(`confirmed` for those eight, by the same check as the sorting below).

## TMs' moves

The move each TM and HM teaches is a u16 in an ARM9 table at 0x020F0BFC (`formats::item::kMachineMoves`, ARM9 offset 0xF0BFC), one for each of items 328-427 (TM01-TM92,
then HM01-HM08) in order. The table's 200 bytes end where the item table starts. Its layout is `confirmed` (static,
`check_battle_data.py`): every entry is a move, and no move appears twice. TM01 teaches move 264, TM02 337, HM01 15
and HM08 431; `tests/wild_items_test.cpp` checks these four on the ROM. The game reads the move from here (`confirmed`:
`tools/harness/script_names.py`, check "211 reads bank 647's entry for the TM's move into buffer n", gets those four
moves, and move 1 when the table's first entry is written to 1). Reader: `formats::item::readMachineMoves`,
kept in `sim::wild::World::machineMoves`.

## Party use

The 18 bytes from 0x0E, numbered 0-17 here. For the items that restore HP: byte 5 holds 0x04 and byte 13 the HP,
255 for all of it (`confirmed`: [battle.md](battle.md), Healing items, saw 20, 50 and 200 and full for the Potion
(13: 0x14), Super Potion (0x32), Hyper Potion (0xC8), Max Potion and Full Restore (0xFF)). The rest is read from the
records of the medicine pocket: byte 0 the statuses cured (0x02 poison, 0x04
burn, 0x08 freeze, 0x01 sleep, 0x10 paralysis, 0x3F all: Antidote 0x02, Burn Heal 0x04, Ice Heal 0x08, Awakening 0x01,
Parlyz Heal 0x10, Full Heal and Full Restore 0x3F); byte 1's 0x01 revives (Revive's byte 13 is 254, the half, Max
Revive's 255); byte 5's 0x01 and 0x02 restore one move's or every move's PP, by byte 14 (10, or 127 for all); bytes
15-17 change friendship, signed, in its three bands, below 100, below 200 and the rest (Energy Powder −5, −5, −10), each
band when byte 6 has its bit (0x02, 0x04, 0x08). X Attack's are 1, 1, 0 (`confirmed`
for a trainer's, battle.md). Byte 5's 0x08, 0x10, 0x20, 0x40 and 0x80 and byte 6's 0x01 change the
effort value of HP, attack, defence, speed, special attack and special defence, by the signed bytes 7-12 in that order
(HP Up byte 5 0x08, byte 7 10; Pomeg Berry −10). Byte 1's 0x08 is set on the items that make a Pokémon evolve, 80-85 and 107-110, whose field use is 20, and 0x04 on
Rare Candy, a level (static: read from the records; its use: [field-menus.md](../design/field-menus.md), A level). Byte 0's 0x20 cures confusion, 0x40 attraction,
and its 0x80 is Guard Spec.'s; the X items' stages are byte 1's high half (Attack), byte 2's low (Defence) and high
(Sp. Atk), byte 3's low (Sp. Def) and high (Speed) and byte 4's low (Accuracy), and byte 4's 0x30 is Dire Hit's: these
are `confirmed` by `tools/harness/battle_items.py` ([battle.md](battle.md), Healing items). Byte 0's cures and byte 1's revive are `confirmed` by
`tools/harness/menu_medicine.py` ([field-menus.md](../design/field-menus.md), Medicine): each item named there
cured its status, the Antidote nothing else, and the Revive gave 11 of 23 HP.

The effort, friendship and PP bytes are `confirmed` by `tools/harness/menu_bag_items.py` (Turtwig, one item a case):

- A vitamin adds 10 to its stat's effort, up to 100 for the stat and 510 for the six (508 in all: +2). With no room it
  does nothing. Friendship rises by 5, 3 or 2; at 255 the vitamin still works.
- An effort berry takes 10 off, no lower than 0, and a value above 100 becomes 100. Friendship rises by 10, 5 or 2. It
  works while either changes: not at 0 effort and 255 friendship.
- The Soothe Bell makes a rise of 5 into 7. It does not change Energy Powder's fall, which stops at 0.
- An Ether, Max Ether or Leppa Berry restores the picked move's PP, an Elixir every move's; none works at full PP. PP Up
  and PP Max raise a move's ups, to 3.

## Mart lists

Command 328 opens a mart with list *n*: the u32 at 0x02100B1C + 4 × *n* in the ARM9 code (`formats::item::kMartLists`, ARM9 offset 0x100B1C) points to item numbers, a
u16 each, ended by 0xFFFF (`confirmed` for lists 8 and 2 by `tools/harness/script_shop.py`, script-commands/300-399.md,
Command
328: the shop routine receives that pointer). Twenty lists, 0-19: in the player's ROM each pointer lies in the ARM9
code and each list ends within 64 items, 105 items in all, every one an item number (static, `tests/battledata_test.cpp`).
That there are exactly 20 is `likely` (the scripts' lists seen so far are below 20). Reader:
`formats::item::readMartList`. Command 327's lists, built from the badges, are read by `script::shopItems` (script-commands/300-399.md, Command 327).

## The bag's rules

`sim::bag` plays these rules. rom-files' `tools/harness/script_bag.py` runs commands 123 (give), 124 (take), 125 (room)
and 126 (has) in the house state: it sets the bag at block 0 + 0x630, and reads each answer through a cry. All
`confirmed` there, unless said:
- Only the item's own pocket is looked in. 5 Potions put in the Items pocket do not count for 126.
- Only the first slot that holds the item counts. For 126, Potion slots of 3 then 10 do not hold 5. For 125, a first
  Potion slot of 999 gives no room for 1, even with a second slot of 5. 124 with Potions 2 then 5 cannot take 3.
- A slot that holds the item has room while the count stays within the limit: 99 in pocket 3 (TM01 98 + 1 fits,
  + 2 does not), 999 in the others (Potion 998 + 1 fits, + 2 does not).
- With no slot holding the item, the first free slot gives room, whatever the count: 123 stores 1,000 Potions in an
  empty bag. Medicine full of other items gives no room.
- 126 says no for an item the bag does not hold, even for a count of 0.
- 124 closes up an emptied slot, and the later slots keep their order.
- After 123, the TMs' and the berries' pockets are sorted by item, and the other six keep the new item at the end.
  script_bag.py's check "123 sorts pockets 3 and 4 only" gives a lower item beside one 2 higher in each pocket.
- 123 and 124 change nothing when they refuse, and neither waits.

Ours keeps a pocket's full slots in order, without empty ones, so a gap that a save holds is closed when it is read.

## Harness questions

1. What each field does in battle: hold effects and parameters, the bytes at 0x04 and 0x05, the flags at 0x08, the
   uses at 0x0A-0x0C, and the party-use parameters.
