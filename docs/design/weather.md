# The field's weather in play

`apps/weather_view.h` draws the zone's weather ([re/field-weather.md](../re/field-weather.md)) as one 256x192 picture
over the field, under the message box: the kind's layer, then its sprites. The fog and the layers of 8 and 13 are drawn
with the zone (`PlayDrawing::setWeather`). All of it is a picture only: it keeps its own random numbers and nothing in
the simulation reads it.

- The word is `sim::FieldState::weather`, or 717's effect while it holds. `FieldWorld::enter` applies Flash's and
  Defog's flags, and `entered` clears them on a warp out of the caves.
- In the five zones that follow the calendar it is the day's, read on entering. The day is `FieldState::calendarDay`,
  saved with the state; play sets it each frame from its own clock (berries.md, The state clock), whose first reading
  is an input. The simulation does read the word: Flash's and Defog's use, command 789 and the battle's weather.
- It goes a step every second frame of the field, as the game's (field-weather.md, Its clock); what stays over the ground
  moves with it every frame.
- After a warp, seen by the camera's focus jumping, the weather is there at once; else the old one goes, then the new
  one comes, 15 steps after. The game waits 3 to 6 steps before the old one goes, which is not made.
- The fog is the renderer's (`render::Fog`), by each pixel's depth, with the kind's density table at its level.
- The layers of 8 and 13 lie behind the zone, just before the far plane, and show where nothing else is drawn. They come
  in from black. Beside the game at zone 220's (31, 12) the sky's rows have the same colors, and the fog in zones 288
  (110, 500) and 354 (391, 724) lies on the same ground.
- The lightning of 4 and 17 is a picture of its own under the others (`WeatherView::light`), whose colors the renderer
  adds (`render::Blend::Add`).
- Sprites move by the game's speeds, starts and lives, not by its draw order, so a frame does not match pixel for pixel.

Test: `weather_view`; with `PT_WEATHER_PICTURES=DIR` and `PT_ROM` it writes each kind over Route 201, to put beside
`tools/harness/weather_kinds.py`'s.

## Not done

The thunder's sounds, the glow of 20, the breath of 24 and 25, the slow closing of the dark in 16, 23's
shake, and the sounds of rain ([open-items.md](../open-items.md), O95).
