# In-game trades

A person in a town offers a Pokémon of their own for one the player has. What a trade reads, what it writes to the
party, and the demo it plays. The engine reads the records (`src/formats/trade.h`); it does not make the swap or play the demo yet. The script that runs it is in
[game-scripts.md](game-scripts.md) (the Oreburgh trader, script file 60, entry 1).

## The records

`fielddata/pokemon_trade/fld_trade.narc` holds four records of 80 bytes, 20 u32 each, one a trade; command 550's
operand byte (0-3) picks one. `confirmed` for the layout and ranges by `tools/re/check_trade.py`, and for each field's
use by `tools/harness/trade_swap.py` (below), which compares the received Pokémon with its record in all four trades.

| Offset | Field | How it is used |
|---|---|---|
| +0x00 | Species given | `confirmed` |
| +0x04-0x18 | Six IVs, 0-31: HP, attack, defence, speed, special attack, special defence | `confirmed`, in this order |
| +0x1C | The ability the received Pokémon has in all four trades | not read by the trade (`likely`, the explainer's reading); the ability comes from the species and the personality as for any Pokémon |
| +0x20 | The original trainer's id, u32 | `confirmed` |
| +0x24-0x34 | Five contest values, a byte each, written to section A +0x16-0x1A in order | `confirmed` |
| +0x38 | Personality value | `confirmed`; with the id it is never shiny (the checker), which the game requires |
| +0x3C | Held item | `confirmed` |
| +0x40 | The trainer's gender, 0 or 1: the received Pokémon's OT gender (bit 7 of section D +0x1C) | `confirmed` |
| +0x44 | Not read by the trade (`likely`); 50 in one record, 0 in the others | |
| +0x48 | Language (section A +0x0F); one record is 5, the others 2 | `confirmed` |
| +0x4C | The species the trainer wants | read by command 552 (`likely`, the explainer's reading) |

The Pokémon's nickname is entry n of message bank 370 (`msgdata/pl_msg.narc`) and its trainer's name entry n + 4,
for trade n. `confirmed`: the received entry's section C name and section D trainer name are those entries' character
codes, and bit 31 of the IV word (the nickname mark) is set.

## The swap

Run by command 553 with a party slot ([game-scripts.md](game-scripts.md)), before any demo frame is drawn. The given
Pokémon is replaced in its slot by a new one built from the record. `confirmed` by `trade_swap.py` in all four trades,
from the house state with `150 387 17 0 0x800C; 550 n; 553 0; 554` in the test-bed script (a level-17 Turtwig given
into slot 0, then traded):

- species, personality, IVs, the original trainer's id, gender and language, the contest values, the held item, the
  nickname and the trainer's name are the record's, as above;
- the level is the given Pokémon's (17), with the experience of that level for the species' growth rate;
- the moves are the last four the species learns by that level, the HP full, the friendship the species' base value,
  the ability by the personality as for any Pokémon;
- the met place is 2001 in both D +0x18 and B +0x1E, the met level the level, the ball 4 (Poké Ball), the terrain 0,
  the met date today's, the origin game 12 (C +0x17), as for a Pokémon of this game;
- the species' caught and seen bits are set.

The record's species is not checked against the given one by the swap: the script compares them first (command 408's
species against 552's) and skips 553 when they differ. A given Pokémon that evolves by trade does not evolve, and nor
does the received one (`likely`, the explainer's reading: nothing after the demo checks).

## The demo

Overlay 95 plays the trade, from its init (0x02246C20) to its exit (0x02246E1C). `confirmed` by `trade_swap.py`, the
same in all four trades within 3 frames: it starts 30 frames after 553 starts the swap, runs 2825 frames with no key
pressed, and plays, in frames from its init:

| Frame | Sound |
|---|---|
| 0 | music: sequence 1170 |
| 187 | the given Pokémon's cry (0x0200590C: r0 the species, r1 15) |
| 353 | 1704 |
| 427, 455, 471 | 1510 |
| 543, 603, 663, 723 | 1710 |
| 867 | 1712 |
| 1183 | 1708 |
| 1345 | 1709 |
| 1490 | 1705 |
| 1570 | 1707 |
| 1863, 1923, 1983 | 1710 |
| 2231 | 1510 |
| 2281 | the received Pokémon's cry (r1 10 in trades 0 and 1, 0 in 2 and 3; what r1 is, is not known) |
| 2825 | the demo exits; the zone's music comes back 50 frames on |

Its pictures are in `graphic/demo_trade.narc` (the explainer's reading, `likely`); what it draws is not described here
yet.
