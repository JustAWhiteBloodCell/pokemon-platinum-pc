# The story walk

`pt_walk_story` plays the story from a new game by a list of goals, without a window, to show how far it can be played
through. `src/apps/story_walk*`, `src/apps/story_goals*`, the list in `tools/story/goals.txt`.

    pt_walk_story ROM --seed N [--until STRETCH] [--keep DIR] [--from FILE --goal K]

## What counts

- **One seed a run.** `--seed` is the field generator's state at the new game. Nothing writes the generator after that,
  and each report names its seed. The same seed gives the same run.
- **Several seeds.** One seed proves that seed. A stretch is reported as "N of 5 seeds"; a stop on any of them is a
  fault, reported with its seed and step.
- **No help.** The walk changes the game only by steps, A, choices in battles, answers to screens and items in the bag.
  No foe is made weak, and no repel, item or flag is given.
- **Played and clean.** A stretch is played when its goals are met. It is clean when nothing in it was passed over by a
  simpler way: a battle rule not measured (battle-engine.md, Playing on), a script dropped, a screen closed at once.
  The report lists each with its zone. Clean says only what the engine reports of itself. It does not cover a fault the
  engine does not know of, the drawn screens and their keys (battles and screens are answered through `Game`'s calls),
  or how anything looks: no picture is compared with the game's.
- **Not the game's draws.** The engine's generator does not go in step with the game's (O39). A run shows that ours goes
  on, not that it does what the game does with the same keys.

## Result

2026-12-25, seeds 1 to 5, each one run from a new game to Eterna City, on engine commit 84668807 with this page's
commit's walker and list. Not run again on 69196748, the commit below this one: between the two only drawing changed.

| Stretches | Reached | Places entered | Played | Clean |
|---|---|---|---|---|
| 1 to 7 | the first badge, then the double battle back in Jubilife City | 12 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 8 | Route 204, the Ravaged Path, Floaroma Town | 15 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 9 | Floaroma Meadow, the Valley Windworks, Route 205 | 18 of 124 | 5 of 5 seeds | 1 of 5 seeds |
| 10 | Eterna Forest, Eterna City | 20 of 124 | 5 of 5 seeds | 0 of 5 seeds |

| Seed | Battles | Lost | Trips to the nurse | Wild Pokémon met (the gate's average) | Time |
|---|---|---|---|---|---|
| 1 | 134 | 2 | 10 | 113 (110.3) | 132 s |
| 2 | 159 | 3 | 12 | 133 (120.3) | 203 s |
| 3 | 139 | 4 | 13 | 112 (106.7) | 244 s |
| 4 | 133 | 1 | 11 | 109 (116.6) | 212 s |
| 5 | 126 | 3 | 12 | 103 (99.5) | 175 s |

What was passed over, two battle rules not measured. The first is measured and played since (battle.md, Abilities at an
added chance); the tables are from before that, and change when the five seeds have run again:

- **A flinch chance at Shield Dust or Inner Focus:** the Valley Windworks (zone 201, seeds 2 to 5), Eterna Forest (zone
  203, seeds 2 to 5), and Route 204 (zone 346, seeds 1 and 2), when they went back there to train.
- **A double battle's side out at the turn's end:** Eterna Forest (zone 203, seeds 2 and 5).

Places are those of [the story's order](../re/story-order.md), 124 in all. One counts when every seed's walk entered one
of its zones and met every goal of the list up to there; the report prints their ids. It does not mean that all of the
place was seen: the list goes only where the story leads. Passed by so far: Poketch Co., Jubilife TV, the Global
Terminal, the Mining Museum and the Flower Shop.

`pt_play --new-game --state FILE --picture OUT.ppm` draws a state that `--keep` left.

## Ways

A second game, the scout, takes a copy of the state and tries each direction from each tile it can stand on, by play's
own rules. The walk then follows the way found and searches again when a battle or a scene moved the player. The scout's
states are thrown away. It draws from a generator of its own, put back before each step it tries, never from the real
game's to come. So a way is picked by the ground alone, and the walk meets what its seed gives.

The report counts the steps on tiles that meet wild Pokémon, the battles they began, and how many the engine's encounter
gate gives on average for the same steps. The two should be about equal.

A step that starts a script ends a way. If no way leads to the goal, the walk goes into the nearest script, as a player
walks into a scene, and searches again: first one it has entered least often from its tile, then the nearest. The nearest
alone went to and fro at Eterna Forest's entrance, where the companion joins and leaves. Before a script it breaks a rock
in the way, if a member knows Rock Smash. Each zone it sees behind an edge or a warp is remembered, so that it finds its
way back from where a lost battle wakes it.

## Battles

The move with the highest power × accuracy × same-type bonus × type chart × the user's attack, from the first able
member. It uses what a player sees: not the foe's stats, and no turn is tried on a copy first. Under a third of the
party's HP a wild battle is run from, and the walk goes to the nurse. After a loss it trains two levels in the grass
named last and heals. Both times it walks back to the zone it was in and plays the goal again. A new move takes the
place of the weakest if it is better; moves the way needs (Cut, Rock Smash and so on) are kept.

## The goal list

`stretch` begins a stretch; they are counted from 1. `goal` begins a goal, with the conditions that end it: `flag N`,
`var ID LEAST`, `beat TRAINER`, `badge BIT`, `zone N`, `party COUNT`. Without one, the end of its orders ends it.

| Order | Does |
|---|---|
| `to ZONE` | goes there |
| `at X Z [WAY]` | goes to the tile, then a step `u`, `d`, `l` or `r` |
| `press`, `talk PERSON`, `wait FRAMES` | A; to a person and A; stands |
| `heal`, `train LEVEL` | to the nurse; in the grass until the leader has the level |
| `nurse ZONE X Z WAY`, `grass ZONE X Z WAY` | where these are from now on |
| `teach ITEM MEMBER SLOT` | a TM or HM from the bag |

Numbers only, no text of the game.

## Limits

Battles and screens are answered through `Game`'s calls, not through the drawn screens and their keys, so a fault of a
screen does not show here. A choice box takes its first answer, SHIFT's question a no. A shop is closed with nothing
bought, which the report lists, so there are no bought Potions or Balls.
