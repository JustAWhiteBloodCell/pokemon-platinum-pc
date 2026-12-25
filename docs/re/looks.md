# Looks

What a person's look (word 2 of its event, [events.md](events.md)) draws. ROM `CPUE` rev 0; harness at DeSmuME
`b549f71b`, JIT, from `grass-jit.dst` (Route 201, zone 342). `tools/harness/character_looks.py` reproduces every
`confirmed` claim below (about 20 s), partly on a copy of the player's ROM that it makes in `.harness/roms`.

## The look table

Most looks are texture sets of `data/mmodel/mmodel.narc`, by a table in overlay 5 at 0x021FC9B4: pairs of words
{look, member}, 440 of them, ending with look 0xFFFF (`likely`, [play.md](../design/play.md#people)). The table has
gaps. Of the looks the ROM's people use, these are missing: 91-96 (132 people), 100 (118), 101-105 (33), 111, 112
(29) and 118 (19).

## Models

A character's texture set is drawn on a model of `mmodel.narc`, by two more tables of overlay 5:

- **Kinds**: records of 16 bytes at 0x021FD77C, {u32 look, u32 kind, two words more}, for the same 440 looks,
  ending with look 0xFFFF.
- **Models**: pairs {u32 kind, u32 member} at 0x021FB484, for kinds 0 to 17, ending with kind 0xFFFF.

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

A billboard is a model whose commands hold 0x07 ([models.md](models.md)).

`likely`: the tables were found by searching overlay 5, and what the two other words mean is a `guess`. Kinds 1, 7 and 8
are borne out by the game's pictures: ours, drawn from the tables, has the item ball, both rocks, the door and the
painting in the same place and size (play.md, Where). No run has changed a table yet.

## Object records

Each person the field shows has a record of 0x128 bytes, after the player's (game-scripts.md). In that state the
player's facing word is at 0x022A1A40. Record *i*'s look is at 0x022A1A40 - 0x28 + 0x128 *i* + 0x10, a u16 beside the
event's id (+0x08) and the zone (+0x0C) (`confirmed`: the looks there equal the events', and writing one changes what is
drawn, below). A person whose event flag (word 8) is set has no record: on Route 201 the people with flags 370, 376,
377 and 381 are not shown, and those flags are set in the saved flags (game-scripts.md); flag 418's person is shown
and its flag is clear (`likely`: seen, and clearing 377 makes its person appear, below).

The field makes its objects again from these records after the party screen: open the menu (X), the party screen (A)
and come back (B). A look written into a record before that is drawn after it (`confirmed`, as below).

## How an object is made

What the field makes for a look is chosen once, when the object is made from its record (`likely`: a board's record
given a character's look, or the reverse, crashes the emulator or draws nothing, below). By look:

| Looks | Made as | Confidence |
|---|---|---|
| In the look table | a character, from mmodel.narc | `confirmed` (play.md) |
| 91-96, 183, 209, 262 | a board: a model of `data/mmodel/fldeff.narc` | `confirmed` for 91-96 |
| 101-116 | replaced on placement by a saved variable's value, then as that look | `confirmed` for 101, 102, 116 |
| 100 | a berry plant, its look from the save's berry patches | `confirmed` |
| 118 | a snowball, by its own model ([ice-and-snow.md](ice-and-snow.md#snowballs); 19 people, all in zone 167) | `likely` |
| 117, 119 | nothing: no person of the ROM uses them | `likely` |

## Boards

Two tables of overlay 5 make a board, read when the field starts again (after the party screen too: the overlay is
loaded again from the ROM then, and both tables are read in the frames after; a read watch saw them read there):

- **Models**: nine pairs {u32 look, u32 member} at 0x02200230. Members are of `data/mmodel/fldeff.narc`, each a model
  with its own textures. No end mark follows the nine.
- **Offsets**: entries of 16 bytes at 0x021FB51C, {u32 look, then x, y, z in 20.12}, in field units (16 a tile, +z
  south), ending with look 0xFFFF. The board is drawn that far from the middle of its tile.

| Look | fldeff member | Offset (x, y, z) | Seen as |
|---|---|---|---|
| 91 | 69 | 0, 0, -2 | A wooden signboard |
| 92 | 70 | 0, 0, -2 | A mailbox, before Twinleaf's houses |
| 93 | 71 | 0, 0, -2 | A grey notice panel |
| 94 | 72 | 0, 0, -2 | A route sign on a post |
| 95 | 73 | 0, 0, -2 | |
| 96 | 74 | 0, 0, -2 | |
| 183 | 79 | 0, 0, 0 | (one flat quad) |
| 209 | 110 | 0, 0, 0 | (one flat quad) |
| 262 | 149 | 0, 0, 0 | |

`confirmed`, by `tools/harness/character_looks.py` on Route 201's route sign (record 3, look 94):

- Writing each of 91-96 into the record gives six different pictures after the party screen, and 94 the control's.
- With look 94's member set to 69 in the model table, in the frame after the overlay is loaded again, the sign's part
  of the picture is the same, byte for byte, as with look 91 in the record.
- With look 94's x offset set to 16.0, the sign is drawn 17 pixels east, the record's position unchanged; its z offset
  set to 16.0 moved it about 17 pixels down the screen (south). Before the overlay's reload a write has no effect: the
  reload puts the ROM's values back.

Members 69-74 of fldeff.narc have the same bytes as members 429-434 of mmodel.narc (`board_a` to `board_f`; compared
in the ROM), which is why the boards first looked like those; the engine now draws fldeff's.
Looks 183, 209 and 262 are not seen in the harness yet. Where they are used: 183 in zones 29, 306, 355, 445, 464 and 571;
209 in 177, 179, 181 and 183; 262 in 72.

A board record cannot take a character's look, and a character's record cannot take a board's: with 97, 9 or any of
100-119 written into the sign's record, the emulator crashes on the party screen's return. With 91 or 100-119 in an
ordinary person's record, nothing is drawn there.

## Looks from variables: 101 to 116

Looks 101 to 116 are replaced when the person is placed by the value of saved variable 0x4020 + (look - 101), and the
person is made with that look. `confirmed` on a copy of the ROM in which Route 201's hidden people 2 and 12 have looks
102 and 116 (their flags, and 377 of person 6, cleared): after walking into Twinleaf and back, person 6 (101) is made
with variable 0x4020's value (97), person 2 with 0x4021's (set to 24) and person 12 with 0x402F's (set to 6). A read
watch sees 0x4021 and 0x4020 each read once on entering the route, at pc 0x0203F15C.

The game sets 0x4020 itself on entering Route 201: with the byte at save block 0 + 0x80 (RAM 0x0227E230) set to 1, it
writes 0 there (a write watch saw it, pc 0x0203FCF8, the helper that sets variables), and person 6 is made with look 0,
the boy. That byte is the player's gender (0 boy, 1 girl) is a `guess`: it is what the game's choice of 97 or 0
follows. Writing 101 into a record that exists draws nothing: the record holds the resolved look.

## Look 100: berry plants

A look-100 object's picture comes from the save. Its event's word 14 names a berry patch (parameter 0; 118 people
in 30 zones, numbered 0 on), and patches are 14 bytes apart from RAM 0x02280274 (save block 0 + 0x20C4): byte 0 the
kind, byte 1 the state. The object's work word (record + 0x108) holds the look it draws, from the state:

| State | Look drawn |
|---|---|
| 0, 1 | 0xFFFF: nothing |
| 2 | 0x1000 |
| 3, 4, 5 | 0x1001 + 3 (kind - 1) + 0, 1 or 2 |

Those looks are in the look table (0x1000 is member 95, and on). `confirmed` on the ROM copy, whose hidden person 5
has look 100 and patch 1: with patch 1 set to kind 9 state 4 before entering, the work word is 0x101A; kind 1 state 3
gives 0x1001, kind 64 state 5 0x10C0, state 2 0x1000, states 0 and 1 0xFFFF. In the picture state 5 is a flowering
plant, state 2 a sprout, state 0 nothing but the ground's sparkle. Changing the kind alone in a running game changes
nothing until the state changes (seen). That these are berries and growth stages is a `guess` from the pictures; how
the game moves a patch from state to state is not known.

`confirmed`, `tools/harness/berry_plants.py`, zone 120's patches 58 to 61, their records written before the warp:

- A plant shows its set's two pictures in turn, 64 frames each, all plants in step (stages 2 to 5; berries 1, 7, 22, 43
  and 64).
- Under anything planted, stage 1 on, lies a square of soil by the record's moisture (+10): white at 0, orange at 1, 25
  and 50, dark at 51, 75 and 100. An empty patch has none, whatever its mulch, and mulch changes no picture. At stage 1
  the soil is all there is.
- `likely`: the soils are models 75 (dark), 76 (orange) and 77 (white) of `fldeff.narc`, `seed_ground01` to `03`: ours,
  drawn with them, have the game's pictures and places by eye.

## Looks 117 to 119

- 118: made as an object of its own and drawn as a round white thing on its tile (seen on the ROM copy with person 6
  given look 118): a snowball of the Snowpoint Gym, zone 167, which a slide breaks
  ([ice-and-snow.md](ice-and-snow.md#snowballs)). All 19 people with it are there.
- 117: with person 6 given look 117, the harness run ended (the emulator's process exited) on entering the route:
  the game cannot make one (`likely`). No person of the ROM has 117 or 119.

## In the engine

`assets::readBoards` reads both board tables from overlay 5 and the drawing stands each board, a model of
fldeff.narc, upright on its tile moved by its offset, unturned, never as a billboard even when it is one quad (that the
game does not turn boards by facing is a `guess`: every board event faces 0). The field resolves looks 101-116 at
placement from the script state's variables. Look 100 is not drawn: the field keeps no berry patches yet
([O32](../open-items.md)). A snowball (118) is drawn from its model, whole and breaking.

## Questions

1. ~~What look 118 draws~~: answered in [ice-and-snow.md](ice-and-snow.md#snowballs).
2. How a berry patch's state and kind change, and where a battery save keeps them (block 0 + 0x20C4 in RAM).
