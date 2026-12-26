# The maps' models that move by themselves

Lamps, fountains, screens, windmills and the like play an animation from the moment the field starts. ROM `CPUE` rev 0.
The explainer named the manager (field + 0x50, 16 slots of 0x28 bytes, one for each running animation).

## Runs

`tools/harness/moving_props.py`, about 6 min. A row's evidence names its part.

| Part | What it does | Verdict |
|---|---|---|
| `areas` | for one zone of each area, the members of bm_anime.narc in the slots, beside those bm_anime_list.narc gives for the area's building list with bit 0 of byte 1 clear | ok/FAIL for each area |
| `step` | zone 3: each slot's frame on every frame, with the start menu open, and through a full-screen menu | prints only |
| `start` | the sea of zone 172 after warps at three times, and after a full-screen menu closed at two times | prints only |
| `tree` | the honey tree of zone 353 with each kind of shaking and the edges of the minutes | ok/FAIL |
| `still` | command 298 while that tree shakes, for each kind | ok/FAIL |
| `slope` | the slope of zone 356 walked up and down | ok/FAIL |
| `switch` | the Pastoria Gym's water switches, each pressed by command 368 on its tile | ok/FAIL |

## The list

`arc/bm_anime_list.narc` has an entry for each of the 590 members of build_model.narc:

| Offset | Size | Field | Confidence |
|---|---|---|---|
| 0x00 | 1 | 1 where the model has animations | |
| 0x01 | 1 | bit 0 clear: they run by themselves, else something starts them | `confirmed` (`areas`) |
| 0x02 | 2 | 1 where the animations play once. Byte 1 is 2 for the honey tree (26) and the slopes (303 and 304) | |
| 0x04 | 4 x 4 | members of arc/bm_anime.narc, -1 for none | |

| Models | Count |
|---|---|
| bytes 1 and 0 | 75 |
| an animation that something starts (doors, stairs, machines, the halves of Canalave City's bridge) | 37 more |

| Areas | Slots | Confidence |
|---|---|---|
| 70 of the 72 | those that run are those of the area's building list with bit 0 clear | `confirmed` (`areas`) |
| Area 23 (zone 122) | differs: 239, 240 and 241 (members 11-13) wait for a press ([The water switches](#the-water-switches)) | |
| Area 68 (zone 494) | differs: the second animation of 496, its joints (member 49), waits; its textures move | |

## In play

The `confirmed` rows rest on `step` and `start`, which print the frames and give no verdict.

| Behaviour | Confidence |
|---|---|
| All of a model's animations run at once | `confirmed` |
| A frame of them every 2 frames of the DS, round and round | `confirmed` |
| They go on under the start menu | `confirmed` |
| A full-screen menu takes them away, and they start again at 0 when the field comes back | `confirmed` |
| They start again at 0 after a warp | `confirmed` |
| They start again at 0 after a battle | `likely` |
| The zones' moving textures start again with them ([moving-textures.md](moving-textures.md)) | |
| Every copy of a model shows the same frame | `likely`, the explainer |
| A map block that loads joins that frame | `likely`, the explainer |

## The honey tree

26 has three animations of its joints, 25 frames each (the ROM's counts; `tests/zone_test.cpp`, `movingModels`, reads
them for zone 353; the `tree` part does not check them).

| Fact | Confidence |
|---|---|
| It shakes with 1 to 1,080 minutes left on the tree and a kind of shaking of 1, 2 or 3 in its record ([saves.md](saves.md#the-honey-trees)) | `confirmed` (`tree`) |
| With kind 0, no minutes or more than 1,080 it stands still, in the model's own pose | `confirmed` (`tree`) |
| Kind 1 plays the entry's first animation, 2 the second and 3 the third, in step with the other models | `likely`, the explainer |
| The game looks once, as the tree's block loads | `likely`, the explainer |
| Command 298 stops it in the middle of a shake: within 3 frames the tree looks as one that never shook, and stays so | `confirmed` for each kind (`still`, 4 of 4 within 3 frames in ca4968ad's run; the part passes up to 4) |

## The slopes

303, and 304 in a cave, stand between a tile of behaviour 0xD9 and one of 0xDA to its south. `confirmed`, static; no checker tests it (O310).

They have two moves of their textures, 21 frames each (the ROM's counts; `tests/zone_test.cpp`, `movingModels`, reads
them for zone 353; the `slope` part does not check them).

`confirmed` (`slope`) for this table and the line below it:

| Step onto | Plays | From | For |
|---|---|---|---|
| 0xDA | the first move | 4 frames into the step | once, over 20 frames of it (38 to 40 of the DS) |
| 0xD9 | the second move | 4 frames into the step | once, over 20 frames of it (38 to 40 of the DS) |

After it plays the slope is as before. Walking down, the second goes on as the first begins.

## The Pastoria Gym's water

| Fact | Value |
|---|---|
| Model | 242, the water's surface |
| Its textures | one move, 121 frames long |
| In the list | as one that runs by itself |
| In the game's pictures of zone 122 | changes every 2 frames of the DS, 50 changes in 100 frames, as the others do |

## The water switches

| Model | Water level it is for ([field-movement.md](field-movement.md#the-pastoria-gym)) |
|---|---|
| 239 | 2 |
| 240 | 1 |
| 241 | 0 |

Their textures change over 15 frames: 0 out and 14 pressed in. As the gym is entered the middle one is at 14 and the
others at 0. `confirmed` (`switch`: it finds 0, 14, 0 before the press and sees frames 0 to 14).

Command 368 on a switch's tile, `confirmed` (`switch`):

1. That switch plays from 1 to 14.
2. At the same time both others play from 13 to 0, wherever they were before.
3. A frame every 2 of the DS, the last 26 after the first.

The first comes about 2 frames after the command. `guess`: the 30 frames before the water moves less those 28.

## In the engine

| Code | Does |
|---|---|
| `assets::playsOf` | reads the list |
| `loadZone` with `ZoneOptions::poses` | leaves these models out of its batches and gives their places (`ZoneScene::movers`) |
| `assets::posesOf` | makes a model's every pose once, on the thread that reads the zone, and keeps of each only what differs from the first |
| `PoseCache` | finds them again while any zone drawn or made ahead has the model |
| `PlayDrawing::drawMovers` | adds the pose of the frame for the models in view; the rest of the zone's vertices stay as they are |

What is not translucent is drawn before the zone's water. A round is counted from the field frame at which the
drawing last started the field: a warp, a battle or a picture over the whole screen. Nothing in the simulation reads
it, so after a rewind the models may be at another frame of their round than they were.
