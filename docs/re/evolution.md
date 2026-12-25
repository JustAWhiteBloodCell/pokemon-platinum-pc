# Evolution after a battle

Which member evolves when a battle ends or an item is used, what the change writes, how B stops it, and the scene's
times. Platinum US rev 0; the runs use the interpreter and start from the state their tool names under Runs.

Code: `src/sim/evolution.*` is the rule, `src/apps/evolution_game.cpp` its place in play, `src/apps/evolution_screen.*`
the scene ([design](../design/evolution.md)). The explainer session said where to look
(`~/pt-explainer/out/battle-menu-gaps.txt`, section 1, `evolution-followups.txt` and `evolution-scene-art.txt`);
every claim rests on a harness run unless its row names the explainer.

## Runs

| Tool | Start | What it does |
|---|---|---|
| `tools/harness/evolution_battle.py` | `two-wild-interp.dst` | puts a Pokémon one point of experience short of a level in the party's first place, wins a wild battle, and reads the party, the bag and the Pokédex after it |
| `tools/harness/evolution_items.py` | `grass-jit.dst` | uses an item from the field bag on the first member ([By an item](#by-an-item)) |

Every case of `evolution_battle.py` gives what its line expects. `tests/evolution_test.cpp` replays 34 of them from
the ROM's data (`PT_ROM`): **34 of 34 the same** species, and the same stats and ability where the test lists them.

## When it is checked

| Rule | Confidence | Evidence |
|---|---|---|
| Each member that gained a level in the battle is checked once, the lowest place first | `confirmed` | |
| A member that gained no level is not checked | `confirmed` | |
| After a lost battle nobody is checked | `confirmed` | a level gained from a trainer's first Pokémon, then a loss |
| One member's change and moves end before the next member is checked | `likely` | explainer |
| An egg is never checked | `likely` | explainer |
| A member that holds an item of hold effect 0x40 (229) is checked and has no evolution | `confirmed` | |
| A stopped evolution is asked again only at the member's next level | `likely` | explainer |

## The methods

The species' seven entries (species.md, Evolutions) are tried in stored order; the first that holds wins
(`confirmed`: 133 with friendship for 196 in the zone of 470 becomes 470). "The level" means the member's level is at
or above the parameter.

| Method | Holds when | Confidence |
|---|---|---|
| 1 | friendship 220 or more | `confirmed`: 219 no, 220 yes |
| 2 | friendship 220 or more, by day | `confirmed` at hours 3, 4, 19 and 20 |
| 3 | friendship 220 or more, by night | `confirmed` at hours 3, 4, 19 and 20 |
| 4 | the level | `confirmed`: one level below no |
| 5 | never here: by trade ([By a trade](#by-a-trade)) | `confirmed` (64 at level 40) |
| 6 | never here: by trade with an item ([By a trade](#by-a-trade)) | `likely` |
| 7 | never here: the parameter's item is used on it ([By an item](#by-an-item)) | `confirmed` |
| 8 | the level, and Attack above Defence | `confirmed` |
| 9 | the level, and Attack equal to Defence | `confirmed` |
| 10 | the level, and Attack below Defence | `confirmed` |
| 11 | the level, and the personality's high half mod 10 below 5 | `confirmed`: 4, 5, 14 and 19 |
| 12 | the level, and the personality's high half mod 10 is 5 or more | `confirmed`: 4, 5, 14 and 19 |
| 13 | the level; a copy is left too ([The copy](#the-copy)) | `confirmed` |
| 14 | never by itself: the copy's species | `confirmed` |
| 15 | beauty at or above the parameter | `confirmed`: 169 no, 170 yes |
| 16 | never here: the parameter's item is used on it, on a male ([By an item](#by-an-item)) | `confirmed` |
| 17 | never here: the parameter's item is used on it, on a female ([By an item](#by-an-item)) | `confirmed` |
| 18 | it holds the parameter's item, by day; the item is used up | `confirmed` |
| 19 | it holds the parameter's item, by night; the item is used up | `confirmed` |
| 20 | it knows the parameter's move | `confirmed` |
| 21 | a member of the parameter's species is in the party | `confirmed` |
| 22 | the level, and it is male | `confirmed` |
| 23 | the level, and it is female | `confirmed` |
| 24 | the zone's value is 24 ([The place](#the-place)) | `confirmed` |
| 25 | the zone's value is 25 | `confirmed` |
| 26 | the zone's value is 26 | `confirmed` |

Night is from 20:00 to 3:59.

### The place

The zone's value comes from 21 pairs of u16 (zone, value) at 0x020E5FC8. A zone that is not there has the value 0.
`confirmed`, with the zone set as the battle starts:

| Zone | Value |
|---|---|
| 207 | 24 |
| 208 | 24 |
| 203 | 25 |
| 385 | 26 |
| 342 | none |
| 343 | none |

### Random numbers

The check and the scene draw nothing from the field's generator, and the Mersenne generator's table stays the same.
`confirmed`: every write to both watched from the scene's start to the field's return, in a level evolution and in
one with moves.

## By an item

`tools/harness/evolution_items.py` uses an item from the field bag on the first member. `confirmed`, 13 cases:

| Fact | Cases |
|---|---|
| The parameter's item brings methods 7, 16 and 17 | 25 with item 83; 133 with 84; 281 with 109 only as a male; 361 with 109 only as a female |
| Another item, or the other gender, does nothing, and the item is kept | |
| A held item of hold effect 0x40 does not prevent methods 7, 16 and 17 | |
| B does not stop methods 7, 16 and 17 | |
| One item is used up | |
| The new species' moves of the member's level are offered as after a battle | 478 at level 19 learns 109 |
| A level from item 50 is checked as one from a battle is | 387 evolves at 18 and not at 17 |
| After item 50, hold effect 0x40 prevents the evolution | |
| After item 50, B stops it; the level stays and the item is used up | |

## By a trade

`likely`, explainer; not run:

| Fact |
|---|
| Method 5 holds after a trade, always |
| Method 6 holds after a trade when the Pokémon holds the parameter's item |
| The entries are tested in stored order |
| A held item of hold effect 0x40 prevents both, but for species 64 |

A trade with a person in the game never makes the check (`likely`, explainer), so none of these can be seen without
link play (O261).

## What the change writes

`confirmed` in the party entry after the battle, unless a row says otherwise:

| Field | After the change |
|---|---|
| Species | the new species |
| Stats, types | the new species' |
| Ability | the new species' first or second, by the personality's lowest bit: 404's is 79 for an even one and 22 for an odd one |
| HP | rises by as much as the maximum HP does |
| Name | the new species' name, unless the player gave a nickname, which stays |
| Pokédex | the caught and seen bits of the new species |
| Friendship, experience, moves | stay |
| Held item | stays; methods 18 and 19 use it up, after the moves |
| Status | stays (`likely`, explainer) |

### The moves

The battle has offered the old species' moves of the level before. Then:

1. The new species' moves of exactly the member's level are offered, in the learnset's order (`confirmed`).
2. One it knows is passed over (`confirmed`).
3. A free slot takes the move with its full PP (`confirmed`).
4. With four moves the game asks which to forget; the new move takes that place with full PP (`confirmed`: 6 at
   level 36, the first place).
5. After a refusal the next move of the level comes (`likely`, explainer).

### The copy

After method 13, if the party has room and the bag has a Poké Ball (item 4), species 292 joins as the last member and
one ball is used (`confirmed`).

| Case | Result |
|---|---|
| No ball | no copy |
| Six members | no copy, no ball used, 292 not in the Pokédex |

| The copy's | Value |
|---|---|
| Personality, trainer, experience, friendship, level, moves with their PP | the evolved member's |
| Species, ability, genderless bits | its own |
| HP | 1 of 1, at any level |
| Item, status, nickname | none |
| Ball | a Poké Ball |
| Pokédex | gets its bits |

The evolved member keeps its item and its nickname.

## B

The first message's page is pressed at frame 58 of the scene. `confirmed`:

| Rule | Evidence |
|---|---|
| A new press of B stops the change from 248 to 640 frames after the scene's start | stopped at 248, 250, 280, 400, 600, 610, 620, 630 and 640; not at 120, 240, 242, 244, 246, 650 and 850 |
| B held from before does not stop it | |
| When stopped, nothing is written: the species, item, moves and ball stay | |

## The scene

Messages are in bank 368. Buffer 0 holds the name, and buffer 1 the new species or the move.

| Entry | When |
|---|---|
| 916 | first; it waits for a press |
| 917 | the change begins |
| 918 | the change is done |
| 919 | B stopped it |
| 4 | a move is learnt |
| 1193 | the move |
| 1194 | the four moves known |
| 1195 | the question with YES and NO |
| 1196 | which move is forgotten |
| 1197 | after NO: whether it gives up the move |
| 1198 | after NO: it did not learn it |
| 1199, 1200, 1201, 1202 | the move is forgotten and the new one learnt |

### Times

Frames after the scene's start, with the first message's page pressed at 58 (`confirmed` by the calls of the sound
routines, for 387 to 388):

| Frame | What |
|---|---|
| 0 | music 1127 goes on |
| 92 | the old species' cry, 34 frames after the press |
| 126 | music 1141 |
| 167 | sound 1529: the lights gather and the Pokémon turns white |
| 177 | sound 1529 for species 4, whose cry is longer |
| 246 | sound 1530: the two species take turns. B counts from here |
| 648 | sound 1531: the new species stays |
| 708 | sound 1532: the colours come back |
| 882 | the new species' cry |
| 1198 | the last message's page is pressed |
| 1382 | the field's music |

Stopped by B at 275:

| Frame | What |
|---|---|
| 276 | the music stops |
| 324 | the old species' cry |
| 140 frames after the last press | the field's music |

| Sound | When |
|---|---|
| 1500 | a page's press |
| 1501 | the choice of a move |
| 1510 | the forgetting |

### Pictures

`likely`, explainer, and seen in the runs' pictures; not compared pixel by pixel:

| Part | What |
|---|---|
| Backdrop | the hatch scene's: `demo/egg/data/egg_data.narc` members 0 (tiles), 1 (screen) and 8 (colours) |
| Pokémon | both are the battle's front sprites, with their middle at (128, 80) |
| White | the Pokémon turn white before the change |
| Bars | two bars close in over the backdrop and the Pokémon until only lines 40 to 119 show, 2 lines an update at each side |
| Turns | the sprite in front shrinks to nothing as the other grows to full size |
| Scale | 0x100 is full size; the step starts at 8 an update and doubles, up to 0x40, each time the old species is back at full size |
| End | the backdrop goes white and comes back |
| Move to forget | chosen on the summary's move page |
| Lights | the particles of `demo/shinka/data/particle/shinka_demo_particle.narc` member 0 |

### In play

The engine's scene and its place between the battle and the field: [design](../design/evolution.md).

## The saved entry

An evolved member's saved entry (saves.md, Party entry) changes in the fields above only.

| Fact (`confirmed`) |
|---|
| The entry's nickname bit stays clear when the name follows the species |
| The copy's entry has ball 4, no markings and its three ribbon words 0, though the evolved member keeps its own |

## Open points

- How the lights of the scene are made random is not known.
