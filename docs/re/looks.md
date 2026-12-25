# Looks

What a person's look (word 2 of its event, [events.md](events.md)) draws. ROM `CPUE` rev 0; harness at DeSmuME
`b549f71b`, JIT, from `grass-jit.dst` (Route 201, zone 342).

Which tool or page reproduces which `confirmed` claim:

| Tool or page | Reproduces |
|---|---|
| `tools/harness/character_looks.py` (about 60 s, as its docstring says; partly on a copy of the player's ROM that it makes in `.harness/roms`) | Object records; How an object is made (91-96, 101, 102, 116, 100); Boards, the first three writes; Looks from variables; Look 100, the work words |
| `tools/harness/character_acts.py` | The player's looks, and the rod's shifts |
| `tools/harness/berry_plants.py` | Look 100, the plants and soils of zone 120 |
| [play.md](../design/play.md#people) | How an object is made: looks in the look table |

**The ROM copy**: Route 201's hidden people as the sections below use them.

| Person | Look on the copy | Flag cleared |
|---|---|---|
| 2 | 102 | its flag |
| 5 | 100, patch 1 | |
| 6 | 101 | 377 |
| 12 | 116 | its flag |

## The look table

Most looks are texture sets of `data/mmodel/mmodel.narc`, by a table in overlay 5. `likely`
([play.md](../design/play.md#people)):

| Fact | Value |
|---|---|
| Address | 0x021FC9B4 |
| Entry | a pair of words {look, member} |
| Entries | 440 |
| End | look 0xFFFF |

The table has gaps. Of the looks the ROM's people use, these are missing:

| Looks missing | People with them |
|---|---|
| 91-96 | 132 |
| 100 | 118 |
| 101-105 | 33 |
| 111, 112 | 29 |
| 118 | 19 |

## Models

A character's texture set is drawn on a model of `mmodel.narc`, by two more tables of overlay 5. `likely`: the tables
were found by searching overlay 5; no run has changed a table yet.

| Table | Address | Entry | Count | End |
|---|---|---|---|---|
| Kinds | 0x021FD77C | 16 bytes: {u32 look, u32 kind, two words more} | the same 440 looks | look 0xFFFF |
| Models | 0x021FB484 | {u32 kind, u32 member} | kinds 0 to 17 | kind 0xFFFF |

What the two other words of a kind record mean is a `guess`.

| Kind | Member | Model, units wide and high | Looks |
|---|---|---|---|
| 0, 9, 17 | 421 | billboard, 32 x 32 | 218: people |
| 1 | 422 | billboard, 16 x 16 | 84, 87 (item ball), 190, 191 (the moss rock and the ice rock) |
| 2 | 423 | billboard, 16 x 16 | 85 |
| 3 | 424 | billboard, 16 x 16 | 4096, a berry's sprout |
| 4 | 425 | billboard, 16 x 32 | 4097 to 4288, berry plants |
| 5 | 428 | billboard, 64 x 64 | 154-156, 160, 184 |
| 6 | 435 | billboard, 32 x 32 | 188, 189, fishing |
| 7 | 436 | a door, not a billboard | 202 |
| 8 | 437 | a painting 64 wide, two pictures, not a billboard | 203 |
| 10 | 438 | the 32 x 32 quad, not a billboard | none |
| 11 | 440 | billboard, 128 x 64 | 230 |
| 12, 16 | 441, 444 | billboards off their middle, 80 and 64 wide, 32 high | 248, 249 |
| 13, 14 | 442, 443 | flat on the ground, 32 x 30 | 250, 251 |
| 15 | 439 | billboard, 32 x 32 | 212, 258-261, 263, 268-271 |

- A billboard is a model whose commands hold 0x07 ([models.md](models.md)).
- Kinds 1, 7 and 8 are borne out by the game's pictures: ours, drawn from the tables, has the item ball, both rocks,
  the door and the painting in the same place and size (play.md, Where).

## Object records

Each person the field shows has a record of 0x128 bytes, after the player's (game-scripts.md). In `grass-jit.dst` the
player's facing word is at 0x022A1A40. Record *i*'s look, a u16, is at:

    0x022A1A40 - 0x28 + 0x128 * i + 0x10

| Field | Offset in the record | Confidence |
|---|---|---|
| Event's id | +0x08 | |
| Zone | +0x0C | |
| Look (u16) | +0x10 | `confirmed`: the looks there equal the events', and writing one changes what is drawn (below) |
| Work word | +0x108 | see [Look 100](#look-100-berry-plants) |

A person whose event flag (word 8) is set has no record. `likely`: seen, and clearing 377 makes its person appear
(below).

| Route 201 flag | In the saved flags (game-scripts.md) | Person |
|---|---|---|
| 370, 376, 377, 381 | set | not shown |
| 418 | clear | shown |

The field makes its objects again from these records after the party screen:

1. Open the menu (X).
2. Open the party screen (A).
3. Come back (B).

A look written into a record before that is drawn after it (`confirmed`, as below).

## How an object is made

What the field makes for a look is chosen once, when the object is made from its record. `likely`: a board's record
given a character's look, or the reverse, crashes the emulator or draws nothing ([Boards](#boards)).

| Looks | Made as | Confidence |
|---|---|---|
| In the look table | a character, from mmodel.narc | `confirmed` (play.md) |
| 91-96, 183, 209, 262 | a board: a model of `data/mmodel/fldeff.narc` | `confirmed` for 91-96 |
| 101-116 | replaced on placement by a saved variable's value, then as that look | `confirmed` for 101, 102, 116 |
| 100 | a berry plant, its look from the save's berry patches | `confirmed` |
| 118 | a snowball, by its own model ([ice-and-snow.md](ice-and-snow.md#snowballs); 19 people, all in zone 167) | `likely` |
| 117, 119 | nothing: no person of the ROM uses them | `likely` |

## Boards

Two tables of overlay 5 make a board. They are read when the field starts again, after the party screen too: the
overlay is loaded again from the ROM then, and a read watch saw both tables read in the frames after.

| Table | Address | Entry | End |
|---|---|---|---|
| Models | 0x02200230 | {u32 look, u32 member}, nine of them | no end mark follows the nine |
| Offsets | 0x021FB51C | 16 bytes: {u32 look, then x, y, z in 20.12} | look 0xFFFF |

- Models: members are of `data/mmodel/fldeff.narc`, each a model with its own textures.
- Offsets: in field units (16 a tile, +z south). The board is drawn that far from the middle of its tile.

| Look | fldeff member | Offset (x, y, z) | Seen as | Used in zones |
|---|---|---|---|---|
| 91 | 69 | 0, 0, -2 | A wooden signboard | |
| 92 | 70 | 0, 0, -2 | A mailbox, before Twinleaf's houses | |
| 93 | 71 | 0, 0, -2 | A grey notice panel | |
| 94 | 72 | 0, 0, -2 | A route sign on a post | |
| 95 | 73 | 0, 0, -2 | | |
| 96 | 74 | 0, 0, -2 | | |
| 183 | 79 | 0, 0, 0 | (one flat quad); not seen in the harness yet | 29, 306, 355, 445, 464, 571 |
| 209 | 110 | 0, 0, 0 | (one flat quad); not seen in the harness yet | 177, 179, 181, 183 |
| 262 | 149 | 0, 0, 0 | not seen in the harness yet | 72 |

`confirmed` on Route 201's route sign (record 3, look 94). `tools/harness/character_looks.py` checks the first three
writes; the other two rows no tool tests (O321):

| Write | Result |
|---|---|
| Each of 91-96 into the record | six different pictures after the party screen, and 94 the control's |
| Look 94's member set to 69 in the model table, in the frame after the overlay is loaded again | the sign's part of the picture is the same, byte for byte, as with look 91 in the record |
| Look 94's x offset set to 16.0 | the sign is drawn 17 pixels east, the record's position unchanged |
| Look 94's z offset set to 16.0 | the sign moves about 17 pixels down the screen (south) |
| A table write before the overlay's reload | no effect: the reload puts the ROM's values back |

Members 69-74 of fldeff.narc have the same bytes as members 429-434 of mmodel.narc (`board_a` to `board_f`; compared
in the ROM). The engine draws fldeff's.

A board record cannot take a character's look, and a character's record cannot take a board's:

| Record | Look written | Result |
|---|---|---|
| The sign's (a board) | 97, 9 or any of 100-119 | the emulator crashes on the party screen's return |
| An ordinary person's | 91 or 100-119 | nothing is drawn there |

## Looks from variables: 101 to 116

Looks 101 to 116 are replaced, when the person is placed, by the value of a saved variable, and the person is made
with that look:

    variable = 0x4020 + (look - 101)

`confirmed` on the ROM copy, after walking into Twinleaf and back:

| Person | Look on the copy | Variable | Its value | Made with look |
|---|---|---|---|---|
| 6 | 101 | 0x4020 | 97 | 97 |
| 2 | 102 | 0x4021 | set to 24 | 24 |
| 12 | 116 | 0x402F | set to 6 | 6 |

A read watch sees 0x4021 and 0x4020 each read once on entering the route, at pc 0x0203F15C.

The game sets 0x4020 itself on entering Route 201:

| Fact | Evidence |
|---|---|
| With the byte at save block 0 + 0x80 (RAM 0x0227E230) set to 1, the game writes 0 into 0x4020 | a write watch, pc 0x0203FCF8, the helper that sets variables |
| Person 6 is then made with look 0, the boy | the same run |
| The byte is the player's gender (0 boy, 1 girl) | `guess`: it is what the game's choice of 97 or 0 follows |

Writing 101 into a record that exists draws nothing: the record holds the resolved look.

## The player's looks

The look (+0x10 of the player's record) by what the player does and the profile's gender byte, on foot, on the bike
and on the water. `confirmed` by `tools/harness/character_acts.py`.

| What | Boy | Girl | On the bike |
|---|---|---|---|
| walks | 0 | 97 | 21, 98 |
| surfs | 178 | 179 | |
| fishes, on the water too | 188 | 189 | the same |
| waters berries (388) | 180 | 181 | not run |
| saves (600 to 601) | 198 | 199 | the bike's stays |
| hands over their Pokémon (203 0x100, 204) | 200 | 201 | the same |

A new gender byte alone changes nothing: the look follows it from the next warp on.

**The rod's pictures**, looks 188 and 189: four a way, in the order up, down, left, right.

- Times: frames from the rod's check, read off a film of the boy facing left to a frame (`likely` for the other ways).
- Shift from the player's place, in pixels: `confirmed` in each way by `tools/harness/character_acts.py`.

| Picture | From frame | Shift up | Down | Left | Right |
|---|---|---|---|---|---|
| 0, rod back | 11 | 0 | 0 | 1 east | 1 west |
| 1, rod back | 17 | 0 | 0 | 1 east | 1 west |
| 2, rod forward | 25 | 0 | 6 south | 5 west | 5 east |
| 3, rod over the water | 33 | 0 | 6 south | 5 west | 5 east |

| When | On the screen |
|---|---|
| Before frame 11 | the look before stays |
| 15 frames before the "!" | picture 2 comes back |
| 7 frames before the "!" | picture 1 |
| 8 frames after picture 1 | picture 0; then 0 stays |
| 13 frames after an early press | picture 2 |

That the line for no bite goes as the "!" does is a `guess`.

## Look 100: berry plants

A look-100 object's picture comes from the save:

| Fact | Value |
|---|---|
| The patch | its event's word 14 (parameter 0); 118 people in 30 zones, numbered 0 on |
| Patches | 14 bytes apart from RAM 0x02280274 (save block 0 + 0x20C4) |
| Patch byte 0 | the kind |
| Patch byte 1 | the state |
| The look it draws | the object's work word (record + 0x108), from the state |

| State | Look drawn |
|---|---|
| 0, 1 | 0xFFFF: nothing |
| 2 | 0x1000 |
| 3, 4, 5 | see the formula below |

    look = 0x1001 + 3 (kind - 1) + 0, 1 or 2   (states 3, 4, 5)

Those looks are in the look table (0x1000 is member 95, and on).

`confirmed` on the ROM copy (hidden person 5, look 100, patch 1), patch 1 set before entering:

| Patch 1 kind | State | Work word |
|---|---|---|
| 9 | 4 | 0x101A |
| 1 | 3 | 0x1001 |
| 64 | 5 | 0x10C0 |
| | 2 | 0x1000 |
| | 0, 1 | 0xFFFF |

| State | In the picture |
|---|---|
| 5 | a flowering plant |
| 2 | a sprout |
| 0 | nothing but the ground's sparkle |

- Changing the kind alone in a running game changes nothing until the state changes (seen).
- That these are berries and growth stages is a `guess` from the pictures.
- How the game moves a patch from state to state is not known.

`confirmed`, `tools/harness/berry_plants.py`, zone 120's patches 58 to 61, their records written before the warp:

| Fact | Detail |
|---|---|
| A plant shows its set's two pictures in turn, 64 frames each, all plants in step | stages 2 to 5; berries 1, 7, 22, 43 and 64 |
| Under anything planted, stage 1 on, lies a square of soil by the record's moisture (+10) | the table below |
| An empty patch has no soil, whatever its mulch | |
| Mulch changes no picture | |
| At stage 1 the soil is all there is | |

| Moisture | Soil |
|---|---|
| 0 | white |
| 1, 25, 50 | orange |
| 51, 75, 100 | dark |

`likely`: the soils are models of `fldeff.narc`, `seed_ground01` to `03`. Ours, drawn with them, have the game's
pictures and places by eye.

| Soil | fldeff model |
|---|---|
| dark | 75 |
| orange | 76 |
| white | 77 |

## Looks 117 to 119

| Look | What happens | Evidence |
|---|---|---|
| 118 | made as an object of its own, drawn as a round white thing on its tile: a snowball of the Snowpoint Gym, zone 167, which a slide breaks ([ice-and-snow.md](ice-and-snow.md#snowballs)); all 19 people with it are there | seen on the ROM copy with person 6 given look 118 |
| 117 | the game cannot make one (`likely`) | with person 6 given look 117, the harness run ended (the emulator's process exited) on entering the route |
| 117, 119 | no person of the ROM has them | |

## In the engine

| Part | What it does |
|---|---|
| `assets::readBoards` | reads both board tables from overlay 5 |
| Board drawing | each board, a model of fldeff.narc, stands upright on its tile, moved by its offset, unturned, never as a billboard even when it is one quad |
| Looks 101-116 | the field resolves them at placement from the script state's variables |
| Look 100 | not drawn: the field keeps no berry patches yet ([O32](../open-items.md)) |
| Snowball (118) | drawn from its model, whole and breaking |

That the game does not turn boards by facing is a `guess`: every board event faces 0.

## Questions

1. ~~What look 118 draws~~: answered in [ice-and-snow.md](ice-and-snow.md#snowballs).
2. How a berry patch's state and kind change, and where a battery save keeps them (block 0 + 0x20C4 in RAM).
