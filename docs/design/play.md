# Play: the first playable build

`pt_play` walks the player around the overworld of the player's ROM: the field's step (`sim::Field`, the Lua rules of
`scripts/field/`, owned by `field-sim`), the player's controls (`src/input/`, [controls.md](controls.md)), and the zone
drawn around the player through the field camera ([overworld-view.md](overworld-view.md)), with the player's character
on it. Warps change zones. Speed is 1x to 10x, F5 and F9 save and load the field's state in memory, and the rules
reload when a file under `scripts/field/` changes, as in `pt_view`. `tools/bench.py --play N` measures it for R1.

## Parts

- `apps::Game` (`src/apps/play.*`): the field's world, read from the ROM once, its rules and its state. It starts in
  the zone asked for, on the tile asked for or the zone's first warp, at the ground's height there. Nothing here draws.
- `apps::PlayDrawing`: what the renderer draws for a state. It reads the state and never changes it, so Accurate,
  Enhanced and the layout cannot change what the field does.
- `apps::Tour`: a fixed walk for the benchmark and for pictures without a window (`pt_play --tour`, `--picture`): it
  runs in one direction until the player bumps into something or 256 steps go by, then turns by a fixed sequence.

## The zone around the player

Every cell of the zone's grid within 768 units (one and a half blocks) of the player is drawn
(`assets::ZoneOptions::around`), whichever zone it belongs to. When the player has gone 384 units from where the cells
were loaded, or onto another grid through a warp, they are loaded again, through the cache. The field camera
(Route 201's values, `confirmed` there) shows about 140 units to each side of the player and 120 ahead, so the cells
drawn always cover the picture. The camera looks at the player's drawn place (`sim::position`) at every step: that it
follows the player with no lag or bounds is `likely` from Route 201 and not checked elsewhere (O22).

Loading costs up to 77 ms with the cache warm, so the picture stops for a few frames when the player crosses into new
cells ([O30](../open-items.md)).

## The player's character

Overworld characters are texture sets of frames in `data/mmodel/mmodel.narc`, drawn on a few shared models (files.md).
By the names in the files:

| Member | Holds | Confidence |
|---|---|---|
| 90 | `pl_boy01c.1` to `.32`, palette `pl_boy01c`: the player as a boy | `likely`, by name and frame count |
| 91 | `pl_girl01c.1` to `.32`: the player as a girl | `likely`, as 90 |
| 421 | `billboad`: one 32 by 32 unit quad, its node drawn by render command 0x07 (a billboard) | `likely`: render commands `confirmed` by `check_models.py`, the meaning of 0x07 from public documentation of the format |

Frame k of a set is its texture named `NAME.k` in the set's first palette. Looking at member 90's 32 frames drawn on
member 421 (`pt_model --textures data/mmodel/mmodel.narc:90 --texture-frame K`): frames 1 to 16 walk and 17 to 32 run;
in each, four frames face up, then down, left and right; of each four, the first and third stand and the second and
fourth have a foot forward. That order is `likely`, from the pictures; which frame the game shows at which moment of a
step is a `guess`: here the first half of a walk or run shows a foot forward, the left and right feet on alternate
tiles, and the second half stands. Turning and bumping show the standing frame.

The quad faces the camera, standing on the player's feet and leaning back along the camera's up, as a billboard does.
In a doorway it goes into the building's front and is hidden: where the game draws a character relative to its tile is
not known ([O31](../open-items.md)).

## R1

`tools/bench.py --play N` runs `pt_play --bench` for each renderer: the tour from zone N, every step stepped by the
Lua rules and drawn, the device waited for every 10 steps (10x at 60 pictures a second), scene loads included.
`tools/check.py` runs it from zone 3 with `--require 10` when `PT_ROM` is set and a graphics card is there.

Measured 2026-12-06 on the machine `docs/harness.md` names (Intel Iris Pro Graphics 580), 10 seconds, Lua 5.4:

| From zone | Up to triangles | Scene loads (longest) | Scale | Vulkan | OpenGL |
|---|---|---|---|---|---|
| 3 | 21,223 | 6 (77 ms) | 1 | 2,483 steps/s (41.5x) | 1,825 steps/s (30.5x) |
| 4, warping out to 3 | 21,223 | 7 (74 ms) | 1 | 2,616 steps/s (43.7x) | 1,766 steps/s (29.5x) |
| 20, warping through 6 to 3 | 20,798 | 37 (75 ms) | 1 | 4,142 steps/s (69.2x) | 3,290 steps/s (55.0x) |
| 3 | 21,223 | | 4 | 1,430 steps/s (23.9x) | 862 steps/s (14.4x) |

The step is the field's movement only: no scripts, other characters, encounters or battles yet. Those come into the
same measurement as they land in `Game`.
