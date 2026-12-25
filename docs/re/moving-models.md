# The maps' models that move by themselves

Lamps, fountains, screens, windmills and the like play an animation from the moment the field starts. ROM `CPUE` rev 0.
The explainer named the manager (field + 0x50, 16 slots of 0x28 bytes, one for each running animation).
`tools/harness/moving_props.py` reproduces every `confirmed` claim below (about 5 min).

## The list

`arc/bm_anime_list.narc` has an entry for each of the 590 members of build_model.narc:

| Offset | Size | Field |
|---|---|---|
| 0x00 | 1 | 1 where the model has animations |
| 0x01 | 1 | bit 0 clear: they run by themselves, else something starts them. `confirmed` |
| 0x02 | 2 | 2 with byte 1 for the honey tree (26), 0x102 for 303 and 304; not known |
| 0x04 | 4 x 4 | members of arc/bm_anime.narc, -1 for none |

75 models have bytes 1 and 0; 37 more have an animation that something starts (doors, stairs, machines). In 70 of the 72
areas the slots that run are those of the area's building list with bit 0 clear. `confirmed`. The two that differ:

- Area 23 (zone 122): 239, 240 and 241 (members 11-13) wait, set to play once. What starts them is not known.
- Area 68 (zone 494): the second animation of 496, its joints (member 49), waits; its textures move.

## In play

- All of a model's animations run at once, a frame of them every 2 frames of the DS, round and round. `confirmed`.
- They go on under the start menu. A full-screen menu takes them away, and they start again at 0 when the field comes
  back, as after a warp. `confirmed`; after a battle `likely`. The zones' moving textures start again with them ([moving-textures.md](moving-textures.md)).
- Every copy of a model shows the same frame, and a map block that loads joins it. `likely`, the explainer.

The honey tree shakes only while a Pokémon waits, and 303 and 304 play once, for 20 frames, where the player walks on
behaviours 0xDA and 0xD9: `likely`, the explainer. They are not drawn moving yet (O283).

## In the engine

`assets::movesByItself` reads the list, and `loadZone` with `ZoneOptions::poses` leaves these models out of its batches
and gives their places (`ZoneScene::movers`). `assets::posesOf` makes a model's every pose once, on the thread that reads
the zone, and `PoseCache` keeps it for the zones after. `PlayDrawing::drawMovers` adds the pose of the frame for the
models in view; the rest of the zone's vertices stay as they are. What is not translucent is drawn before the zone's
water. A round is counted from the field frame at which the drawing last started the field: a warp, a battle or a
picture over the whole screen. Nothing in the simulation reads it, so after a rewind the models may be at another frame
of their round than they were.
