# Movement kinds

The ways the player moves over the field, or is moved by it, that the README's Overworld row counts. A kind is done
when play has it with the game's timings and the section in "Where" shows how it was checked.

Done: 23 of 23.

| # | Kind | Play | Where |
|---|---|---|---|
| 1 | Walking | done | field-movement.md, Timings |
| 2 | Running (B held) | done | field-movement.md, Timings |
| 3 | Turning on the spot | done | field-movement.md, Timings |
| 4 | Walking into a wall, or a tile's side wall | done | field-movement.md, Timings; Side walls |
| 5 | The Bicycle and its speeds | done | field-movement.md, The bicycle |
| 6 | Slopes: up on the bike, sliding back down | done | field-movement.md, Slopes |
| 7 | Ledges | done | field-movement.md, Ledges |
| 8 | Surfing, with the hop on and off | done | field-movement.md, Surfing |
| 9 | Waterfall and Rock Climb | done | field-movement.md, Facing a field move's tile |
| 10 | Strength's boulders | done | field-movement.md, Strength |
| 11 | Ice, with its rises and the Snowpoint Gym's snowballs | done | ice-and-snow.md |
| 12 | Deep snow | done | ice-and-snow.md |
| 13 | Warps | done | field-movement.md, Warps |
| 14 | Doors, with the walk out | done | field-movement.md, Out of a door |
| 15 | Lifts | done | field-movement.md, Lifts |
| 16 | Step triggers | done | field-movement.md, Step triggers |
| 17 | The Sunyshore Gym's walkways | done | field-movement.md, Walkways |
| 18 | The Pastoria Gym's water levels | done | field-movement.md, The Pastoria Gym |
| 19 | Fly | done | field-movement.md, Fly |
| 20 | Step counts: egg cycles and the Great Marsh's steps | done | field-movement.md, Egg cycles; Great Marsh steps |
| 21 | Deep mud: the Great Marsh and Route 212 | done | field-movement.md, Deep mud |
| 22 | The Distortion World: walls and ceilings, plane transitions, the hop on 0x5A-0x5D, lifts | done | below |
| 23 | Fuego Ironworks' push tiles | done | field-movement.md, Push tiles |

## The Distortion World

The explainer's reading (`likely`) is in [distortion-world.md](distortion-world.md).

| Part | Engine | Harness check |
|---|---|---|
| Walk on the regions' planes | made (`sim::distortion`) | `tools/harness/distortion_planes.py`: planes 3, 4 and 5; plane 2 by its hop |
| Plane transitions | made (`sim::distortion`) | `tools/harness/distortion_planes.py`, two of 575's and two of 577's; `distortion_scenes.py` |
| The hop on 0x5A-0x5D | made (`sim::distortion`), with 575's scene that hops on the normal map | 48 frames in both: `tools/harness/distortion_planes.py`; op 0's by `distortion_scenes.py` |
| Lifts between the zones | made (`sim::distortion`) | `tools/harness/distortion_lift.py`, `distortion_late_lift.py` |
