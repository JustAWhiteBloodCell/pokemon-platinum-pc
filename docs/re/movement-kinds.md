# Movement kinds

The README's Overworld row counts the ways the player moves over the field, or is moved by it, that play does as the
game does. A kind counts as done when play has it with the game's timings and the section named shows how it was checked.
Twenty of the 22 are done.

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
| 21 | The Great Marsh's deep mud | missing | below |
| 22 | The Distortion World: walls and ceilings, plane transitions, the hop on 0x5A-0x5D, lifts | missing | below |

## Deep mud

Not run in the harness. The explainer's reading (`likely`, from the game's code) is as follows:
- Tiles of behaviour 0xA5 and 0xA7 hold a player who steps on them, with sound 0x651.
- Five presses of a direction other than the facing free the player, each press a struggle action. Sound 0x652 then
  plays.
- On 0xA7 a press may start a warp. The explainer did not trace that part.

Play lets the player walk over these tiles as over any other. The bike cannot enter them (field_use.cpp).

## The Distortion World

The explainer's reading (`likely`) is in [distortion-world.md](distortion-world.md). The engine has the walk on the
regions' planes, the plane transitions and the hop there (`sim::distortion`), but none is checked in the harness yet.
The hop on the normal map (plane 1) and the lifts between its zones are not made.
