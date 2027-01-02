# Play: the first playable build

`pt_play` walks the player around the overworld of the player's ROM: the field's step (`sim::Field`, the Lua rules of
`scripts/field/`, owned by `field-sim`), the player's controls (`src/input/`, [controls.md](controls.md)), and the zone
drawn around the player through the field camera ([overworld-view.md](overworld-view.md)), with the player's character
on it. Warps change zones. `pt_play --save FILE` starts from the player's battery save; the window opens on the title and the main menu ([title-screen.md](title-screen.md#flow)), NEW GAME asks for the names ([intro.md](intro.md)) and starts a new game, and `--new-game` starts one named by `--name` ([new-game.md](../re/new-game.md)). Speed is 1x to 10x, F5 and F9 save
and load the game's state in memory, and the rules reload when a file under `scripts/field/` changes, as in `pt_view`. `tools/bench.py --play N` measures it for R1.

## Parts

- `apps::Game` (`src/apps/play.*`): the field's world, read from the ROM once, its rules, its state, and the script
  state (saved flags and variables) the field places people by. It starts in the zone asked for, on the tile asked
  for or the zone's first warp, facing as asked, at the ground's height there, with a new game's script state (no
  flag set, every variable 0) unless a battery save gives one: `apps::startFromSave` takes the save's zone, the tile
  the game starts the player on when it is continued, its height and facing, its zone's map block
  ([map-blocks.md](map-blocks.md), In a save), and its variables and flags
  ([saves.md](../re/saves.md), read by `formats::readSave`). `Game::save` and `load` keep both states and the
  message box, whole or not at all. Nothing here draws.
- `apps::PlayDrawing`: what the renderer draws for a state. It reads the state and never changes it, so Accurate,
  Enhanced and the layout cannot change what the field does.
- `apps::Tour`: a fixed walk for the benchmark and for pictures without a window (`pt_play --tour`, `--picture`): it
  runs in one direction until the player bumps into something or 256 steps go by, then turns by a fixed sequence.

## The zone around the player

Every cell of the zone's grid within 768 units (one and a half blocks) of the player is drawn
(`assets::ZoneOptions::around`), whichever zone it belongs to. The field camera (each zone's setting,
[overworld-view.md](overworld-view.md#the-field-camera)) shows about 140 units to each side of the player and 120 ahead on
Route 201, so the cells drawn always cover the picture. The
camera looks at the player's drawn place (`sim::position`) at every step: that it follows the player with no lag or
bounds is `likely` from Route 201 and not checked elsewhere (O22).

### Loading ahead (O30)

Scenery is made on a worker thread (`std::async`) before it is needed, so that walking and warps do not stop a step:

- **Walking.** When the player has gone 192 units (a quarter of the radius) from the middle of what is drawn, the cells
  around the player are made on the worker; they are swapped in when done. They are needed only at 384 units.
- **Warps.** When the worker is free and the player stands within 16 tiles of a warp whose far side is neither drawn
  nor made, the far side is made: the cells around the arrival, and the characters of that zone's people. Up to eight
  made scenes are kept, the scenery drawn before among them, so going back out of a door costs nothing.
- **Installing** what the worker made is the main thread's: its textures go to the renderer, for at most 2 ms a call
  (a character's frames one at a time). Textures are kept by a hash of their texels and reused by the next scene, so a
  swap uploads only what is new. A texture nothing draws any more is let go when the picture after the one it was last
  drawn in has ended (`Renderer::endPicture`, then `PlayDrawing::pictureEnded`, after every picture shown), for then
  the device is done with it, and a swap does not wait; only past 256 such textures does a swap wait for the device
  itself.
- What is needed and not ready is made on the spot, as before; the worker shares the cache store, so it is finished
  first. Only the worker or the main thread uses the store at a time.

`pt_play --bench S --pace 10` steps at 10x rather than as fast as it can, as a player would meet the stalls;
`--load-now` turns loading ahead off, to measure what it saves:

20 seconds from each zone at 10x (11,970 steps), 2026-12-06, on a VM whose GPU (AMD Radeon, Renoir) is reached
through virgl: OpenGL draws on it, Vulkan has no path to it there (radv fails to open the virtual device) and draws in
software (llvmpipe). "Waited for" counts loads a step had to wait for; the longest call is the longest one call into
the drawing, uploads included:

| Zone | Loading | Scene loads | OpenGL (virgl): waited for, longest wait, longest call | Vulkan (llvmpipe): the same |
|---|---|---|---|---|
| 3 | ahead | 25 | 0, 0 ms, 4.2 ms | 0, 0 ms, 4.2 ms |
| 3 | `--load-now` | 2 | 1, 15.7 ms, 15.7 ms | 1, 18.4 ms, 18.5 ms |
| 4 | ahead | 1 | 0, 0 ms, 2.1 ms | 0, 0 ms, 5.1 ms |
| 4 | `--load-now` | 1 | 0, 0 ms, 0 ms | 0, 0 ms, 0 ms |
| 20 | ahead | 3 | 0, 2.3 ms, 2.3 ms | 0, 1.9 ms, 2.1 ms |
| 20 | `--load-now` | 3 | 1, 11.6 ms, 11.6 ms | 1, 7.6 ms, 7.6 ms |

Loading ahead makes more scenes than are drawn (warps' far sides, and edges the player turns back from); none was
waited for. Before textures were let go after the caller's wait, a swap waited for the device itself: 10 ms through
virgl, and OpenGL's longest call in zone 3 was 13.6 ms. (Measured while the bench still waited for the whole device
for each picture; see R1.) The 2 ms budget leaves every call under a third of a picture's
16.7 ms at 60 pictures a second; it is not tuned further. The tours are shorter than an earlier measurement on
llvmpipe alone (48-52 ms waits in zones 4 and 20 without loading ahead) because the zones' people now stand in the
tour's way.

The lamps, screens and fountains that move by themselves, and the textures that move, start their round again when the
field starts: after a warp, a battle or a picture over the whole screen ([moving-models.md](../re/moving-models.md)).
The drawing counts that round and no saved state has it, so after a rewind they may be at another frame of it.

## The player's character

Overworld characters are texture sets of frames in `data/mmodel/mmodel.narc`, drawn on a few shared models (files.md).
By the names in the files:

| Member | Holds | Confidence |
|---|---|---|
| 90 | `pl_boy01c.1` to `.32`, palette `pl_boy01c`: the player as a boy | `likely`, by name and frame count |
| 91 | `pl_girl01c.1` to `.32`: the player as a girl | `likely`, as 90 |
| 421 | `billboad`: one 32 by 32 unit quad, its node drawn by render command 0x07 (a billboard) | `likely`: render commands `confirmed` by `check_models.py`, the meaning of 0x07 from public documentation of the format |

Frame k of a set is its texture named `NAME.k` in the set's first palette. In each group of four (up, down, left,
right; walking 1-16, running 17-32) the first and third frames are the same picture, standing, and the second and
fourth put one foot or the other forward (`confirmed` for the walk: their texels, and the game shows them so, below).

**Which frame, when** (`tools/harness/character_frames.py`, from `grass-jit.dst`: every frame of a walk drawn, the
player's 32 frames decoded and matched texel by texel against the picture). The picture trails the game's state by 4
frames: the facing word and the first move of the position show that much later (`confirmed` by both). Counted from
the first frame of a step, the one before the position first moves:

- A walk of 16 frames stands for frames 0-6 and puts a foot forward for 7-14, then stands on 15 (`confirmed`: three
  tiles down and three left, no frame classed against it).
- Which foot follows a counter each object keeps, not the tile (`confirmed`, `tools/harness/character_cycle.py`): its
  billboard's frame (record + 0x108 + 4 points to it; +0xB6 the sequence, +0xB8 the frame) runs through the facing's
  16-frame sequence, the picture being the frame / 4. Walking it rises 1 every 2 DS frames (the field's objects tick
  at 30 Hz), 8 a step, wrapping, so steps alternate the halves: standing then the second picture, standing then the
  fourth. Standing keeps it. A turn sets it to 4, then 8. Facing down on one tile, a walk from frame 24 (as saved)
  leads with the fourth picture and one from frame 16 (written) with the second.
- A run uses sequence 4 + the facing (pictures 17-32) at 1 every 2 DS frames, 4 a step, so a run step holds one
  picture; starting a run keeps the place in the stride (walk frame 24 became run frame 89), stopping goes back to the
  walk's frame 0. Walking into a wall the player does not move and the frame rises 1 every 4 DS frames (`confirmed`,
  the same script). Pushing a boulder it rises as a walk's 8 and then stays (`confirmed`,
  `tools/harness/boulder_looks.py`).
- The field's state keeps the counter (`cycle` in `sim::FieldState` and `sim::Person`, 0-15 the walk's sequence, 16-31
  the run's), stepped by `scripts/field/step.lua` as above, and the drawing shows its picture: `cycle / 4` within the
  facing's group, standing on a whole half. A walk straight after a run starts at the walk's frame 0 like a stop, which
  is not measured ([O31](../open-items.md)). People who walk by themselves count as
  the player does.

**Where.** The billboard faces the camera at 1:1 (a 32 unit quad is 32 pixels; the game's is one row taller,
about 3%). Standing on open ground on Route 201 the game shows the player's sprite 5 pixels lower than a quad on the
feet would be, with the scenery in the same place (to a pixel); standing in Twinleaf's friend's doorway, the game shows
the sprite in front of the door, at the same place on the screen. The engine moves the quad 6 units south of the feet
and 10 units toward the camera along its line of sight (`likely`). The 10 is fitted: from 16 to 6 the sprite's place on
the screen is the same, and only what hides it changes. Beside the game's pictures at 22 places, 2026-12-25, with the
one value 10:

| Place | At 10 | At 16 |
|---|---|---|
| Under the lintels of houses in zones 411 (two) and 165 | the cap is hidden, as in the game | the cap shows |
| Doors in zones 418, 120 and 86 | the cap shows, as in the game | the same |
| Clerks behind the counters of zones 420 and 419 | hidden as far as in the game | more of them shows |
| Sunk in mud (371) and snow (340) | as many rows hidden as in the game | not compared again |
| Tall grass over the legs (342, two tiles) | as in the game | not compared |
| Open ground and rooms, behind and before people, the door and painting below (nine places) | as in the game | the same in the one compared |
| A building's door in Jubilife City (zone 3) | the face is hidden as in the game, but the top of the cap shows above the door | more of the face shows |

No distance from 16 to 0 hides that cap: the game's door is a pixel or two larger there than ours, as all its shapes are ([O286](../open-items.md)). Where 10
comes from in the game is not known: its code is read to add only the 6 south ([O31](../open-items.md)).
Models that do not face the camera are moved the same: beside the game's pictures a door (look 202, zone 305) stands in
the same place to the pixel, and a painting (look 203, zone 208) within a pixel. Without it the door was 5 pixels too
high and the painting behind its wall.

## People

The zone's people are the field's (`sim::FieldState::people`, `field-sim`'s `sim::Person`): placed from the zone's
events when the player enters it, each on its tile, facing as its event says, on the ground nearest its height, wearing
its look. The drawing only reads them: each person not hidden and within the drawn radius is drawn as the player is, at
`sim::position` of the person, with the frame its facing and motion give. They move by
their event's movement code (`sim::moveOwn`, called last in a frame, drawing from the wild state's field generator;
[field-movement.md](../re/field-movement.md#people-who-move-by-themselves)) and by scripts.

| Event field | Used as | Confidence |
|---|---|---|
| look | the character, by the look table below | `likely` |
| facing | 0 up, 1 down, 2 left, 3 right, the player's order; past 3, down | `guess` |
| height | whole units of a 16.16 value, the ground nearest it | `guess` (events.md) |

**The look table.** A look is turned into a texture set of `mmodel.narc` by a table in overlay 5 at 0x021FC9B4 (file
offset 0x2BC34): pairs of words {look, member}, 440 of them, ending with look 0xFFFF. Look 0 is member 90 (`pl_boy01c`)
and look 263 member 91 (`pl_girl01c`); looks 1 to 12 are members 0 to 11 in order. `likely`: found by searching the code
for a table that counts up and names members, and every member it names is a texture set of characters; not yet seen
used in the harness.

The table has gaps ([looks.md](../re/looks.md)). Boards (looks 91-96, 183, 209, 262: signboards, a mailbox) are
models of `fldeff.narc` by two tables of overlay 5 (`assets::readBoards`), drawn upright, never as billboards, moved
from the middle of their tile by the table's offset (2 units north for 91-96). Looks 101 to 116 are a saved variable's
look, resolved when the person is placed. The field places people by `Game`'s script state: a save's flags hide people
and its variables give them their looks. A zone's level scripts run as the game runs them, the entry's before its
people are placed ([field-movement.md](../re/field-movement.md#level-scripts)), so a variable one sets on entering (as
Route 201 sets 0x4020) gives its look. The field keeps the variable's look, so the drawing takes the variable's value now
and reads that look's pictures when a person first has it (`play_test`, `drawnVariableLook`). A berry patch (look 100)
is drawn as its plant, with the soil under it ([berries.md](berries.md#sprites)).

A set is drawn on the model that the game's tables give its look ([looks.md](../re/looks.md#models),
`assets::readLookModels`): a person's billboard, an item ball's of half the size, a painting that does not face the
camera. A set with no numbered frames is one frame, the model wearing the textures it names, or the set's one texture.
Sets of 16 frames or more use the player's order of frames; sets of 4 to 15, one frame a facing; fewer, the first (a
`guess`). Signs (the events' sign section) have no models: they are not drawn. A person whose event flag is set is not
shown by the game (looks.md, `likely`); flags are not read yet, so every person is drawn.

## Talking

`Game::step(input, confirm)` runs a frame in this order, as the field and the script runner ask
([field-movement.md](../re/field-movement.md), [script-runner.md](script-runner.md)):

1. Confirm or Cancel pressed: while the box's page prints, the press speeds it and goes no further; if the box has
   pages after the one shown, it turns the page and goes no further; if the text ends at a wait, it ends that wait.
   Otherwise, for Confirm, the field is asked to talk (`FieldWorld::talk`: the person ahead's script starts if the player stands
   and none runs, or with no one there a field move's script by the faced tile, given the badges and whether a party
   member knows Surf; field-movement.md, Facing a field move's tile), and the press is the scripts' too.
   The field's own starts (a level script's row, a trainer who sees the player, talking, the menu) wait while a
   message is up. A picture that command 53 left holds nobody: it goes as the shop closes (`Game::closeShop`,
   `closeGoodsShop`) and at the latest as the script ends (`Game::dropPicture`; `tests/mart_box_test.cpp`), also
   when a signboard was read before: its closed board stays built and holds nothing. The game keeps such a picture
   after a script that ends with no shop; no script of the ROM does so.
2. The scripts' frame (`script::step`), told that the message is out when the box shows its last page, the press,
   and that the player is still when standing; it may ask a present person's movement code (`sim::movementOf`,
   command 685) and a trainer's battle kind word (`trainerKinds`, the word at +0x10 of the trainer's record in
   `trdata.narc`, command 233).
3. What the scripts asked of the field (`FieldWorld::follow`: command 104's turn, and forgetting the talk at the end).
4. The field's step, which reads no pad while a script runs.

The box (`apps::MessageBox`) is simulation state: the message the scripts show (command 44 sets it, 52 clears it), its
page and how many it has, the letters printed and the timing of the next. Letters print at the text speed, and A or B
speeds them (re/options.md, Text speed in the field). The message is out when its last page is printed, or, if its text
ends at a wait, 4 or 6 frames after the keys are read with the press that wait takes (re/talking.md, The message's
keys). The keys are read every second frame, and a page turns on such a frame. A press gone before the next read, which
the game misses, still counts at that read: a PC's key can be that quick. A message command 43 shows
(`Message::atOnce`) opens on its last page with every letter printed, as the game draws it whole
(script-commands/000-099.md, Command 43). A page ends at the text's waits for a new box (0x25BC), two lines a page
(`confirmed`, `tools/harness/message_pages.py`: the rival's mother's message 0, bank 555, is 4 pages of 2, 1, 2 and 2
lines in the game, the box closing on the press after the last, as `pagesOf` splits it; the lines start 10 rows into
the box, 16 apart). A page after a wait to scroll (0x25BD) moves up under the line before it (re/options.md, Text speed
in the field).

`messagePicture` draws the page as the game does, from the ROM (`readMessageArt`): the frame's tiles and palette from
`graphic/pl_winframe.narc` (members style+2 and style+25; the archive holds 20 styles), the window's colours from
`graphic/pl_font.narc` member 7 (paper colour 15, letters 1, shadow 2). The box is screen tile rows 18 to 23, 256 by
48 pixels at (0, 144); the frame surrounds a window of 27 by 4 tiles at tile (2, 19), the text starting at its
corner. `confirmed` for style 0 by `tools/harness/message_frame.py`: the game's tile map, tiles and palettes as
said, and with `pt_play --message 555,0,2 --picture OUT` the engine's box equals the game's, pixel for pixel, but
for the page's arrow, which that picture leaves out. The style is the player's choice in the
options (O101). The archive holds 20 frame tile sets and 20 palettes, so the engine offers styles
0-19, though the option's 5 bits could name 32: that 20 are offered is a `guess`.

The arrow: beside a page that ends at a wait, 2 by 2 tiles stand over the frame's right side (columns 30 and 31, rows
21 and 22). They are member 22 of `graphic/pl_winframe.narc`, three pictures of four tiles in the frame's colours;
colour 0 leaves the frame's own, and the picture stands 3 pixels further left than its tiles. The first comes a frame
after the last letter's wait, then 0, 1, 2, 1 round and round, 36 frames a round. `confirmed` by
`tools/harness/message_arrow.py`; the game's changes are 8 and 10 frames apart in turn, ours 9. The Spear Pillar scene
draws it too; the other screens with pages do not.

Names: a buffer command in the text (group 0x01, `docs/re/text.md`) draws the message buffer its first parameter
names, where it stands, in the same font. `confirmed` for command 0x0103 by `tools/harness/message_names.py`: with
names of our own written into the save in RAM before the talk, the rival's mother's first page shows the player's
name (block 0 + 0x68) for buffer 0 and the name at block 0 + 0x27E8 (the rival's, by the scene) for buffer 1, and
`pt_play --message 555,0,0 --buffer 0=... --buffer 1=...` gives the game's page pixel for pixel. The other kinds of
group 0x01 are drawn the same way, a `guess` that the low byte only says what was put in the buffer. The box takes
the buffers' text when the message is shown (`MessageBox::buffers`, taken again from the scripts on load): a buffer
the scripts mark with the player's name (command 205) holds `PlayOptions::playerName`, from the save's block 0 +
0x68 (`startFromSave`, which also gives the scripts the player's gender from 0x80), and one marked with the rival's
(command 206) holds `PlayOptions::rivalName`, from block 0 + 0x27E8. A buffer marked by 207 or 220 holds the
letters of its entry of bank 553 or 412 (the species' name), one marked by 213 its value in decimal digits, and
one marked by 214 the nickname of that party member, up to its 0xFFFF (script-commands/200-299.md, Command 207, Command 220 and Command 213,
Commands 154, 214 and 197). The scripts get each party member's species and four moves. Colours: the colour command (0xFF00) draws
the letters after it in the window's colours 2p+1 and 2p+2, and 255 goes back to 1 and 2, as the signboard does
(field-menus.md). `confirmed` on the starter screen's question, whose species is red in the game's picture and the
engine's ([starter-screen.md](starter-screen.md), Checked). `PlayDrawing` puts the picture at the bottom of the screen, a textured quad
placed through the inverse of the field's view.

A script that stops on a command with no meaning yet drops every running script (After an error, below);
`Game::scriptError` keeps the error, `pt_play` tells the player and shows it in the title. In a new game's state the
rival's mother (zone 412) shows her first message, the rival's name in buffer 1, through its four pages to the end
of her script; the person at (5, 5) of zone 417 talks through four pages to the end (`tests/play_test.cpp`). `pt_play --picture OUT --talk --facing up --zone 417 --at 5,6 --steps 30`
draws that talk's first page. `--keys STEP:KEY,...` presses keys on those steps (a, b, the pad's u d l r, m for
Menu), `FIRST-LAST:KEY` holding one from its first step to its last; it steps the field menus first as play does and
prints the sounds and the cry they start, and when 782's phrase screen and 299's autograph screen open and close
([field-menus.md](field-menus.md), The phrase screen and The autograph screen). The picture then has the open menu or
screen over the field, as the window does; the records, tower and mart screens, which are not field menus, it leaves out.

`Game::heard()` gives the sounds and cries of the last step: the scripts' and sound 1500 on each page turn, none on the
press that closes the box (`confirmed`, `message_frame.py`). Nothing plays them yet (O35).

The scripts see the keys newly pressed each step (`script::Input::pressed`, read by signs' 58 and 59): a direction or
run (as B) on the step it is first held, and A when a confirm press is not taken by turning a page. The field input
has no X (O48).

## After an error

Play goes on after an error; the game has no such case, so this is the engine's own rule. The tests and `pt_story` use
`Game::step`, which still returns every error.

- **A failed step changes nothing.** `Game::step` works on copies, and puts back the few members it changes in place.
- **A dropped script leaves nothing.** `script::dropScripts` clears every running script with its fade, blank screens,
  closed map, boxes, screens, hold and music. What the script already did (flags, items, money) stays. If it had warped
  the player, they go back to the tile where it began (`ScriptState::startedAt`, in the saved state).
- **It does not start again at once.** The number of a dropped script and the trainers who saw the player are kept in
  `ScriptState::refused` until another zone is entered: a level script row does not start such a script, and such a
  trainer does not see the player. Talking to them still works.
- **The step past.** When a step fails, `pt_play` calls `Game::stepPast`: it drops the running scripts and makes the
  frame without starting a script, a talk or a battle. The player's input still counts, so an error that comes back at
  every frame does not hold them.
- **A battle that cannot go on** (its screen does not open or cannot be drawn) is left by `Game::leaveBattle`: a run,
  with no prize and no loss, and its script is dropped. A choice the battle refuses leaves the menu up. In play the
  battle goes on past a rule that is not measured ([battle-engine.md](battle-engine.md), Playing on), so a refusal is
  rare. When even playing on finds nothing, the battle is left: `Game::battleStuck` tries each choice on a copy, and
  none is taken: no move at any foe, no member to send in and, in a wild battle, no run. The game's own refusals, such
  as running from a trainer, never end a battle.
- **The picture.** A part that cannot be drawn is left out. If the field itself cannot be drawn, or the step past fails
  too, the player goes back to the last good state: the one play keeps in memory, about once a second, while the player
  stands in a field that steps and draws. The save file is never written after an error unless the player saves.
- **The notice.** A line over the picture for 4 seconds, once for each error (again only when it has not come for 10
  seconds). The whole reason goes to stderr.

Dropping the script was chosen over an offer to go back, because it loses nothing the player did. `--stop-on-error`
keeps the old stop for work on the rules files: a failed step stops the field until they change, and a picture that
cannot be drawn ends the program. `tests/play_drop_test.cpp` checks each rule but those of the picture.

## Wild battles

`Game` keeps the party (from the save, `startFromSave`), the field generator and the battle in `sim::wild::State`, saved
with the rest. After a field step that ends one tile on, with no script running, the encounter check may start a battle
([encounters.md](../re/encounters.md), The engine's rule). While it is on, `step` changes nothing: the field, its people
and the scripts wait, and `choose` plays a turn with the player's move. When a side faints the field goes on from the
state it stood in, and the party holds the HP and PP the battle left. `battle()` is the plain state battle drawing
reads. A battle a script asks for (`ScriptState::battle`, commands 229, 239 and 672) begins on the frame after the
script's, as a single trainer battle, or a double one for a trainer of battle kind 2 (`doubles()`, whose turns
`chooseDouble` plays and `replaceDouble` refills, the field waiting as for a single one); when it ends, `battleResult` gets 1 (won) or 2 (lost) and the request is cleared,
which ends the script's wait. A Pokémon a script gives (command 150, `ScriptState::gift`) is built and added
(`sim::wild::receive`) on the next frame, or dropped with six in the party, and `script::giftTaken` tells the
scripts which. While `ScriptState::screensBlank` is set (command 337 until a fade starts), `pt_play` draws both
screens black, and so while `ScriptState::fieldClosed` is (command 504 until 161; O135). A lost wild battle wakes the player at the respawn (battle.md, Losing): `choose` takes
the money, moves the field to the respawn entry's tile facing up, clears flag 0x961, sets variable 0x403F to 0 and
starts field script 0x7E4 (home) or 0x7E5; entering a zone updates the respawn id (`sim::wild::entered`). The black
screen that waits for A first is not drawn. The Pokémon Center's script runs to its end, and its heal (command 334,
`ScriptState::heal`) gives every member full HP and each move its most PP, and takes its status; home's
script stops at command 78, which has no meaning yet, so a player who wakes at home is not healed (O44). Game gives the
scripts the badges, the zone and the party's size as its count of members that are not eggs (no eggs are played). The scripts read the player's tile (`script::Input::playerAt`) from the field. The save's bag is kept in
`sim::wild::State::bag`, pocket by pocket ([saves.md](../re/saves.md#the-bag)); nothing uses it yet (O56).
Double battles, and a trainer's third Pokémon and on, are not played (O44).

## R1

`tools/bench.py --play N` runs `pt_play --bench` for each renderer: the tour from zone N, every step stepped by the
Lua rules and drawn, a picture ended every 10 steps (10x at 60 pictures a second) as a window's swap ends one, scene
loads included. `tools/check.py` runs it from zone 3 with `--require 10` when `PT_ROM` is set and a graphics card is
there. Its line of JSON says where a step's time goes (`ms_per_step_in`): the field's step, building the scene, the
renderer's draw calls, and ending pictures.

**Ending a picture** (`Renderer::endPicture`) waits until what was drawn for the pictures before it is done, not
its own draws: one picture is under way on the device while the next is drawn, as with a swap chain. OpenGL puts a
fence after each picture and waits for the one before; Vulkan waits for the frame of the last picture's last draw,
unless as many draws as it has frames came since, when that wait has been done already. The window does the same
after each present, which is also when textures nothing draws are let go.

Before this the bench waited for the whole device for each picture (`glFinish`, or every frame's fence). Through
virgl that costs a fixed 10 ms however little was drawn (10.2 ms after one step drawn, 13 ms after 40), and that
alone held OpenGL near the floor. Zone 3, 10 seconds, scale 1, 2026-12-07, the virgl VM of the Loading ahead section,
in ms a step:

| Renderer | Ending a picture | Steps/s | Speed | Step | Scene | Draw calls | Waiting |
|---|---|---|---|---|---|---|---|
| OpenGL (virgl) | the whole device | 666 | 11.1x | 0.005 | 0.040 | 0.236 | 1.222 |
| OpenGL (virgl) | `endPicture` | 2,061 | 34.4x | 0.004 | 0.034 | 0.215 | 0.232 |
| Vulkan (llvmpipe) | `endPicture` | 963 | 16.1x | 0.005 | 0.043 | 0.984 | 0.006 |

Vulkan on llvmpipe draws on the processor, inside its draw calls, so ending a picture changes nothing there (16.9x
before). In `tools/check.py`, beside the build and tests, the same runs gave 28.5x and 10.6x: llvmpipe is the one near
the floor on this VM, and it has no graphics card to measure; Vulkan on a real one is O33's.

**Vulkan through Venus.** Once the VM's Vulkan reached its GPU (Virtio-GPU Venus, 2026-12-06), the bench made 10
steps in 72 s: 7.1 s a step in the scene, all of it the first call making the zone's 316 textures. Each texture made
its own host buffer to copy from, about 140 ms through Venus, and waited for its copy, about 90 ms (the image itself,
1.8 ms). Textures are now copied from one 16 MB staging ring made with the renderer, each copy submitted without a
wait; the ring waits only when it comes round to a copy still under way, and a texture larger than it gets a buffer
of its own as before. That gave 676 and 683 steps/s (11.3x, 11.4x), 1.40 ms a step in the draw calls, which were
waiting on the device, not copying (with the vertex copy left out they were no faster): with 3 frames each draw waits
for the one three back. Vulkan now keeps 12 draws under way, more than a picture's 10 at 10x, so only `endPicture`
waits, for the picture before (6 frames gave 29x). Zone 3, 3 seconds, scale 1, two runs through `tools/bench.py`:
Vulkan (Venus) 2,174 and 2,456 steps/s (36.3x, 41.1x), 0.41-0.46 ms a step; OpenGL (virgl) 28.6x and 27.8x.

Measured 2026-12-06 on the machine `docs/harness.md` names (Intel Iris Pro Graphics 580), 10 seconds, Lua 5.4, before loading ahead (the longest scene load was then a stall of the step):

| From zone | Up to triangles | Scene loads (longest) | Scale | Vulkan | OpenGL |
|---|---|---|---|---|---|
| 3 | 21,223 | 6 (77 ms) | 1 | 2,483 steps/s (41.5x) | 1,825 steps/s (30.5x) |
| 4, warping out to 3 | 21,223 | 7 (74 ms) | 1 | 2,616 steps/s (43.7x) | 1,766 steps/s (29.5x) |
| 20, warping through 6 to 3 | 20,798 | 37 (75 ms) | 1 | 4,142 steps/s (69.2x) | 3,290 steps/s (55.0x) |
| 3 | 21,223 | | 4 | 1,430 steps/s (23.9x) | 862 steps/s (14.4x) |

These were measured with the field's movement only. The tour talks to no one, so the scripts' frame adds little;
encounters and battles come into the same measurement as they land in `Game`.
