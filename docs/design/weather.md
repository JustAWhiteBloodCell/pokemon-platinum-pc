# The field's weather in play

`apps/weather_view.h` draws the zone's weather ([re/field-weather.md](../re/field-weather.md)) as one 256x192 picture
over the field, under the message box: fog, then the kind's layer, then its sprites. It is a picture only: it keeps its
own random numbers and nothing in the simulation reads it.

- The word is `sim::FieldState::weather`, or 717's effect while it holds. `FieldWorld::enter` applies Flash's and
  Defog's flags, and `entered` clears them on a warp out of the caves.
- After a warp, seen by the camera's focus jumping, the weather is there at once; else the old one goes, then the new
  one comes.
- The fog is the DS's formula with the depth of flat ground at the camera's focus, one share a row. The game fogs each
  pixel by its own depth, so trees and people nearer the camera are a little clearer there.
- Sprites move by the game's speeds, starts and lives, not by its draw order, so a frame does not match pixel for pixel.

Test: `weather_view`; with `PT_WEATHER_PICTURES=DIR` and `PT_ROM` it writes each kind over Route 201, to put beside
`tools/harness/weather_kinds.py`'s.

## Not done

The lightning of 4 and 17, the glow of 20, the breath of 24 and 25, the slow closing of the dark in 16, the layers of 8
and 13 behind the zone, 23's shake, the calendar's words, and the sounds of rain ([open-items.md](../open-items.md),
O95).
