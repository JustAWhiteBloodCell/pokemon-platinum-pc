# The field's light

The field is lit by the time of day: at night all of it, people too, is dark and blue. The runs do not record the
ROM. A claim with no confidence of its own is `confirmed` by `tools/harness/field_light.py`.

Code: `formats::readAreaLights`, `assets::FieldLights`, `PlayDrawing::setTime`. The engine takes a new row at once,
and the set of the zone the player is in.

## Runs

Both runs hold the RTC's reading at each time. Start states and CPU mode are from the scripts (`nds.load`,
`Nds(jit=False)`).

| Run | Start | CPU mode | Times | Reads |
|---|---|---|---|---|
| `tools/harness/field_light.py` | `twinleaf-edge.dst`, beside Route 201 | interpreter | ten | the light's direction in use, checked against the row the rule picks; the white ground's color |
| `tools/harness/field_light_people.py` | `grass-jit.dst`, the player on Route 201; another state by name, e.g. `sandgem-out` | interpreter | eight hours: 0, 4, 8, 12, 17, 18, 19, 21 | the colors that the player's place on the top screen holds most |

## The file

`data/arealight.narc` holds 4 sets of 15 rows as text: numbers with a comma after each, then `EOF`. A row is a time:

| Part | What |
|---|---|
| time | [Times](#times) |
| 4 lights, each | on or off (1 or 0); a color, 3 numbers, 0-31; a direction, 3 numbers, 4096 is one |
| 4 colors | diffuse, ambient, specular and emission |

The 4 colors' order is `likely`: it gives the game's picture.

## Times

A row's time is the seconds of the day halved, 0-43200. `confirmed`:

1. The row in use is the first whose time is after now.
2. When the time jumps, the game goes through the rows between, one each pass of 2 frames, forward and round.

## Sets

A zone's set is the last word of its area record ([maps.md](maps.md#areas)).

| Set | Where | Confidence and evidence |
|---|---|---|
| 0 | outdoors | `confirmed`, field_light.py |
| 1 | a house (zone 414) | seen loaded there |
| 2 | 22 zones | `likely`, from the ROM's data |
| 3 | no area names it | |

Only set 0's rows differ. The set is taken when the field loads: over an edge on foot it stays (`likely`).

## The row's colors

`likely` for the whole table. Evidence: white ground and the player (material lights: the first) have the game's
color with the row's four; the rest is the explainer's reading.

| Rule | Where |
|---|---|
| The row's four colors stand for those of a lit material | always on people and small effects |
| The same | on the map and its buildings only with set 0 or 3 |
| The map and its buildings keep the model's own colors | with set 1 and 2: rooms and caves |
| The material's light bits still say which lights reach it | also with set 1 and 2 |
| The Great Marsh's tram keeps its own colors, with set 0 | `confirmed` by eye and by 24 pixels, 2026-12-25: the game's picture beside ours with either colors; the engine takes the same for the Canalave Gym's lifts (`guess`) |

## Directions

`likely`:

- A direction's parts are divided by 8 and put in the hardware's signed 10-bit fields, where +1 comes out as -1.
- So the third and fourth lights, whose z is 4096, shine north, on what faces the player.

## A lit vertex

`confirmed`: this gives the white ground's color exactly at seven times.

    vertex = emission + for each light (diffuse part + ambient part + specular part)
    specular part = specular color × cos 2a, in 32nds

- Diffuse and ambient parts: [models.md](models.md#lighting).
- a is the angle between the normal and the middle of the light's and the camera's directions.
- Each part's fraction is dropped once, after the angle.

## People

People are lit as they are drawn, turned to the camera: their normal is the line back to it, not south as in the
model, so the first light, from above, reaches them. `confirmed` by `tools/harness/field_light_people.py`:

| Case | Result |
|---|---|
| The player on Route 201, at eight hours | 23 of the 24 color parts exactly; red at 18:00 is one of 31 more than ours (not explained) |
| A woman in Sandgem, the same light, at five hours | the game's color, 192 of 192 pixels each |
| The player in the house (zone 414) | his picture's own colors, which is full light, as set 1 gives |

## Open

- Red on the player at 18:00: the game's is one of 31 more than ours.
