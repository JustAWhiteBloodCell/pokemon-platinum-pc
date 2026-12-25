# Evolution after a battle

Which member evolves when a battle ends, what the change writes, how B stops it, and the scene's times. Engine:
`src/sim/evolution.*` is the rule, `src/apps/evolution_game.cpp` its place in play, `src/apps/evolution_screen.*` the
scene ([design](../design/evolution.md)). Platinum US rev 0.

Where to look came from the explainer session (`~/pt-explainer/out/battle-menu-gaps.txt`, section 1,
`evolution-followups.txt` and `evolution-scene-art.txt`). The claims below rest on harness runs unless they say
otherwise.

**Runs.** `tools/harness/evolution_battle.py` puts a Pokémon one point of experience short of a level in the party's
first place, wins a wild battle and reads the party, the bag and the Pokédex after it. Every case gives what its line
expects. `tests/evolution_test.cpp` replays 34 of them from the ROM's data (`PT_ROM`): **34 of 34 the same** species,
and the same stats and ability where the test lists them.

## When it is checked

- Once for each member that gained a level in the battle, the lowest place first (`confirmed`). A member that gained
  none is not checked (`confirmed`).
- After a lost battle nobody is checked (`confirmed`: a level gained from a trainer's first Pokémon, then a loss).
- One member's change and moves end before the next is checked (`likely`, explainer).
- An egg is never checked (`likely`, explainer).
- A member that holds an item of hold effect 0x40 (229) is checked and has no evolution (`confirmed`).
- A stopped evolution is asked again only at the member's next level (`likely`, explainer).

## The methods

The species' seven entries (species.md, Evolutions) are tried in stored order; the first that holds wins
(`confirmed`: 133 with friendship for 196 in the zone of 470 becomes 470). "Level" means at or above the parameter.

| Method | Holds when | Confidence |
|---|---|---|
| 1 | friendship 220 or more | `confirmed`: 219 no, 220 yes |
| 2, 3 | the same, by day; by night. Night is from 20:00 to 3:59 | `confirmed` at hours 3, 4, 19 and 20 |
| 4 | the level | `confirmed`: one level below no |
| 5, 6 | never here: by trade, by trade with an item | `confirmed` for 5 (64 at level 40), else `likely` |
| 7, 16, 17 | never here: the parameter's item is used on it; on a male; on a female (By an item) | `confirmed` |
| 8, 9, 10 | the level, and Attack above, equal to, below Defence | `confirmed` |
| 11, 12 | the level, and the personality's high half mod 10 below 5; 5 or more | `confirmed`: 4, 5, 14 and 19 |
| 13 | the level; a copy is left too (The copy) | `confirmed` |
| 14 | never by itself: the copy's species | `confirmed` |
| 15 | beauty at or above the parameter | `confirmed`: 169 no, 170 yes |
| 18, 19 | it holds the parameter's item, by day; by night. The item is used up | `confirmed` |
| 20 | it knows the parameter's move | `confirmed` |
| 21 | a member of the parameter's species is in the party | `confirmed` |
| 22, 23 | the level, and it is male; female | `confirmed` |
| 24, 25, 26 | the zone's value is the method's number | `confirmed` |

**The zone's value** comes from 21 pairs of u16 (zone, value) at 0x020E5FC8. A zone that is not there has the value 0.
`confirmed`: with the zone set as the battle starts, zones 207 and 208 give 24, 203 gives 25 and 385 gives 26; 342 and
343 give none.

The check and the scene draw nothing from the field's generator, and the Mersenne generator's table stays the same
(`confirmed`: every write to both watched from the scene's start to the field's return, a level evolution and one with
moves). How the lights of the scene are made random is not known.

## By an item

`tools/harness/evolution_items.py` uses an item from the field bag on the first member (`confirmed`, 13 cases):

- The parameter's item brings methods 7, 16 and 17: 25 with item 83, 133 with 84, 281 with 109 only as a male and 361
  with 109 only as a female. Another item, or the other gender, does nothing, and the item is kept.
- A held item of hold effect 0x40 does not prevent these, and B does not stop them.
- One item is used up. The new species' moves of the member's level are offered as after a battle: 478 at level 19
  learns 109.
- A level from item 50 is checked as one from a battle is: 387 evolves at 18 and not at 17, not with hold effect
  0x40, and B stops it; the level stays and the item is used up.

## By a trade

Methods 5 and 6 hold after a trade: 5 always, 6 when the Pokémon holds the parameter's item. The entries are tested
in stored order, and a held item of hold effect 0x40 prevents both, but for species 64 (`likely`, explainer; not run).
A trade with a person in the game never makes the check (`likely`, explainer), so none of these can be seen without
link play (O261).

## What the change writes

`confirmed` in the party entry after the battle, unless a line says otherwise:

- The species, and the new species' stats, types and ability. The ability is the first or the second by the
  personality's lowest bit: 404's is 79 for an even one and 22 for an odd one.
- HP rises by as much as the maximum HP does.
- The name becomes the new species' name, unless the player gave a nickname, which stays.
- The Pokédex's caught and seen bits of the new species.
- Friendship, experience, moves and the held item stay (methods 18 and 19 use the item up, after the moves). The
  status stays too (`likely`, explainer).

**The moves.** The new species' moves of exactly the member's level are offered, in the learnset's order. One it knows
is passed over, and a free slot takes the move with its full PP (`confirmed`). With four moves the game asks which to
forget; the new move takes that place with full PP (`confirmed`: 6 at level 36, the first place). After a refusal the
next move of the level comes (`likely`, explainer). The battle has offered the old species' moves of the level before.

**The copy.** After method 13, if the party has room and the bag has a Poké Ball (item 4), species 292 joins as the
last member and one ball is used (`confirmed`; no ball: none; six members: none, no ball used, 292 not in the
Pokédex). It has the evolved member's personality, trainer, experience, friendship, level and moves with their PP. Its
own are its species, ability and genderless bits; 1 HP of 1 at any level; no item, status or nickname; and a Poké Ball
as its ball. The Pokédex gets its bits. The evolved member keeps its item and its nickname.

## B

A new press of B stops the change from 248 to 640 frames after the scene's start (`confirmed`: stopped at 248, 250,
280, 400, 600, 610, 620, 630 and 640; not at 120, 240, 242, 244, 246, 650 and 850). This is with the first message's
page pressed at frame 58. B held from before does not stop it (`confirmed`). When stopped, nothing is written: the
species, item, moves and ball stay (`confirmed`).

## The scene

Messages are in bank 368. Buffer 0 holds the name and buffer 1 the new species, or the move.

| Entry | When |
|---|---|
| 916 | first; it waits for a press |
| 917 | the change begins |
| 918 | the change is done |
| 919 | B stopped it |
| 4 | a move is learnt |
| 1193, 1194, 1195 | the move, the four moves known, the question with YES and NO |
| 1196 | which move is forgotten |
| 1197, 1198 | after NO: whether it gives up the move; it did not learn it |
| 1199, 1200, 1201, 1202 | the move is forgotten and the new one learnt |

**Times**, in frames after the scene's start, with the first message's page pressed at 58 (`confirmed` by the calls of
the sound routines, for 387 to 388):

| Frame | What |
|---|---|
| 0 | music 1127 goes on |
| 92 | the old species' cry, 34 after the press |
| 126 | music 1141 |
| 167 | sound 1529: the lights gather and the Pokémon turns white (177 for 4, whose cry is longer) |
| 246 | sound 1530: the two species take turns. B counts from here |
| 648 | sound 1531: the new species stays |
| 708 | sound 1532: the colours come back |
| 882 | the new species' cry |
| 1198 | the last message's page is pressed |
| 1382 | the field's music |

Stopped by B at 275: the music stops at 276, the old species' cry is at 324, and the field's music comes 140 frames
after the last press. A page's press has sound 1500; the choice of a move 1501; and the forgetting 1510.

**Pictures** (`likely`, explainer, and seen in the runs' pictures; not compared pixel by pixel): the backdrop is the
hatch scene's, `demo/egg/data/egg_data.narc` members 0 (tiles), 1 (screen) and 8 (colours). Both Pokémon are the battle's front
sprites with their middle at (128, 80). They turn white before the change. Two bars close in over the backdrop and
the Pokémon until only lines 40 to 119 show, 2 lines an update at each side. The sprites then take turns: the one in
front shrinks to nothing as the other grows to full size. The step of their scale (0x100 is full size) starts at 8 an
update and doubles, up to 0x40, each time the old species is back at full size. At the end the backdrop goes white
and comes back. The move to forget is chosen on the summary's move page.
The lights are the particles of `demo/shinka/data/particle/shinka_demo_particle.narc` member 0.

## The saved entry

An evolved member's saved entry (saves.md, Party entry) changes in the fields above only. The entry's nickname bit
stays clear when the name follows the species (`confirmed`). The copy's entry has
ball 4, no markings and its three ribbon words 0, though the evolved member keeps its own (`confirmed`).
