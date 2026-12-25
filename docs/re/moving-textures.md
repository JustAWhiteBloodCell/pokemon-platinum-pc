# The field's moving textures

`data/fldtanime.narc` makes water, shores, flowers, lamps and warp panels move: it swaps a zone's texture for one
picture after another. The explainer said where to look (its loader is 0x021D5CE4). Checks:
`tools/re/check_moving_textures.py` for the file, `tools/harness/moving_textures.py` for the times.

## The file

Member 0 is a u32 count (52) and as many rows of 52 bytes; row k's pictures are the textures of member k + 1, a `BTX0`
([textures.md](textures.md)). `confirmed`.

| Bytes | What |
|---|---|
| 0-15 | the texture's name, zero-padded: a texture of the zones or of a model |
| 16-51 | up to 18 pairs: the picture's number, its time; FF FF after the last |

Each picture has the format and size of the texture it takes the place of. `confirmed`.

## In play

- A picture with time t stays t + 1 passes of the field, 2 frames each, then the next pair's, round and round.
  `confirmed`: the sea (time 9) changes every 20 frames; a wall of zone 263 (times 20 and 4) after 42 and 10.
- The texture's palette stays the zone's: `guess`.
- Only the map's texture set is looked in: a building's texture of the same name stands still. `likely`.
- The round starts when the field does: after a warp and after a full-screen menu, whenever they come, the sea of zone
  172 goes through the same pictures at the same frames from there. `confirmed` (`tools/harness/moving_props.py start`).
  After a battle too, and with the zone's own texture for the first pair's time, then the second pair's picture:
  `likely`.

## In the engine

`formats::readMovingTextures` reads the table, `ZoneBuilder` makes each zone image's pictures in the zone's palette
(`ZoneScene::moving`), and the field's drawing picks one by the frames since it
last started the field (`PlayDrawing::startField`, [moving-models.md](moving-models.md)).
