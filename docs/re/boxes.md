# The PC's boxes

What the game keeps in the boxes and what its box app (command 171, overlay 19) allows. The boxes' save layout is in
[saves.md](saves.md#boxes); this page adds the app's rules. How our code makes them:
[design/boxes.md](../design/boxes.md).

Evidence: everything here is the explainer's reading of the game's code (2026-12-14), `likely`, unless a row says
otherwise. No harness run checks the rules yet; the checks to run are at the end.

## Command 171

| What | Value | Confidence |
|---|---|---|
| Operand | One byte, the app's mode. The PC's script passes 0-4 from its list; 0 deposit, 1 withdraw, 2 move Pokémon, 3 move items, 4 compare are a `guess` | `likely` for the byte |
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

## The rules

The app's messages are its own numbers, not message ids.

| Action | Refused when, in this order | Message |
|---|---|---|
| Deposit | The party's last able member: fewer than two members that are not eggs and have HP, and the one taken has HP (an egg or a fainted one goes) | 6 |
| | It holds Mail (an item in the game's Mail list) | 0x1E |
| | The box chosen is full; nothing moves | 0xD |
| Withdraw | Six in the party | 5 |
| Release | An egg | 0x1F |
| | It holds Mail | 0x1E |
| | A party field (+0xA2) is not 0; what that field is was not read (`guess`) | 0x1D |
| | In the party and its last able member | 6 |
| | It knows Surf (57), Rock Climb (431) or Waterfall (127) and no other Pokémon in the party or the boxes does (`guess`: the search's outcome was not read) | — |

No rule refuses depositing or withdrawing an egg; eggs only do not count as able. Moving a Pokémon between slots has
no rule beyond the party's last able member when it leaves the party.

## Checks to run

- 171 with mode m: break where it starts the app and read the mode m in its block.
- A deposit with one able member and an egg: refused (6). The able one fainted, with two others able: allowed.
- Mail held: deposit refused (0x1E); another item: allowed.
- A full current box: deposit refused (0xD); another box: allowed. Withdraw with six: refused.
- Box a Pokémon with spent PP: the slot's PP is the most. Box a Sky Forme Shaymin: form 0.
- Release the only Pokémon knowing Surf: refused; teach Surf to another: allowed.
