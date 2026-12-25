# The field's light

The field is lit by the time of day: at night all of it, people too, is dark and blue. `confirmed` by
`tools/harness/field_light.py` where nothing else is said: beside Route 201 with the RTC's reading held at ten times.

- `data/arealight.narc` holds 4 sets of 15 rows as text: numbers with a comma after each, then `EOF`. A row is a time;
  four lights, each on or off (1 or 0), a color (3 numbers, 0-31) and a direction (3 numbers, 4096 is one); then four
  colors: diffuse, ambient, specular and emission. The colors' order is `likely`: it gives the game's picture.
- Times are the seconds of the day halved, 0-43200. The row in use is the first whose time is after now. When the time
  jumps, the game goes through the rows between, one each pass of 2 frames, forward and round.
- A zone's set is the last word of its area record ([maps.md](maps.md#areas)). 0 is outdoors; 1 is seen loaded in a
  house (zone 414); 2 is `likely`, from the ROM's data (22 zones); no area names 3.
- The row's four colors stand for those of a lit material: always on people and small effects, on the map and its
  buildings only with set 0 or 3. With 1 and 2, rooms and caves, those keep the model's own. The material's light bits
  still say which lights reach it. `likely`: white ground and the player (material lights: the first) have the game's
  color with the row's four; the rest is the explainer's reading.
- A direction's parts are divided by 8 and put in the hardware's signed 10-bit fields, where +1 comes out as -1
  (`likely`). So the third and fourth lights, whose z is 4096, shine north, on what faces the player.
- Only set 0's rows differ. The set is taken when the field loads: over an edge on foot it stays (`likely`).
- A lit vertex is the emission color, plus for each light the diffuse part, the ambient part
  ([models.md](models.md#lighting)) and the specular color times cos 2a, in 32nds, where a is the angle between the
  normal and the middle of the light's and the camera's directions. Each part's fraction is dropped once, after the
  angle. `confirmed`: this gives the white ground's color exactly at seven times.
- **People** are lit as they are drawn, turned to the camera: their normal is the line back to it, not south as in the
  model, so the first light, from above, reaches them. `confirmed` by `tools/harness/field_light_people.py`, the player
  on Route 201 at eight hours: 23 of the 24 color parts exactly, red at 18:00 one of 31 more than ours (not explained).
  With the same light a woman in Sandgem has the game's color at five hours (192 of 192 pixels each), and the player in
  the house (zone 414) has his picture's own colors, which is full light, as set 1 gives.

The engine: `formats::readAreaLights`, `assets::FieldLights`, `PlayDrawing::setTime`. It takes a new row at once, and
the set of the zone the player is in.
