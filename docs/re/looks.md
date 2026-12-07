# Looks

What a person's look (word 2 of its event, [events.md](events.md)) draws. ROM `CPUE` rev 0; harness at DeSmuME
`b549f71b`, JIT, from `grass-jit.dst` (Route 201, zone 342). `tools/harness/character_looks.py` reproduces every
`confirmed` claim below (about 10 s).

## The look table

Most looks are texture sets of `data/mmodel/mmodel.narc`, by a table in overlay 5 at 0x021FC9B4: pairs of words
{look, member}, 440 of them, ending with look 0xFFFF (`likely`, [play.md](../design/play.md#people)). The table has
gaps. Of the looks the ROM's people use, these are missing: 91-96 (132 people), 100 (118), 101-105 (33), 111, 112
(29) and 118 (19).

## Object records

Each person the field shows has a record of 0x128 bytes, after the player's (game-scripts.md). In that state the
player's facing word is at 0x022A1A40. Record *i*'s look is at 0x022A1A40 - 0x28 + 0x128 *i* + 0x10, a u16 beside the
event's id (+0x08) and the zone (+0x0C) (`confirmed`: the looks there equal the events', and writing one changes what is
drawn, below). A person whose event flag (word 8) is set has no record: on Route 201 the people with flags 370, 376,
377 and 381 are not shown, and those flags are set in the saved flags (game-scripts.md); flag 418's person is shown
and its flag is clear (`likely`: seen, and clearing 377 makes its person appear, below).

The field makes its objects again from these records after the party screen: open the menu (X), the party screen (A)
and come back (B). A look written into a record before that is drawn after it (`confirmed`, as below).

## Boards: looks 91 to 96

| Look | Model of mmodel.narc | Seen as |
|---|---|---|
| 91 | 429 `board_a` | A wooden signboard |
| 92 | 430 `board_b` | A mailbox, before Twinleaf's houses |
| 93 | 431 `board_c` | A grey notice panel |
| 94 | 432 `board_d` | A route sign on a post |
| 95 | 433 `board_e` | |
| 96 | 434 `board_f` | |

`confirmed`: record 3 of Route 201 is its route sign (look 94, at tile 109, 856). With each of 91 to 96 written there,
the picture after the party screen shows six different objects, and 94 shows the control's. Each is the model of
that row, drawn with its own textures, in its own colours and shape (compared by eye with `pt_model` pictures of
members 429-434). The order 91 + *k* to `board_a` + *k* is how they compare; no table pairing them was found, so the
game may choose them in code.

A board record cannot take a character's look, and a character's record cannot take a board's: with 97, 9 or any of
100-119 written into the sign's record, the emulator crashes on the party screen's return. With 91 or 100-119 in an
ordinary person's record, nothing is drawn there. So the kind of object (board or character) is chosen when the object
is made (`likely`).

## Looks from variables: 101 on

`confirmed` for look 101: Route 201's person 6 (look 101, flag 377). With flag 377 cleared, walking into Twinleaf and
back (the route's people are made again from its events) makes a record for that person with look 97, the value of
saved variable 0x4020 then, and draws the girl character there. With the byte at save block 0 + 0x80 (RAM
0x0227E230) set to 1, the game writes 0 into variable 0x4020 on entering the route (a write seen by a watch, pc
0x0203FCF8, the helper that sets variables), and the record is made with look 0, the boy. So look 101 is resolved
when the person is placed, from variable 0x4020, which the game sets as the route is entered.

- That byte is the player's gender (0 boy, 1 girl) is a `guess`: it is what the game's choice of 97 or 0 follows.
- Looks 102 to 116 as variables 0x4021 to 0x402F, in order, is a `guess` (community knowledge says where to look;
  not run). In that state those variables are 0.
- Writing 101 into a record that exists draws nothing: the record holds the resolved look.
- What 100, 117, 118 and 119 are is not known. 100 is always used with movement 47 (118 people); they draw nothing
  on a character and crash on a board, as above.

## In the engine

`assets::boardModel` maps 91-96 to models 429-434 and the drawing stands them upright on their tile, unturned (that
the game does not turn them by facing is a `guess`: every board event faces 0). Looks from variables are resolved at
placement by the field, which does not keep variables yet; until it does they are not drawn ([O32](../open-items.md)).

## Questions

1. Looks 100 and 117-119: put one on screen (a zone with one, reached in the harness) and see what the game makes.
2. Looks 102-116: set variables 0x4021-0x402F and place a person with each look.
3. Read watches on the variables crash the emulator under both CPU modes (exit 139, seen here): the place where
   look 101 is read was not found that way.
