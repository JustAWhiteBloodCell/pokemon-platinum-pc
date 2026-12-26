# Trainer sight

How a trainer sees the player on the field and walks up to them before a battle. Script 3928 drives it; its commands
are in [script-commands/100-199.md](script-commands/100-199.md) (182-185). The page does not record the ROM revision;
the runs start from the house state of `script_commands.py` and use the interpreter (`jit=False`).

## Runs

| Run | Where | Checks |
|---|---|---|
| `tools/harness/field_sight.py` | Route 202's first trainer (range 5, looking down) | The sight test |
| `tools/harness/map_block_sight.py` | Route 202's first trainer, and trainer 257 in the Canalave Gym | The player's height |
| `tools/harness/field_sight_companion.py` | Eterna Forest, between trainers 201 and 204 | Two at once |
| `tools/harness/field_sight_double.py` | The same two people with other trainers' scripts | Two at once, without the companion |
| `tools/harness/field_approach.py` | Route 202's first trainer; zone 385's event 4 | The approach, Hidden trainers |

## The sight test

What a row's evidence from `field_sight.py` states is `confirmed` by that run (Route 202's first trainer, range 5,
looking down). The rest is the explainer's reading (`likely`): the kinds, the pairing, the
blocking, and the order in the event pass.

**Who looks.** Event word 6 is the person's sight kind:

| Sight kind | Looks |
|---|---|
| 1, 4-8 | along its current facing |
| 2 | all four ways, up, down, left, right; the first that reaches the player counts |
| 0, 3 | does not look |

**Numbers.**

| Fact | Value |
|---|---|
| Range | event word 14, in tiles |
| Trainer id, script number below 5000 | script number − 2999 |
| Trainer id, script number from 5000 | script number − 4999 |
| Beaten flag | 0x550 + trainer id |

**When the player is seen.**

| Condition | Evidence |
|---|---|
| The player is 1 to the range tiles ahead, in the person's row or column | `field_sight.py`: seen from 5 tiles below, not from 6 or from beside its column |
| The player's tile is the one the game keeps for the player, which a step moves as it begins | `field_sight.py`: a walk onto its column is seen 2 frames after the player's next tile changes, before the walk ends |
| Every tile between lets the person step on, and the player's tile too, but for the player (Blocking below) | |
| The player's height and the person's, each counted in half tiles (records' +0x68), differ by at most 1 | `map_block_sight.py`: table below |
| The person's beaten flag is clear | `field_sight.py`: not seen with its beaten flag set |

**The player's height.** `confirmed` by `tools/harness/map_block_sight.py`, the player's height written and the trainer
turned to the player's column:

| Place | Player over the trainer, tiles | Seen |
|---|---|---|
| Route 202, trainer 1 | −0.5, 0, 0.5 | yes |
| Route 202, trainer 1 | −1, 1, 2, 5, 20 | no |
| Canalave Gym, trainer 257 | 0 | yes |
| Canalave Gym, trainer 257 | 1, 2, 5, 9, 10, 20 | no |

- The 16.16 height (+0x74) alone, 0.5 to 5 tiles up, changes nothing; the count of half tiles alone does.
- The Canalave Gym's wall grids (map-blocks.md) do not matter: seen at 0 with the ground floor's grid blocked between,
  not seen at 20 with floor 2's opened.
- Not measured: which height counts within a step up or down stairs. Ours takes the one the step began at.

**Blocking.** A tile lets the person step on when all of these hold:

| Test | Passes when |
|---|---|
| Permission word | bit 15 is clear |
| Behaviour | not 0xFF |
| Walls | no wall on the side the person enters by (table below) |
| Height | ground within 0x14000 (1.25 tiles) of the trainer's height |
| People | no other person on it |

| Going | Blocked by |
|---|---|
| up | a south wall, 0x33, 0x36, 0x37 or 0x49 |
| down | north, 0x32, 0x34, 0x35, 0x49 |
| left | east, 0x30, 0x34, 0x36, 0x4A |
| right | west, 0x31, 0x35, 0x37, 0x4A |

- Warps and ledges do not count.
- Not copied: behaviour 0x59 blocks too where the height lookup gives a second layer.

**Who is taken.**

1. People are tried in order.
2. The first who sees the player and whose beaten flag is clear is taken.
3. It fills the script's two approach records and starts script 3928, which drives the walk
   (script-commands/100-199.md, Commands 182-185).

**Two at once.** A pair is possible with two party members able to fight, or with the companion (flag 0x961).

| Case | Taken | Kind |
|---|---|---|
| Pair possible; first a single trainer, and a second trainer sees the player | the second too, even one person of a double trainer | 2 |
| Pair possible; a double trainer (its data's battle kind not 0) | its partner too: the first other person with the same trainer and sight kind 1 or 2, with the first's direction and distance | 1 |
| No pair possible; a double trainer | nobody is seen | |
| Alone | | 0 |

`confirmed` beside the companion by `tools/harness/field_sight_companion.py`: in Eterna Forest between 201 and 204,
both are seen (two sightings) and the battle is a multi one beside Cheryl; with 204 beaten, one (battle-doubles.md,
Command 229 under the companion).

`confirmed` without the companion by `tools/harness/field_sight_double.py`, with one and with two Pokémon able to
fight. 47 is a single trainer; 55 is a double one, with two people and no line of kind 0:

| In sight, in order | One able | Two able |
|---|---|---|
| 47 | 47 alone | 47 alone |
| One person of 55 | nobody | both of 55's people walk up, lines 3 and 7, one double battle (type 3) |
| Both people of 55 | nobody | the same |
| 47, then a person of 55 | 47 alone | both walk up, 47's line 0, then 55's, which is empty; a battle against two trainers (0x13), 47 and 55 |
| A person of 55, then 47 | nobody | 55's double battle; 47 stays out |

Three places of the ROM have people who can come to this, by their ranges, walls not counted: on Route 209 (zone 356)
trainers 48 and 55, and 49 and 294; in zone 363 trainers 66 and 75. In each the single trainer comes first.

**When.** In the field's event pass, after the level script rows and before talking, signs, warps and step triggers.

## The approach

Command 182 starts a trainer's walk to the player; 183 is polled until it ends. Frames from 182's handler (F):

| From | What |
|---|---|
| F+1 | The trainer stops its own movement and faces the player |
| F+3 to F+77 | The "!" over it: a 7-update hop and a 30-update hold, its updates every other frame |
| F+77 to F+137 | A pause (30 counts, every other frame) |
| F+141 | Its first step; distance − 1 steps of 16 frames, so it stops beside the player. Distance 1: none |
| F+155 + 16 a step | The player turns to face it (only slot 0's trainer, or either of two single trainers), and the walk is over |

The trainer's movement code is then 0. `confirmed` for distance 3 and 1 on Route 202 by
`tools/harness/field_approach.py`, which logs the approach task's state word, the trainer's next tile and the player's
facing.

The explainer's reading (`likely`):
- the states between;
- the 8-frame pause before the turn;
- kind 1's partner walking together with its own "!".

Nothing is drawn, saved or drawn at random but the trainer's beaten flag after a win.

### The mark

The explainer's reading (`likely`); the times agree with the harness's F+3 to F+77 above.

| Fact | Value |
|---|---|
| Model | 85 of `data/mmodel/fldeff.narc` |
| Textures | that archive's texture set 4 |
| Place | 32 pixels over the trainer's drawn feet and 1 pixel south, every frame, so it follows the trainer |
| Hop | lifts it 6, 10, 12, 12, 10, 6 and 0 pixels, a height each update (two frames) |
| Hold | 30 updates after the hop |

Play draws it so on Route 202's first trainer (looked at in a picture, not compared with the game's).

### Hidden trainers

A trainer whose movement code is 0x33-0x36 (11 in the ROM, all looking four ways with range 1) is drawn 32 pixels
under its tile until it sees the player (its record's draw height, +0x80, is −0x20000). Its approach has no "!".

| Frame | What |
|---|---|
| F+1 | It faces the player and starts movement action 0x65 |
| F+3 | Its draw height is 0 |
| then each two frames | 0x4000, 0x8000, 0xB000, 0xC000, 0xB000, 0x9000, 0x6000 (a hop up to 12 pixels) |
| F+19 | Draw height 0 again; the pause starts (not F+77) |
| F+97 | The player turns: the rest is 58 frames sooner |

Its movement code is 0 after, so it stays out. `confirmed` on zone 385's event 4 (code 0x33) from below and above by
`tools/harness/field_approach.py`.

The explainer's reading (`likely`):
- a cover, model 103 + (code − 0x33) of `fldeff.narc` with its own textures, sits on the tile while it is hidden and
  goes as it rises;
- another effect (model 107, texture 12) plays as it rises (`guess`: a puff of smoke).

Play draws the cover until F+3 and the depth and hop of `sim::riseOf`; zone 385's cover is a mound of snow (looked at
in a picture).

## In the engine

| Part | Code |
|---|---|
| The test | `sim::FieldWorld::sight` |
| A sighting's records | `ScriptState::sightings` (the script's approach records); script 3928 starts |
| The walk 182 starts | `sim::startApproach` and `sim::playApproaches`, on `FieldState::approaches` (saved); each record whose walk ended is marked |
| A hidden trainer's rise and cover | `sim::riseOf`, `sim::coverOf` |
| The "!" | `apps::markHop` |

Play runs the test on the field's idle frames after the level script rows and before talking, with two able party
members or the companion for pairs and the trainer's data for doubles. Play draws the "!", the cover, and the depth
and hop. A play test walks Route 202's first trainer up.

Not copied (O204): the effect as a hidden trainer rises, behaviour 0x59's layer case, and the frame of a sighting
during a step is not compared with the game's.
