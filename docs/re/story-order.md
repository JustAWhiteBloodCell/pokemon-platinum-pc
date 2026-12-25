# The story's order

The places of the game in the order a player first reaches them on the main story, then the places after the
League, with the badges held on arrival. `pt_story` (src/apps/pt_story.cpp) reads this page and reports what play
would refuse there.

## The report

    pt_story ROM [docs/re/story-order.md]

| Part | What it is |
|---|---|
| What it reads | the table in [The order](#the-order); every table row whose first cell is a number is read as a place (`readOrder` in pt_story.cpp), so other tables here start with a word |
| What it reports | place by place, what play would refuse in the wild Pokémon and trainers there |
| The next thing to play | the first refusal it lists |
| Trainer AI and the companion | [Trainer AI](#trainer-ai) |
| Its end | the trainers with nothing refused up front, of all with a party and of those the story meets (battle.md, Coverage) |

## Places

| Point | Rule |
|---|---|
| A place | the zone header's place byte (+0x12; saves.md) |
| What a row covers | every zone of that place: Route 211's west and east halves, all of Mt. Coronet, every floor of a building |
| Order and badges | hand-made from public knowledge of the story, a `guess` until play walks it; the badges column too |
| Places a player may visit earlier or later (Old Chateau, Fuego Ironworks, Maniac Tunnel) | sit where the moves to reach them first allow |
| Left out | place 0 (the zones with no name) and 92 (none) |

## Trainers at a place

| Source | What `pt_story` does |
|---|---|
| Its people | their scripts from 3000 and 5000: the trainers they battle are the place's |
| Its zones' own scripts | the trainers they battle by themselves, with commands 229, 672 and 239: the rival, the gym leaders, the Galactic bosses |
| A battle command whose trainer is a variable the script sets as it runs, listed below | reads the trainers below, each of them required, since the player's gender and starter or a choice picks one |
| A trainer of the list | taken only where a command 40 of the file puts it in the variable |
| Any other such battle | counted, not read; its place is not clear |
| Common scripts' battles (2000 on) | not read |

### Trainers named by a variable

The list is `likely`, from `~/pt-explainer/out/variable-trainers.txt`, with every path walked. Scope from commit
1a094751 ("The list is the explainer's reading (variable-trainers.txt, likely)") and `kNamedBy` in pt_story.cpp.

| Place | Zone script file | Variable | Trainers | Picked by |
|---|---|---|---|---|
| Jubilife City | 2 | 0x8004 | 613-618 (the partner) | gender and starter |
| Veilstone City | 136 | 0x8004 | 621-626 (the partner) | gender and starter |
| Spear Pillar | 236 | 0x8004 | 607, 619, 620 (the partner) | starter |
| Pokemon Mansion | 454 | 0x8007 | 892, 893 | a choice |
| Fight Area | 201 | 0x8004 | 923-925 (the partner) | a choice |
| Battleground | 1101 | 0x4005 | 853-865 | variable 0x4001 |

## Trainers refused

A trainer is refused for itself as well as for its Pokémon.

| Case | Rule |
|---|---|
| The trainer itself | refused for a bag item play does not use, or for battle kind 2 (no trainer has both) |
| A multi battle's foe or partner with more than one Pokémon | played: its members come in as it falls (battle-doubles.md, Multi battles: a foe's replacement; the partner's replacement) |
| Two trainers who see the player with no companion, or a script's 229 with two | fight two of the player's (battle-doubles.md, Two single trainers) |
| Two who see the player beside the companion (a place whose script sets it, 353) | fight a multi battle beside it, which play brings together (battle-doubles.md, Command 229 under the companion) |
| The companion's places | counted whole, before it joins as well |

## Trainer AI

| Point | Rule |
|---|---|
| Counted as | `AI flags F: ...` |
| What is counted | for each party member, the trainer's choice under its flags against a plain target: the first refusal it meets |
| The plain target | a Turtwig with the member's level and stats but half its speed, so they never tie, and Tackle |
| Its ability | one ability, so no guess draws |
| Not seen | a refusal only some targets bring (a two-ability species, Wonder Guard, a type four times weak) |
| The companion | the trainer the script puts in variable 0x403F with command 40 (Cheryl, Mira, and two more) |
| The companion is counted as | `companion N`: its party, its being one Pokémon, and its AI |

## Not covered by the report

- Scripted wild battles (the Windworks' Drifloon, the legendaries).
- Double battles' own AI terms (flag 7's doubles part).
- What a battle refuses only as it plays (a move's path, a status, a switch).

## Pal Park

Commands 597 and 598 (moving the six Pokémon into the boxes, and the catching game's score) are never reached, and
`pt_story` does not count them. A save that holds six moved Pokémon is not played.

1. 597 and 598 are in the lobby's script 3 alone (zone 393, file 479).
2. The lobby's level script runs script 3 when variable 0x40F3 is 1.
3. Only the catching game's zone (251, file 273) sets 0x40F3 to 1 or 2.
4. The desk sends the player there only when 596 answers 1: six Pokémon waiting in save section 32.
5. Only a move from another game fills section 32 (script-commands/500-599.md, Command 596).
6. A PC has no second cartridge to move them from (design/pc.md, R6).

"Never reached, and `pt_story` does not count them" is `confirmed` by `tools/harness/story_palpark.py`:

| Check | Result |
|---|---|
| The house state warped into the lobby with 0x40F3 = 1 | runs 598 six times and 597 once, and leaves 0x40F3 at 0 |
| The same with 0x40F3 = 0 or 2 | neither runs |
| The scan of every script file | finds `40 0x40F3 1` in file 273 alone, zone 251's script file as the zone table reads in RAM |

## The order

| Place | Name | Badges |
|---|---|---|
| 1 | Twinleaf Town | 0 |
| 16 | Route 201 | 0 |
| 72 | Verity Lakefront | 0 |
| 76 | Lake Verity | 0 |
| 2 | Sandgem Town | 0 |
| 17 | Route 202 | 0 |
| 6 | Jubilife City | 0 |
| 93 | Trainers' School | 0 |
| 91 | Poketch Co. | 0 |
| 90 | Jubilife TV | 0 |
| 118 | Global Terminal | 0 |
| 18 | Route 203 | 0 |
| 59 | Oreburgh Gate | 0 |
| 8 | Oreburgh City | 0 |
| 46 | Oreburgh Mine | 0 |
| 94 | Mining Museum | 0 |
| 19 | Route 204 | 1 |
| 57 | Ravaged Path | 1 |
| 3 | Floaroma Town | 1 |
| 95 | Flower Shop | 1 |
| 58 | Floaroma Meadow | 1 |
| 47 | Valley Windworks | 1 |
| 20 | Route 205 | 1 |
| 48 | Eterna Forest | 1 |
| 9 | Eterna City | 1 |
| 96 | Cycle Shop | 1 |
| 122 | Galactic Eterna Building | 1 |
| 70 | Old Chateau | 2 |
| 26 | Route 211 | 2 |
| 50 | Mt. Coronet | 2 |
| 21 | Route 206 | 2 |
| 65 | Wayward Cave | 2 |
| 22 | Route 207 | 2 |
| 23 | Route 208 | 2 |
| 10 | Hearthome City | 2 |
| 56 | Amity Square | 2 |
| 97 | Contest Hall | 2 |
| 98 | Poffin House | 2 |
| 99 | Foreign Building | 2 |
| 24 | Route 209 | 2 |
| 4 | Solaceon Town | 2 |
| 100 | Day Care | 2 |
| 53 | Solaceon Ruins | 2 |
| 25 | Route 210 | 2 |
| 108 | Cafe | 2 |
| 30 | Route 215 | 2 |
| 12 | Veilstone City | 2 |
| 101 | Veilstone Store | 2 |
| 102 | Game Corner | 2 |
| 29 | Route 214 | 3 |
| 66 | Ruin Maniac Cave | 3 |
| 73 | Valor Lakefront | 3 |
| 109 | Grand Lake | 3 |
| 110 | Restaurant | 3 |
| 28 | Route 213 | 3 |
| 107 | Footstep House | 3 |
| 11 | Pastoria City | 3 |
| 52 | Great Marsh | 3 |
| 27 | Route 212 | 4 |
| 106 | Pokemon Mansion | 4 |
| 68 | Trophy Garden | 4 |
| 5 | Celestic Town | 4 |
| 33 | Route 218 | 5 |
| 7 | Canalave City | 5 |
| 103 | Canalave Library | 5 |
| 49 | Fuego Ironworks | 5 |
| 69 | Iron Island | 6 |
| 77 | Lake Valor | 6 |
| 88 | Valor Cavern | 6 |
| 87 | Verity Cavern | 6 |
| 31 | Route 216 | 6 |
| 32 | Route 217 | 6 |
| 74 | Acuity Lakefront | 6 |
| 14 | Snowpoint City | 6 |
| 78 | Lake Acuity | 7 |
| 89 | Acuity Cavern | 7 |
| 71 | Galactic HQ | 7 |
| 51 | Spear Pillar | 7 |
| 117 | Distortion World | 7 |
| 61 | Sendoff Spring | 7 |
| 62 | Turnback Cave | 7 |
| 67 | Maniac Tunnel | 7 |
| 34 | Route 219 | 7 |
| 35 | Route 220 | 7 |
| 36 | Route 221 | 7 |
| 55 | Pal Park | 7 |
| 60 | Fullmoon Island | 7 |
| 37 | Route 222 | 7 |
| 105 | Sunyshore Market | 7 |
| 104 | Vista Lighthouse | 7 |
| 13 | Sunyshore City | 7 |
| 38 | Route 223 | 8 |
| 54 | Victory Road | 8 |
| 15 | Pokemon League | 8 |
| 81 | Fight Area | 8 |
| 111 | Battle Park | 8 |
| 112 | Battle Frontier | 8 |
| 113 | Battle Factory | 8 |
| 114 | Battle Castle | 8 |
| 115 | Battle Arcade | 8 |
| 116 | Battle Hall | 8 |
| 80 | Battle Tower | 8 |
| 40 | Route 225 | 8 |
| 82 | Survival Area | 8 |
| 120 | Battleground | 8 |
| 41 | Route 226 | 8 |
| 42 | Route 227 | 8 |
| 84 | Stark Mountain | 8 |
| 43 | Route 228 | 8 |
| 44 | Route 229 | 8 |
| 83 | Resort Area | 8 |
| 119 | Villa | 8 |
| 45 | Route 230 | 8 |
| 39 | Route 224 | 8 |
| 64 | Snowpoint Temple | 8 |
| 79 | Newmoon Island | 8 |
| 75 | Spring Path | 8 |
| 63 | Flower Paradise | 8 |
| 85 | Seabreak Path | 8 |
| 86 | Hall of Origin | 8 |
| 123 | Iron Ruins | 8 |
| 124 | Iceberg Ruins | 8 |
| 125 | Rock Peak Ruins | 8 |
| 121 | Rotom's Room | 8 |
