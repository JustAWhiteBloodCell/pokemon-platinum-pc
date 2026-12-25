# The maps' models that move by themselves

Lamps, fountains, screens, windmills and the like play an animation from the moment the field starts. ROM `CPUE` rev 0.
The explainer named the manager (field + 0x50, 16 slots of 0x28 bytes, one for each running animation).
`tools/harness/moving_props.py` reproduces every `confirmed` claim below (about 6 min).

## The list

`arc/bm_anime_list.narc` has an entry for each of the 590 members of build_model.narc:

| Offset | Size | Field |
|---|---|---|
| 0x00 | 1 | 1 where the model has animations |
| 0x01 | 1 | bit 0 clear: they run by themselves, else something starts them. `confirmed` |
| 0x02 | 2 | 1 where the animations play once. Byte 1 is 2 for the honey tree (26) and the slopes (303 and 304) |
| 0x04 | 4 x 4 | members of arc/bm_anime.narc, -1 for none |

75 models have bytes 1 and 0; 37 more have an animation that something starts (doors, stairs, machines). In 70 of the 72
areas the slots that run are those of the area's building list with bit 0 clear. `confirmed`. The two that differ:

- Area 23 (zone 122): 239, 240 and 241 (members 11-13) wait for a press ([The water switches](#the-water-switches)).
- Area 68 (zone 494): the second animation of 496, its joints (member 49), waits; its textures move.

## In play

- All of a model's animations run at once, a frame of them every 2 frames of the DS, round and round. `confirmed`.
- They go on under the start menu. A full-screen menu takes them away, and they start again at 0 when the field comes
  back, as after a warp. `confirmed`; after a battle `likely`. The zones' moving textures start again with them ([moving-textures.md](moving-textures.md)).
- Every copy of a model shows the same frame, and a map block that loads joins it. `likely`, the explainer.

## The honey tree

26 has three animations of its joints, 25 frames each. It shakes with 1 to 1,080 minutes left on the tree and a kind of
shaking of 1, 2 or 3 in its record ([saves.md](saves.md#the-honey-trees)); with kind 0, no minutes or more of them it stands
still, in the model's own pose. `confirmed` (`tree`). Kind 1 plays the entry's first animation, 2 the second and 3 the
third, in step with the other models; the game looks once, as the tree's block loads: `likely`, the
explainer. Command 298 stops it in the middle of a shake: within 3 frames the tree looks as one that never shook, and
stays so (`confirmed` for each kind, `moving_props.py still`).

## The slopes

303, and 304 in a cave, stand between a tile of behaviour 0xD9 and one of 0xDA to its south. `confirmed`, static. They have
two moves of their textures, 21 frames each. 4 frames into a step onto 0xDA the first plays, and onto 0xD9 the second:
once, over 20 frames of it (38 to 40 of the DS), and then the slope is as before. Walking down, the second goes on as the
first begins. `confirmed` (`slope`).

## The Pastoria Gym's water

242, the water's surface, has one move of its textures, 121 frames long, in the list as one that runs by itself. In the
game's pictures of zone 122 it changes every 2 frames of the DS, 50 changes in 100 frames, as the others do.

## The water switches

239, 240 and 241 are the Pastoria Gym's switches, for levels 2, 1 and 0 of its water
([field-movement.md](field-movement.md#the-pastoria-gym)): their textures change over 15 frames, 0 out and 14 pressed in.
As the gym is entered the middle one is at 14 and the others at 0. Command 368 on a switch's tile plays that one from 1
to 14, and at the same time both others from 13 to 0, wherever they were before: a frame every 2 of the DS, the last 26
after the first. `confirmed` (`switch`). The first comes about 2 frames after the command (`guess`: the 30 frames before
the water moves less those 28).

## In the engine

`assets::playsOf` reads the list, and `loadZone` with `ZoneOptions::poses` leaves these models out of its batches
and gives their places (`ZoneScene::movers`). `assets::posesOf` makes a model's every pose once, on the thread that reads
the zone, and keeps of each only what differs from the first; `PoseCache` finds them again while any zone drawn or made
ahead has the model. `PlayDrawing::drawMovers` adds the pose of the frame for the
models in view; the rest of the zone's vertices stay as they are. What is not translucent is drawn before the zone's
water. A round is counted from the field frame at which the drawing last started the field: a warp, a battle or a
picture over the whole screen. Nothing in the simulation reads it, so after a rewind the models may be at another frame
of their round than they were.
