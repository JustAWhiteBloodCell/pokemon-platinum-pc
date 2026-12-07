# Field movement

ROM as in [rom.md](rom.md). How the player stands and moves on the field: the tile grid, turning, walking and running,
what blocks a step, the ground's height, crossing zones and warps. Built on [maps.md](maps.md) (permissions, heights,
grids) and [events.md](events.md) (warps).

**Evidence.** Timings and input are from the harness: `tools/harness/field_timing.py` replays each claim of
[Timings](#timings) from `grass-jit.dst` and checks the frames (`confirmed`). The static claims are checked by
`tests/field_test.cpp` with `PT_ROM` set. Blocking, heights, warps and zones are still `guess`es until the harness
answers their questions ([Questions](#questions)); open-items.md O25 lists what is left.

## What is known

- **Warps are in tiles of their zone's grid.** All 1,213 warps of the ROM lie on a block of the grid their zone's
  header names, counting tiles from the grid's top-left corner, 32 a block (`confirmed`, static: `field_test`).
- **Warps on blocked tiles.** 198 of them sit on tiles whose permission bit 15 is set; if bit 15 blocks a step
  (maps.md, a guess), the player must be able to enter those tiles some other way (doors). The rules let a warp's tile
  be entered whatever its bit 15 (`guess`).

## Timings

All `confirmed` by `field_timing.py` on Route 201, open ground, at 1x. A frame number counts from the first frame whose
input the game sees.

**The pad is read every other frame.** A press held for one frame is seen on one parity and lost on the other: in
`grass-jit.dst` the odd frames after the load, in the rival's house state the even ones. Every motion below lasts an
even number of frames, so decisions stay on the read frames.

The player moves in **motions**, each decided on one frame from the keys held on that frame. While one runs, the keys
are not read: a direction pressed and let go during a walk does nothing. When it ends, the next is decided on the
following frame. From one decision to the next:

| Motion | Frames | When |
|---|---|---|
| Walk | 16 | The key held is the facing direction. The tile changes 15 frames after the decision; the drawn position moves 1/8 tile every 2 frames |
| Run | 8 | As a walk, with B held, once running shoes are had (the state has them). 1/4 tile every 2 frames. B pressed during a walk runs from the next tile |
| Turn | 6 | The key held is another direction. The facing changes on the frame after the decision; no step. Still held on the frame after (7 frames in all), the walk is decided next |
| Bump | 34 | The facing direction, into a blocked tile. The player stays; held, the bump repeats every 34 frames |

So a held walk takes 16 frames a tile with no standing frame between tiles, and a 1-frame press in the facing direction
walks a whole tile, while a press of 6 frames or less in another direction only turns.

**Several keys held**: up wins over down, down over left, left over right.

The player's record in the state (a heap address, only for states from `make_states.py`'s run): facing at 0x022A1A40
(0 up, 1 down, 2 left, 3 right), the tile x and z at 0x022A1A70 and 0x022A1A78, the position in 20.12 at 0x022A1A88
and 0x022A1A90, and a motion's counter at 0x022A1B12 (first seen as 7 for a walk, 2 for a turn and 16 for a bump, down one
every 2 frames). `make_states.py`'s tile words (0x021C5CE6, 0x021C5CEE) follow the drawn position instead: they change halfway
through a step.

## Surfing

`confirmed` by `tools/harness/script_surf.py` (from the test-bed script, the player put on the water of Twinleaf's
pond by command 192; [game-scripts.md](game-scripts.md), Command 192): while surfing, each step on the water takes 8
frames, against a walk's 16. Stepping back onto the bank (from behaviour 0x10 to a tile of behaviour 0) takes 16
frames, and the player's state, 2 while surfing, is 0 the frame after the player is on the bank. Which behaviours are
water is the explainer's reading (`likely`): behaviours 0x10-0x15, 0x19, 0x22, 0x2A, 0x50-0x53, 0x73, 0x78 and 0x7C, the
last three only away from a bridge; a walker bumps into water, and a surfer steps onto water or hops onto any other tile
it could walk onto. By the same reading (`likely`) a step's speed does not depend on the running shoes while surfing.

In the engine (`scripts/field/step.lua`, `FieldState::ride`): a walker bumps into the water behaviours; a surfer's step
onto water takes `FRAMES.surf` (8 frames a tile, as a run), and onto a tile a walker could enter is the hop
(`Motion::Hop`, 16 frames), after which the player walks again the frame after. 192's ask (`surfAsked`) makes the
player surf at once and hop onto the faced tile, on it 16 frames later, as the harness shows. Bridges (0x73, 0x78 and
0x7C) count as water everywhere (O94).

## Facing a field move's tile

`confirmed` by `tools/harness/field_facing.py` (from the test-bed script, the player warped by command 190, with a party
of one written to the save, the badge byte set, and A pressed with no one on the faced tile; which script starts is
told by its first message): with no person in the way, A starts a field move's script from the faced tile's
behaviour, all three from file 409 ([game-scripts.md](game-scripts.md), Commands 154, 214 and 197):

- a waterfall (0x13) starts 10006, Waterfall's, even for a walker with no badge (zone 172, standing on water);
- a climb wall starts 10003, Rock Climb's: 0x4B facing up (zone 132), 0x4C facing left (zone 336), with no badge and no
  member who knows Rock Climb. The explainer's reading (`likely`) is that 0x4B counts only facing up or down and 0x4C
  only facing left or right; the ROM places no open tile beside a wall on its other sides, so this was not run;
- water (0x10, Twinleaf's pond) starts 10004, Surf's, only with badge 3 (bit 3 of the badge byte) and a member who
  knows Surf (move 57), and not while already surfing; without either, nothing starts, and A facing land starts
  nothing.

Each script then makes its own checks (154, 347) before asking. Which number the game keeps for command 228 in these
scripts was not read; the engine gives the script's number (`guess`). By the explainer's reading (`likely`), Surf is
not offered from a bridge over water; the engine has no bridges (O94).

In the engine, `FieldWorld::talk` makes this check after looking for a person, with the badges and whether a member
knows Surf given as `sim::Party`; `sim::isWater` holds the water behaviours, for the rules too.

## Strength

`confirmed` by `tools/harness/field_strength.py` (zone 245, a boulder on (41, 34) with the player above it facing down;
Strength turned on by the boulder's own script 10002, whose 463 sets flag 0x962; the explainer named the routines):

- Without flag 0x962, walking into the boulder moves neither the boulder nor the player: a boulder is a person, and a
  person blocks. Held against a person, the player bumps every 34 frames, as against a wall (`confirmed` by
  `tools/harness/field_bump_person.py`, the test-bed person in the rival's house).
- With it, held down: the boulder's tile changes every 50 frames, the player's 18 frames after each. The boulder's
  drawn position slides 1/16 tile every 2 frames over the 32 frames before its tile changes, and the player stands
  still meanwhile, then walks into the tile it left (a walk's 16 frames). So the push is a motion of 34 frames, as a
  bump, with the boulder on its new tile 31 frames in.

By the explainer's reading (`likely`, not run): a push needs only that the person ahead has look 84 (not its script
or movement code) and that the tile past it has no collision, no blocking behaviour, no height step and no person;
pushes add 1 to game record 0x37; nothing is written about the boulder, so it is back on its template tile when the
zone is entered again, while a save in the zone keeps it where it was pushed; any zone change, by warp or by walking
over a border, clears flag 0x962, and battles do not. In the Distortion World (zones 579 and 580) boulders fall into
holes; the engine has none of that (O96).

In the engine: the rules (`scripts/field/step.lua`) get, for each tile beside the player, whether a person stands
there (`beside0`-`beside3`: 1 a person, 2 a boulder of look 84 with no one past it) and flag 0x962 (`strength`). A
person blocks as a bump; a boulder with Strength and an open tile past it (bit 15 clear) starts `Motion::Push`
(`FRAMES.push`, 34 frames), and the field slides the boulder (`FieldState::push`) onto the next tile `boulderFrames`
(31) frames in. A step into another zone sets `FieldState::arrived`, on which `FieldWorld::place` clears flag 0x962;
190's warp clears it too. A pushed boulder is kept in the field state, saved with it, and placed anew from the events
on entering its zone.

## Warps

`confirmed` by `field_timing.py` and by `make_states.py`'s run, which walks through these tiles and checks where the
player ends up:

- **Exit mats (behaviour 0x65)**: walking onto the mat does not warp, from any side. Walking down off it does, even
  though the tile below is a wall: facing another way, the press first turns the player (a turn's 6 frames), then
  the exit starts. In the rival's house the screen changes zone about 40 frames after that and the player stands
  on the door outside 46 frames later, then steps one tile out of it on their own.
- **Stairs (0x5E, 0x5F)**: the same, walking off right from 0x5E and left from 0x5F (make_states.py's run: the bedroom
  and the rival's house; `likely` for other stairs, only these three were tried).
- **Doors outside**: walking into the door tile from below warps (make_states.py's run, both houses).

Of the ROM's 1,213 warps, 389 sit on 0x65, 0x5E or 0x5F tiles. The rest sit on a dozen other behaviours (0x6E 189,
0x69 177, 0x6F 107, 0x6A, 0x6D, 0x6C 70-odd each, 0x67, 0x62, 0x63, 0x6B, 0x2C, 0x60) and 54 on behaviour 0: the
engine takes those on stepping onto the tile (`guess`, question 8).

**Zone 5** is a room no warp of the ROM leads to. It shares its room (grid 123) with zones 416 and 417, whose warps
sit on the mat at (4, 8); zone 5's own warp is at (4, 14), six tiles below the floor, on open tiles outside the room.
Started there (pt_play starts on a zone's first warp), the player walks in the empty part of the block. Likely an
unused zone with stale data, not a rule to follow.

## In the engine

- `src/sim/field.*`: the state (`sim::FieldState`: zone, tile x and z on the zone's grid, height y in 20.12, facing,
  motion, the motion's frame and length, frames so far), saved and loaded whole (versioned, checksummed). The world
  (`sim::FieldWorld`) answers from the ROM, once read and then kept: a tile's permission word, the ground's height at
  a tile's middle, the zone of a tile's cell, the warp on a tile and a warp's fields. `sim::position` gives where to
  draw the player (20.12 from the grid's corner), for the zone viewer later.
- People: `FieldState::people` holds the zone's people (`sim::Person`: index in the event file, the event's id,
  look and movement word, tile, height, facing, motion, frame and length, hidden), saved with the player (field state
  version 5). `sim::movementOf` gives the movement word by local id for script command 685, as the game reads it from
  its records (`confirmed`, game-scripts.md); the game skips records with bit 0x02000000, here taken to be a person
  hidden by a script (`guess`). Entering a
  zone, by a warp or by a cell of another zone, places them anew from its event file: standing, on the ground nearest
  the event's height word read as the high half of a 16.16 value (at that height, marked as without ground, where
  there is none: O61), facing as the event's facing word with 0 up, 1
  down, 2 left, 3 right, and down for any other value. `FieldWorld::enter` places them for a state made by hand, as a
  game's start. Placing reads the script state (`script::ScriptState`, passed to `FieldWorld::enter` and
  `Field::step`): a person whose event flag (word 8) is set is not placed, as the game makes no record for them
  (`likely`, [looks.md](looks.md)), and a look of 101-116 is replaced by saved variable 0x4020-0x402F (101 `confirmed`,
  the rest a guess, looks.md). The overloads without a script state use a new game's (no flag set, every variable 0)
  for callers that keep none yet. With the ROM, every zone's people place from a new game's state (3,555 people). `sim::position` gives where to draw a person. The facing values are `confirmed` (the game's people
  records use the player's encoding, [game-scripts.md](game-scripts.md), command 104). Tile and facing as placed
  match the event for the one person compared (the rival's mother), so placement is `likely`; the height and the
  facing for values above 3 are guesses. Nothing hides people yet: that is the script commands' work.
- `scripts/field/step.lua`: the movement rules in Lua over that state ([scripting.md](../design/scripting.md)), with
  the world's answers as host functions, and the inputs `warp0`-`warp3`: the zone a warp of the zone leads to after
  command 645 sent it elsewhere, -1 for one as the event file has it ([game-scripts.md](game-scripts.md), Command
  645), and `moved0`-`moved7`: the tile (x | z << 16) a warp stands on after command 394 moved it, -1 for one where
  the event file has it (Command 394). `scripts/field/timing.lua`: the frames each motion takes, from [Timings](#timings).
- The rules as they stand: a press in a new direction turns in place; a press in the facing direction
  walks (runs with B, once `ScriptState::runningShoes` is set: game-scripts.md, Commands 345 and 346) one tile, unless the tile is blocked (off the grid, or bit 15 set and no warp), when the player
  bumps; on arriving, the zone becomes the cell's zone, the height that of the plate under the tile's middle nearest
  the old height, and a warp on the tile moves the player to its target zone's arrival warp, except on mats and stairs,
  whose warp is taken by walking off them as [Warps](#warps) says. A warp to 0xFFF ("elsewhere") is not followed. A
  warp moves the player at once: the fade and the step out of a door are not modelled. Each motion decides on one frame and ends `timing.lua`'s length later; the next is
  decided on the frame after, so the engine's frames match [Timings](#timings) (`tests/field_test.cpp` replays
  `field_timing.py`'s cases), and the pad is read on even frames of the state's count. Turning, walking, running,
  bumping, input and mats are as the harness shows; blocking, heights, other warps and arrival are guesses.
- Talking (`FieldWorld::talk`, called on a press of A): when the player stands and no script runs, the person on the
  tile ahead with a script has it started (`formats::resolveScript` with the zone's own file and bank), its
  script number becomes the event's number (`ScriptState::number`, read by 228), and
  `FieldState::talking` keeps their event index (saved, field state version 4). `FieldWorld::follow`, after each frame
  of the scripts, makes what they asked of the field, so far 104's turn: the person talked to faces the player, the
  player's facing turned round (`confirmed` from three sides, game-scripts.md), and forgets the talk once no script
  runs. While a script runs `Field::step` reads no pad (`confirmed`: during the test-bed script the player
  does not move). With the ROM, talking to her from below starts file 1053 entry 0, the script the harness runs. Which
  frame of a press starts the talk, and talking across a counter, are not modelled.
- Movement lists (script command 94, [game-scripts.md](game-scripts.md), Movement lists): `FieldWorld::follow` takes
  each request on the frame the script makes it, for the player (255) or the first person present, not hidden, with
  that local id; a request for an id no one has is counted done at once. `FieldState::scripted` keeps each running
  list with the frames it has run (saved, field state version 6). A list plays a frame after it is taken, each repeat
  for its measured frames, and is counted done (`ScriptState::moving` less 1) on the frame of its 94 plus the repeats
  plus 2, as the harness counts it (`confirmed`, `script_movement.py`). A walk sets the facing, moves the tile at the
  end of each tile's share of the repeat, and ignores collision (`confirmed` for the test-bed person); a turn sets the facing
  and shows the turn's motion (what the game shows is a guess); a wait changes nothing. Action 71 locks the object's
  facing and 72 frees it (`facingLocked`, saved, field state version 14): while locked, faces, walks and turns keep
  the facing (`confirmed`, `script_movement.py`; game-scripts.md, Movement lists). While a list moves the player
  `Field::step` runs no rules and reads no pad. A warp drops the running lists (O40).
- Heights: block-local, the tile's middle at ((tile × 16 + 8) − 256) units from the block's centre, rows by z
  (maps.md, both guesses). The grid's height plane is not applied (its units are unknown).

## Questions

For the harness, from `grass-jit.dst` (harness-rng's state, standing in the overworld). The player's record is in
[Timings](#timings).

1. ~~Walking~~, 2. ~~Running~~, 3. ~~Turning~~, 4. ~~Bumping~~, 5. ~~Between steps~~: answered in
   [Timings](#timings). Still open from them: whether a run can start on a tile entered by a turn, and the bump's
   sound and drawing.
6. **Blocking**: clear bit 15 under a wall and walk through it (maps.md's question); which behaviour bytes block
   too (water, ledges, one-way tiles) and which change movement (ice, sand, tall grass).
7. **Heights**: the player's y on a slope and on a bridge; which plate wins where they overlap; the grid's height
   plane and its unit.
8. **Warps**: mats, the two stairs and doors are answered in [Warps](#warps). Open: the other behaviours under warps
   (0x6E, 0x6F, 0x6A-0x6D, 0x67, 0x62, 0x63, 0x2C, 0x60, 0); where the player faces on arrival; what 0xFFF leads to;
   the frames of the fade, and the step out of a door, to model them.
9. **Zones by cell**: when walking across the outdoor grid, the frame the zone changes.
10. ~~Input~~: answered in [Timings](#timings).
