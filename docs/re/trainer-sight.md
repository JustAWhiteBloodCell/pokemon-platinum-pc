# Trainer sight

How a trainer sees the player on the field and walks up to them before a battle. Script 3928 drives it; its commands
are in [script-commands/100-199.md](script-commands/100-199.md) (182-185).

## The sight test

A person whose event word 6 (its sight kind) is 1 or 4-8 looks along its current facing; 2 looks all four ways, up,
down, left, right, and the first that reaches the player counts; 0 and 3 do not look. Event word 14 is the range in
tiles. The script number gives the trainer id: less 2999 below 5000, less 4999 from 5000. The player is seen 1 to the
range tiles ahead in the person's row or column, on the tile the game keeps for the player, which a step moves as it
begins. Every tile between must let the person step on, and the player's tile too, but for the player: not bit 15
of the permission word, not behaviour 0xFF, no wall on the side it enters by (going up: a south wall, 0x33, 0x36,
0x37 or 0x49; down: north, 0x32, 0x34, 0x35, 0x49; left: east, 0x30, 0x34, 0x36, 0x4A; right: west, 0x31, 0x35,
0x37, 0x4A), ground within 0x14000 (1.25 tiles) of the trainer's height, and no other person. Warps and ledges do
not count. The player's height is not compared. People are tried in order; the first
who sees the player and whose flag 0x550 + trainer id (beaten) is clear is taken. It fills the script's two approach
records and starts script 3928, which drives the walk (script-commands/100-199.md, Commands 182-185).

- Two at once: with two party members able to fight, or the companion (flag 0x961), a second single trainer who sees
  the player is taken too (kind 2). A double trainer (its data's battle kind not 0) needs that; then its partner,
  the first other person with the same trainer and sight kind 1 or 2, comes with the first's direction and distance
  (kind 1). Without it nobody is seen. Alone: kind 0. `confirmed` beside the companion by
  `tools/harness/field_sight_companion.py`: in Eterna Forest between 201 and 204, both are seen (two sightings) and
  the battle is a multi one beside Cheryl; with 204 beaten, one (battle-doubles.md, Command 229 under the companion).
- When: in the field's event pass, after the level script rows and before talking, signs, warps and step triggers.

`confirmed` by `tools/harness/field_sight.py` on Route 202's first trainer (range 5, looking down): seen from 5 tiles
below, not from 6 or from beside its column, nor with its beaten flag set; and a walk onto its column is seen 2
frames after the player's next tile changes, before the walk ends. The rest is the explainer's reading (`likely`):
the kinds, the pairing, the blocking, and the order in the event pass. Not copied: behaviour 0x59 blocks too where
the height lookup gives a second layer. 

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
facing. The explainer's reading (`likely`): the states between, the 8-frame pause before the turn, kind 1's partner
walking together with its own "!". Nothing is drawn, saved or drawn at random but the trainer's beaten flag after a win.

### The mark

The "!" is model 85 of `data/mmodel/fldeff.narc` wearing that archive's texture set 4, placed 32 pixels over the
trainer's drawn feet and 1 pixel south, every frame, so it follows the trainer. Its hop lifts it 6, 10, 12, 12, 10, 6
and 0 pixels, a height each update (two frames), then it holds 30 updates. The explainer's reading (`likely`); the
times agree with the harness's F+3 to F+77 above. Play draws it so on Route 202's first trainer (looked at in a
picture, not compared with the game's).

### Hidden trainers

A trainer whose movement code is 0x33-0x36 (11 in the ROM, all looking four ways with range 1) is drawn 32 pixels
under its tile until it sees the player (its record's draw height, +0x80, is −0x20000). Its approach has no "!": at
F+1 it faces the player and starts movement action 0x65; at F+3 its draw height is 0, then each two frames 0x4000,
0x8000, 0xB000, 0xC000, 0xB000, 0x9000, 0x6000 (a hop up to 12 pixels), and 0 again at F+19. The pause then starts at
F+19, not F+77, and the rest is 58 frames sooner: the player turns at F+97. Its movement code is 0 after, so it stays
out. `confirmed` on zone 385's event 4 (code 0x33) from below and above by `tools/harness/field_approach.py`. The
explainer's reading (`likely`): a cover, model 103 + (code − 0x33) of `fldeff.narc` with its own textures, sits on
the tile while it is hidden and goes as it rises, and another effect (model 107, texture 12) plays as it rises
(`guess`: a puff of smoke). Play draws the cover until F+3 and the depth and hop of `sim::riseOf`; zone 385's cover is
a mound of snow (looked at in a picture).

## In the engine

`sim::FieldWorld::sight` is the test. Play runs it on the field's idle frames after the level script rows and before
talking, with two able party members or the companion for pairs and the trainer's data for doubles; a sighting fills
the script's approach records (`ScriptState::sightings`) and starts script 3928. `sim::startApproach` and
`sim::playApproaches` play the walk 182 starts, on `FieldState::approaches` (saved), and mark each record whose walk
ended; a hidden trainer's rise is `sim::riseOf` and its cover `sim::coverOf`. A play test walks Route 202's first
trainer up. Play draws the "!" (`apps::markHop`), the cover, and the depth and hop. Not copied (O204): the effect as a
hidden trainer rises, behaviour 0x59's layer case, and the frame of a sighting during a step is not compared with the
game's.
