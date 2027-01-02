# Battle view

A battle drawn on one screen ([pc.md](pc.md) R2, R3): what the game shows on its main screen, from the player's ROM,
with the lower screen's commands moved onto it as a menu. The view reads the battle; it never changes it.

## The picture

`apps::battlePicture` makes the DS's 256 x 192 main screen from `apps::BattleArt`: the background, then the other
side's Pokémon, then the player's, the HP boxes, then the message box. `pt_battle_view` writes it as a picture for comparing with the game's.

Evidence is `tools/harness/view_battle_picture.py`, run on two battles while the game asks for the player's command:
the wild one of `wild-jit.dst` (Turtwig against Starly) and the rival's of `battle-jit.dst` (Turtwig against Chimchar).
The game's picture is taken with only BG0 (the 3D layer the Pokémon are drawn on), BG1 (the message box), BG3 and
the objects (the HP boxes) shown.

**Background** (`assets::battleBackground`). From `battle/graphic/pl_batt_bg.narc`: tiles member background + 3,
screen member 2 (the same for every background), colours member 0xAC + 3 x background + time of day, the screen's top
left 256 x 192, the backdrop where a tile's colour is 0. `confirmed` for background 0 by day in both battles: BG3's
screen in VRAM is member 2, its colours 0-111 are member 0xAC, and the tiles shown are member 3's but under the two
platforms. Other times of day (members + 1 and + 2) are a `guess`, not run.

**Platforms** (`assets::battlePlatform`). Two cells from `battle/graphic/pl_batt_obj.narc`, picked by the battle's
platform kind (0-23) through tables in overlay 16 (`assets::readPlatformTables`): the tiles member from the side's
u16 table (0x0227009C for the player's side, 0x0227006C for the other), the cells member 0x80 or 0x83 (cell 0), and
the colours from the table at 0x02270134, three a kind (day, evening, night). In both battles the game shows the
platforms in BG3, its 8-bit tiles holding the platforms' 4-bit tiles shifted to colours 0x70-0x7F, which hold the
platforms' colours. `confirmed`: kind 2 (members 127 and 130, colours member 1) in the wild battle and kind 0 (135 and
136, colours 7) in the rival's. With them the engine's whole picture equals the game's but for the shadow under the
other side's Pokémon: 64 and 68 pixels. Each cell's origin rests at (64, 136) for the player's side and (192, 88) for
the other.
Kind 23's other-side platform (member 176) is blank.

**Sprites** (`assets::pokemonSprite`). From `poketool/pokegra/pl_pokegra.narc`, six members a species: back female,
back male or genderless, front female, front male or genderless, colours, shiny colours. A female-only species has its
sprites in the female members alone, which are drawn whichever gender is asked. The tiles are scrambled (graphics-2d.md) and hold two 80 x 80 frames side by
side; the still picture is the left one. `confirmed`: the engine's sprites equal the game's in every pixel they cover,
2,483 in the wild battle and 2,470 in the rival's (male Starly and Chimchar from the front, Turtwig from behind).

**Placement.** A sprite's frame is drawn with its top left at (24, 73) for the player's and (152, 11) for the other
side's, lowered by its height less its rise. Its height is the byte of `poketool/pokegra/height.narc` member species x 4
+ the same choice as above, and equals the frame's blank rows below the sprite for all 960 sprites drawn
(`tests/battle_view_test.cpp`). Its rise is the signed byte at + 0x56 of the species' record of 0x59
bytes in `poketool/poke_edit/pl_poke_data.narc`: `confirmed` by `tools/harness/view_battle_rise.py`, where every pixel of
species 396, 130, 109 and 20 from the front is on that row. `poke_yofs.narc` has other values for 82 species, 130 (0
against -8), 109 (16 against 9) and 20 (0 against 1) among them, and is not used. Starly (height 20, rise 1, at row 30),
Chimchar (18, 2, row 27) and Turtwig (8, 1, row 80) fit both. The player's sprite bobs in the game, its top going 80, 81, 82, 81 and back over about 36 frames; the
engine draws it at the top of its bob (O41).

**Forms.** Twelve species have a picture for each form in `poketool/pokegra/pl_otherpoke.narc` (253 members, each
picture and each set of 16 colours a member of its own, scrambled as above). F is the form, B 0 from behind and 1 from the
front, S 0 plain and 1 shiny:

| Species | Forms | Picture | Colours |
|---|---|---|---|
| Deoxys (386) | 4 | 0 + 2F + B | 154 + S |
| Unown (201) | 28 | 8 + 2F + B | 156 + S |
| Castform (351) | 4 | 64 + F + 4B | 158 + F + 4S |
| Burmy (412) | 3 | 72 + 2F + B | 166 + 2F + S |
| Wormadam (413) | 3 | 78 + 2F + B | 172 + 2F + S |
| Shellos (422) | 2 | 84 + F + 2B | 178 + 2F + S |
| Gastrodon (423) | 2 | 88 + F + 2B | 182 + 2F + S |
| Cherrim (421) | 2 | 92 + F + 2B | 186 + F + 2S |
| Arceus (493) | 18 | 96 + 2F + B | 190 + 2F + S |
| Shaymin (492) | 2 | 134 + 2F + B | 228 + 2F + S |
| Rotom (479) | 6 | 138 + 2F + B | 232 + 2F + S |
| Giratina (487) | 2 | 150 + 2F + B | 244 + 2F + S |

`confirmed` by `tools/harness/view_battle_forms.py` (2026-12-24) for the front of each species' last form in its plain
colours: the members the game names, every pixel, and the row. The other forms, the backs and the shiny colours are
`likely`: the explainer read them, and each picture's other colour sets leave outlines in stray colours. The height is
the byte of `height_o.narc`'s member of the picture's number, from Shaymin's on two later. It equals the blank rows
below the picture for all but Rotom's fronts of forms 2 and 3, whose heights the ROM has the other way round. The
battle, the cut-in of a field move, the Hall of Fame and the Pokédex view ask for the Pokémon's form; a picture that
cannot be read is left out and the scene goes on (`assets::spriteOrClear`). `battle_view_test` reads every species in
every form, side, gender and colour, and `battle_screen_forms_test.cpp` opens a battle in play with each of the
thirteen.

**Colours.** A Pokémon has its shiny colours when the two halves of its personality and the two of a trainer's id xor to
under 8 (`sim::battle::isShiny`): its own trainer's id, for a wild one the player's. A trainer's Pokémon is built not to
be shiny ([trainers.md](../re/trainers.md)) and is drawn plain. Spinda (327) has four spots on its front picture. Spot k
takes byte k of the personality, the lowest first: its low four bits less 8 shift the spot in x, its high four less 8 in
y. The pixels of each are a list in ARM9, x and y a byte each up to 0xFF, by the four pointers at 0x021007A4; in a spot
the colours 1, 2 and 3 of the picture become 6, 7 and 8. `confirmed` by
`tools/harness/view_battle_colours.py` (2026-12-24): one wild Pokémon in every pixel, plain with an xor of 8 and shiny
with 7, the player's id written before the battle, and one Spinda with its spots.

**Shadow.** The other side's Pokémon has a shadow under it, drawn before it: a 64 x 16 picture of
`poketool/pokegra/pl_otherpoke.narc` (member 251, colours 252) whose size is the byte at + 0x58 of the species' record
in `pl_poke_data.narc` (0 none) and whose place is the signed byte at + 0x57, dots to the right. The player's has none.
In a double battle it stands one row lower than in a single one (`confirmed`, both foes of
`tools/harness/view_battle_double.py`).

**Place** (`apps::Game::battlePlace`). The background is bits 7-11 of the zone's header at + 0x16, and 1 on the water.
The platforms' kind is the battle's terrain (saves.md, Terrain): from the tile the player stands on, else from the
background. `likely`: the explainer read both, and background 0 with kind 2 is the measured battle of Route 201's
grass. The time of day picks the colours: 0 from 4 to 16 o'clock, 1 from 17 to 19, 2 at night (`guess` for the hours,
which are command 438's). A Frontier facility's own background is not used.

**The way in** (`apps::wayInPieces`, `apps::WayInDrawing`). The battle's music starts and the field's last picture
blinks twice, 5, 10 and 16 sixteenths of black or white at frames 17, 19 and 21, back at 27, 29 and 31, and again 20
later. Then one of twelve ways takes the picture apart until the screen is black; the battle's first picture comes 63
frames after. The number is 0, 2 on water or 4 in a cave (terrains 7 and 5), 1 more when the foe's first Pokémon has a
higher level than the player's, which also makes the blinks white, and 6 more against a trainer.

| Way | After the blinks | Black at |
|---|---|---|
| 0, 1 | Strips of 5 or 2 rows go opposite ways, out and back, then off the screen | 86 |
| 2, 3 | From the second blink on, rows wave by 12 dots over 96 rows or 15 over 64; then three bands go black from their top | 77 |
| 4, 5 | A circle closes on the middle in 12 steps | 81 |
| 6 | A ball grows in the middle, turning once; the halves of the picture go apart with half a ball each | 100 |
| 7 | Two balls cross, turning twice; the halves close on the top left and bottom right corners | 100 |
| 8 | Rows wave in woven pairs; a ball comes up see-through, and black grows from its middle | 93 |
| 9 | The same waves; three balls rise in turn, a black column behind each | 100 |
| 10 | A ball falls and grows; a circle closes from above | 101 |
| 11 | Three balls fall; 48 black squares fill the screen from the bottom row up | 178 |

`confirmed` by `tools/harness/view_battle_opening.py` for ways 0 and 6 (which the wild and the trainer's battle pick),
the blinks and the frames; the others' pictures were taken with its `--way`, all in the rival's house, and the places
and speeds in `battle_way_in.cpp` are read off them. Which ground and level picks which is `likely` (the explainer's
reading). The game also moves the camera during some ways; in the house nothing of it is seen, and the engine leaves
it out. The balls are `graphic/field_encounteffect.narc`'s: colours 0, tiles 2 and 5, cells 4 and 7; way 28's sign is
colours 1, tiles 8 and cells 10.

A Gym Leader has a way by their class: 12 to 19 for classes 0x3E, 0x4A to 0x4E, 0x40 and 0x4F. All play the same steps,
with their own band, picture and name. Frames are counted from the way's start:

| Frame | What |
|---|---|
| 19-33 | One white blink |
| 42-54 | A band on rows 42-101 comes in from the right with a jagged edge; its lines run left 30 dots every 2 frames |
| 79, 85, 91 | An outline of the VS sign appears twice as large and shrinks to its size in 12 frames; the solid sign from 97 |
| 111-121 | The leader's picture, nearly black, slides in from the right, past its place and back |
| 147-161 | A white flash; behind it the leader gets their colours, the field goes dark and the name shows |
| 217-245 | The screen goes white, and stays white until the battle |

`confirmed` for way 12 by the sprites, registers and pictures of `view_battle_opening.py --way 12`, every frame; the
seven others by one picture in eight. The files, in the same archive: a leader's band is colours, tiles and screen
from 15, 3 a leader; the picture is colours, tiles, cells and animation from 55, 4 a leader; the sign is 51 to 53.

The League has ways 20 to 24, for classes 0x41 to 0x45:

| Frame | What |
|---|---|
| 21-35 | One white blink; behind it the field goes dark, 12 of 16 |
| 45-57 | The player from the left and the foe from the right, nearly black, each on half of a band, past their places and back |
| 48-221 | The name shows |
| 51, 57, 63 | The VS sign's outlines, as a leader's; the solid sign from 69 |
| 119-139 | A white flash; behind it the two get their colours. From 123 the band's colours change every 2 frames |
| 161 | The halves shake against each other, 4 frames each way; more from 205 |
| 225-237 | They leave by the top left and the bottom right, as the screen goes white |

The Champion's shakes more from 173, loses the name at 176, leaves from 179 and is white at 191. `confirmed` for ways
20 and 24 by the sprites of every frame; the way out is fitted within a dot. The band's halves are cells 0-11 and
12-22 of 41, tiles 40, colours 39 for way 20 and 43 to 46 for the others; the foes' pictures are from 87, 4 files
each. The player's are tiles 148 and cells 149, a girl's 152 and 153, in the colours of their front picture
(`poketool/trgra/trfgra.narc` 1; a girl's 6 is `likely`). The game also draws fire about the sign and lines of light
behind the band, from particle files (107 and 108): not drawn (O279).

The others, after one white blink (25, 26), two black ones (27) or two white ones:

| Way | Who | After the blinks | Covered at |
|---|---|---|---|
| 25, 26 | Some legendary Pokémon | Not drawn (O279): the game cuts between cameras, or draws back from the player, and smears the pictures; the engine fades the field to white | 171, 269 |
| 27 | Team Galactic's grunts, classes 0x49 and 0x59 | Six balls fly past, turning and shrinking from twice their size; from 124 four black fans close on the diagonals in 12 steps | 151 |
| 28 | Its commanders and boss, 0x48, 0x57, 0x58 and 0x56 | The team's sign comes up see-through in 15 steps from 59; from 123 it goes to blocks of up to 15 dots, and eight black fans fill the screen in 16 | 157 |
| 29 | Two trainers | A ball comes up see-through in 12 steps from 58; it shrinks as a circle closes about it | 97 |
| 30 | Another double battle | Four balls leave the middle at 59, up, down, left and right; from 68 the four fans, in 8 steps | 87 |

`confirmed` by the sprites, blending, windows and mosaic of every frame, with `--way`. Which class or battle has which
way is `likely` (the explainer's reading). `battle_way_in_test` checks the choice, the brightness and the places.

**Opening** (`apps::BattleOpening`, `apps::playOpening`). A single battle opens as the game's does. Its parts have
their own clocks and run beside the lines. Times are frames from the battle's first picture, `confirmed` by
`tools/harness/view_battle_opening.py` (wild 396 and trainer 195, 2026-12-24) for the sounds, the lines and the balls'
opening, and read off the same runs' pictures and objects for the places; most steps come every second frame.

| From | What |
|---|---|
| 0 | The ground and the platforms are white, the message box black. Sound 0x84F at 1, 0x850 at 44 |
| 54 | The platforms come in 8 dots a step, 34 steps, the foe's from the left and the player's from the right, with who stands on them; the background drifts 4 dots a step to its rest |
| 58, 102 | The ground's colours come back, then the box's, 2 sixteenths a step |
| 121 | A wild Pokémon, till then half black, clears; it cries, its HP box comes in 24 dots a step, and its line (965) follows when its front animation ends (below) |
| 97 | A trainer's battle: both rows of six balls come in, bars first, 18 dots a step, and spread out. Sound 0x711, then 0x712 for each Pokémon and 0x713 for each empty place as it stops; both rows' balls sound as the player's row has them, whatever the foe's. The line (969) is at 100 |

Then a trainer's row goes, line 972 is said, the trainer steps off 5 dots a step and a ball opens where their Pokémon
will stand (46 frames after the start of the throw, sound 0x706); it grows from nothing in 8 steps, wholly in its
ball's colour (by item, `kBallColors` in overlay 16), which fades, and cries at full size; its box comes at 114. The player's part
is the same after line 979: their picture throws in eight pictures (`poketool/trgra/trbgra.narc`, five members a
player), the ball leaves the hand at 33, flies an arc of 20 steps that hangs 4 at its top, and opens at 94; the box
comes at 98 and the menu when its animation ends (below). The balls are `pl_batt_obj.narc`'s, four members an item
(`kBalls`); the rows' pictures are its members 340 (tiles), 341 (cells) and 110 (colours).

**In a double battle** (`playDoubleOpening`) the slide and the rows are the single battle's. Two trainers stand with
their middles at 216 and 176. The foes' row gives each of them three places, the first trainer's from the right end on
and the second's from the fourth place on, and shows no more than three of a party (`confirmed` by
`tools/harness/view_battle_double_opening.py` with parties of 1 to 5). The same check gives the times of the lines, the
balls and the cries below; the boxes' are read off two of its battles' pictures:

| From | What |
|---|---|
| 100 | The challenge, 3 frames after the rows' sound: line 992 for two trainers, 969 for one. Both came a frame later in one battle of seven |
| its letters and 150 | The foes' line, 991 or 973, and the throw. The balls open 48 and 73 frames after the line, at (216, 88) and (176, 80) |
| the first ball, 72 | The foes' boxes come in, the second 12 frames after the first |
| the foes' letters and 18 for 973, 120 for 991, or later when their animations end | The player's line, 978, and the throw of two balls. They open 98 and 123 frames after the line, at (40, 144) and (80, 152) |
| the first ball, 5 | The player's boxes, 12 frames apart |
| the line, 261 to 332 | The menu, when both animations have ended (The animation as one comes in) |

**Two wild Pokémon beside a companion** stand there from the start, as one does. `confirmed` by `field_wild_pair.py opening`
(two battles, 2026-12-26):

| From | What |
|---|---|
| 123 | Both cry, and both boxes come |
| 186, 189 | Line 967 names both: the longer of their front animations (`likely`) |
| the line, 277 | Line 993: the companion's Pokémon on its first page, the player's on its second |
| the line, 397 | The first of the player's side's balls opens, the second 25 frames later |
| the line, 567 | The menu |

The companion's own picture and throw are not drawn.

A page of 992 or 991 stays 104 frames before the next. A multi battle's opening is not measured, and has only
the foes' cries.

Which ball: the one the Pokémon was caught in where play caught it, else a Poké Ball. `battle_screen_opening_test.cpp`
checks the places and sounds, and with `PT_OPENING_PICTURES=DIR` writes each frame to compare. Not drawn: the
particles of the rush and of an opening ball, a multi battle's opening, and a Frontier trainer's name in its lines.
Beside the game's pictures of the player's house (trainer 195's, 2026-12-24) a trainer's slide is early: the player's
half by 2 frames, the foe's by 4; a wild battle's is on the frame.

**Messages.** The battle's message box is the field's ([play.md](play.md), Talking: frame style 0, the same tiles,
colours and window, the text at the same place), with one change: where the field's frame is clear (its colour 0),
the battle's shows the frame's colour 10. `confirmed` in both battles: BG1's frame tiles in VRAM are
`graphic/pl_winframe.narc` member 2's with every colour-0 pixel written as 10, palette 10's colours 1-15 are member 25's,
palette 11 holds `graphic/pl_font.narc` member 7's, and the engine's box with message 921 of bank 368 ("What will
{0} do?") and buffer 0 the species' name equals the game's in every pixel. Bank 368 of `msgdata/pl_msg.narc` is the
battle's: the game fetched entries 921 and 924-927 (the command words) from it while asking for the command, seen
by a harness hook on the message-fetch routine. With no line to show, as on a turn's
first frame, our box is drawn empty. Bank 412 entry s is species s's name: `confirmed` for Turtwig, 387,
whose name in buffer 0 the box shows (a nickname would take its place; not run). Whether the box follows the
player's frame style option is not known: the saves run have style 0. `pt_battle_view --message N` draws message N
of the battle's bank with the player's species' name.

**HP boxes** (`assets::readHpBoxArt`, `apps::hpBoxPicture`). Each box is two 64 x 64 objects side by side, its
128 tiles `battle/graphic/pl_batt_obj.narc` member 191 (the player's) or 188 (the other side's) in colours member 71,
with its top left at (128, 85) and (-6, 8). The game writes into the box's tiles:

- the name, `graphic/pl_font.narc` font 0 in a window 64 x 16 filled with colour 0xF, ink 0xE, shadow 2, at (24, 16)
  and (8, 16) of the box; longer names are cut at 64 pixels;
- the gender sign with "Lv", 16 x 16 at (88, 16) and (72, 16): tiles 0x3E-0x3F over 0x4A-0x4B (male), 0x3C-0x3D over
  0x48-0x49 (female), 0x40-0x41 over 0x4C-0x4D (none) of a strip of tiles in overlay 16 at 0x0226F6AC;
- the level, three 8-pixel slots from (104, 20) and (88, 20), left-aligned, digit d `pl_font.narc` member 4's tile d
  (its colour 0 as 0xF, 1 as 0xE, 2 as 2), empty slots 0xF;
- the HP bar, six strip tiles from (72, 32) and (56, 32): a tile showing n of its 8 pixels is strip tile base + n,
  base 0x02 (green) above 24 pixels filled, 0x0B (yellow) from 10, 0x14 (red) below; the pixels filled are HP x 48 /
  max HP rounded down, at least 1 while HP is above 0;
- on the player's box, the HP in three slots right-aligned from (64, 40) and the max HP left-aligned from (96, 40), the
  '/' between them the base art's; and the EXP bar, twelve strip tiles from (24, 48), base 0x1D, the EXP within the
  level x 96 / the EXP the level needs, empty at level 100.

`confirmed` as drawn in both battles: with Starly (level 3) or Chimchar (5) against Turtwig (6 at 23/23 HP, or 5 at
21/21), all male and at full HP, the engine's whole picture equals the game's but for the shadow, and the gender
tiles, full HP tiles (0x0A) and EXP tiles (five 0x25, one 0x1F, six 0x1D; none filled in the rival's) in VRAM are the
strip's. The HP colours and fill are `confirmed` at four levels by `tools/harness/view_battle_hp.py`: in the wild
battle with the Turtwig's HP (of 23) and the Starly's (of 16) written as each battler appears, before its box is made,
at 23 and 16 (green), 11 and 8 (yellow, 22 and 24 pixels), 2 and 1 (red, 4 and 3 pixels) and 0 and 0 (empty), both
boxes of the engine's picture equal the game's but for the shadow. Longer numbers, the female and genderless signs
and the name's cut are `likely`: read from the game's code by the explainer session, not run. The EXP values given to the engine in the
check are chosen to fill what the game's bar shows; reading the game's EXP is not done.

**Playing** (`apps::BattleScreen`, `apps::BattlePlay`). While `apps::Game` has a battle, `pt_play` draws the battle
screen in place of the field, from the battle's state, and the field waits. A Pokémon is named by its nickname, or by its species when it has none. The screen plays a list of beats, each a
line in the message box, an HP drain or a wait, then shows the command menu; the menu's choice goes to `Game::choose`,
and the turn it returns becomes the next beats. In order: the wild Pokémon's appearance (bank 368, 965) and the player's sending out (979) at
the start; for each move of the turn, its use (bank 0, entry 3 x move + 0 for the player's, 1 for a wild Pokémon's,
2 for a trainer's), then a miss (12-14), or the target's HP drain, a wait, a critical hit (774), and its
effectiveness (27-29 none, 779 not very, 780 super); a faint (30-32) ends the turn's moves; the escape line (781)
after a run that gets away. Sound, Cry and Foe beats take no frame: they ask for a sequence or a cry, or hide or show
the foe, with the beat after them; the cries are the appearing foe's, the fighter's after "Go!" and a fainting
battler's ([play-audio.md](play-audio.md), Cries). With the battle scene on, a move's line is split where its
animation's sounds come (play-audio.md, Move sounds). The battle ends when its beats are shown, and the field goes on.

The pace is measured in frames of the game: the harness logged the frame of each fetch from the message banks (a hook
on the fetch routine) and the HP bar's tiles each frame through the wild battle of `wild-jit.dst`, Turtwig against
Starly, from its start to Starly's faint over three turns with no button held between choices:

- a line's letters come out about 4 frames apart; most lines then stay about 50 frames;
- a move's line and its animation take about 125 frames after the letters, then the target's bar drains one step
  every 2 frames, a step 1 HP when the max HP is 48 or more, else one of the bar's 48 pixels; the next action's line
  comes about 24 frames after the drain ends;
- before a fainted line, about 106 frames pass after the line before it (the Pokémon's drop);
- the fainted Pokémon sinks behind its feet from 18 frames before that line, 8 rows every second frame; its HP box is
  gone 8 frames after the line begins, the player's own 14 (the boxes slide out; ours goes at once). `confirmed` by
  `tools/harness/view_battle_faint.py`: a wild one, a trainer's, one of two foes and the player's own;
- the lines that end in the wait for the player (text.md) go on by themselves when no button is pressed: about 140
  frames after the letters for the appearance, about 168 for the faint; the engine holds them 150;
- from the sending-out line's fetch to the command menu's, 271 frames: the line, then about 173 frames of the
  Pokémon coming out.

After a win (`Turn::gain`), the experience gained (bank 368, 1; buffer 0 the name, buffer 1 the amount) shows while
the player's EXP bar fills one pixel of the level's 96 a frame toward the new total; each level reached raises the
box's level and shows its line (3, buffer 1 the level), and the bar starts again from empty. The line's buffers are
read from the ROM's message, `confirmed` by drawing it; the bar's pace is a `guess` from the explainer's reading,
not run. A Pokémon whose original trainer is not the player (its trainer id against the save's) shows entry 2, the boosted
experience line, instead. Each member that gains has its lines, in party order; one on the bench has no bar.

**A fifth move** ([battle.md](../re/battle.md), A fifth move). After a level's line come its new moves: a line (4) for one
that takes an empty slot, and the question for one that finds four known (`apps::MoveQuestion`, single and double
battles): the lines, YES or NO over the message box, and the list of the four moves and the new one, in our own one-screen
form of the game's lower-screen page. A line goes on by itself or with Confirm or Cancel, as the battle's others. The
list does nothing on an HM's move: the game's line for it is not shown, nor are the sounds, which are not measured. The
game waits for the answers, in the battle and after its end, before the field or an evolution goes on; a state loaded
among the questions asks again if the battle is on, and gives the moves up if it has ended. Without the evolution's scene
(`PlayOptions::evolutionScene`) nobody is asked and the moves are given up.

The HP drain is a drawing setting (pc.md R5): Game drains as above, a step every 2 DS frames, so it is faster at a
higher speed; Fast, the default, moves the bar and its digits from the old HP to the new in a fixed time of the wall
clock, 250 ms by default (`pt_play --hp-drain game|fast --hp-drain-ms N`, and F4 switches it). Game's HP is set at once
either way: the screen only holds the next choice until the bar is done. `battle_screen_test` plays the grass battle
with each and checks Game's saved state is the same.

**Letters** (`battle_parts::lettersAfter`, `printingFor`). A line prints one letter at a time at the player's text
speed, by the field's rule ([options.md](../re/options.md), Letters), and the waits count from its last letter.
`tools/harness/view_battle_letters.py` counts the box's ink each frame of a turn (`confirmed`; frames from the first letter's):

| Text speed | A move's line of 19 letters and a line break: the last letter | The next line is read |
|---|---|---|
| SLOW | 150 | 235 |
| MID | 74 | 155 |
| FAST | 17 | 95 |
| MID, A pressed at 20 and held | 34 | 113 |

The command menu's line (921) is there whole at once. In a trainer's opening the player's line follows the foe's (972) by
the longer of its ball's wait and 4 frames after its letters, a line break counted as one. Frames (`likely`: one run
each; trainer 195 two runs, and 162 at FAST):

| Trainer | 195 | 246 | 320 | 850 | 1 | 261 |
|---|---|---|---|---|---|---|
| Their Pokémon | 74 | 74 | 135 | 387 | 396 | 469 |
| SLOW, set by the letters | 244 | 244 | 260 | 292 | 276 | 276 |
| MID | 162 | 162 | 154 | 148 | 140 | 172 |

The ball's wait is the animation's (below): 162 for species 74, 154 for 135 and 172 for 469. 148 and 140 are the
letters'. Not built: the box emptied 7 frames before the next line.

A key speeds a line up by the field's rule (`battle_parts::printLine`): Confirm or Cancel pressed while it prints, and held,
gives a letter a frame. The line ends as much earlier as its last letter comes, and so do the ball and the picture timed
from that letter: the table's last row, for a move's line, has 40 frames for the letters and 42 for the next
line, where the engine has 40 for both. That a trainer's ball and a switch's come earlier by the same is `likely`, from the
three text speeds. A line that stays a time of its own keeps it: a trainer's Pokémon coming out as the battle opens, and the
player's.

Confirm or Cancel ends a line once its letters are out, but not a move's line. `likely`: one battle, a few lines each;
the drop, the hold of the waiting lines and the effect of a press are not measured apart, and other moves' animations
are not run (`apps::Pacing` holds these numbers). A move drawn whole shows its pictures, and what follows waits for
their end ([move-pictures.md](move-pictures.md)).

The command menu is drawn on the one screen, as pc.md R2 and R3 ask: the four commands (bank 368, 924-927) in two
rows over the message box's right part; the first opens the four moves over the whole box, with the cursor's PP
(938 and 937) and its type's name (bank 624); Cancel goes back. The panels use the message box's frame tiles; the
DS's lower-screen art is not used. The second command opens the bag (Catching, below). Running from a trainer shows the line
that refuses it (793). A move that may not be used is refused with a line (A barred move, below). The menu takes Up, Down, Left, Right,
Confirm and Cancel from the player's bindings, keyboard or pad; the mouse points and clicks on the commands, the moves
and the double battle's targets, and the keys 1 to 4 pick a move ([controls.md](controls.md), The PC interface).

**Switching** (`sim::wild`'s Switch, [battle.md](../re/battle.md), Switching). In a wild battle the third command opens
the party's members over the message box and the field above it, two to a row: each one's name and its HP over its full
HP. Confirm on a member who can fight and is not out sends a Switch; Cancel goes back to the commands. The screen then
calls the fighter back, brings the member out (The player's switch), and plays the turn the switch took, the foe's move
against the newcomer. When the fighter faints and another member can fight, the battle waits (`wild::waiting`): after
the turn's beats the members come up with no way back, and the chosen one comes out with no call back. The members' list
is our own one-screen form of the DS's lower-screen party list, which is not drawn. Not played (O41): the game's
question before that list after a faint, and its other way, fleeing; and the lines of the experience the other members
that took part get (`Turn::gains`), which the battle gives them all the same.

**Baton Pass** ([battle-moves.md](../re/battle-moves.md), Baton Pass). The battle needs the member to pass to with the
move (`wild::Choice::passTo`), where the DS asks after the move. So choosing a move whose effect is Baton Pass's,
U-turn's or Healing Wish's (`FighterLooks::sendsBack`), while a member who can fight is not out, opens the members
first; the one confirmed is the move's `passTo`, and Cancel goes back to the moves. With no one to pass to the move is
chosen at once, and fails in the battle. In a double battle each battler asks so, after its target, and the second
cannot pick the first's; a pick that is on the field when the move comes, as the other's Baton Pass may bring it,
gives way to the first member able to fight. The member who comes in takes the moves' menu; its coming in is not drawn
(O164), nor is one Roar or Whirlwind forces in: the one driven off, or Baton Pass's user, stays hidden (an Away beat
after the pictures) until then. `battle_screen_test` checks the menu on synthetic data (`batonPassPicks`), and plays
Route 201's grass battle with a lead whose only move is Baton Pass: the members open, the second member comes in, the
moves' menu is its own, and it wins (`batonPassBattle`).

**Who comes in.** The turn is over in the game's state before its first beat plays, so the state after it can already
hold another Pokémon on either side: the trainer's next one after a faint, one the trainer switches to, or one that
Roar, Whirlwind, Baton Pass or U-turn brings. The screen keeps the one before it, with its name, level and HP, until
the newcomer's Enter beat, which takes no frame: before the turn's moves for the trainer's switch, after the move that
brought it for the forced ones, and after the turn's lines for the next one after a faint, before SHIFT's question. A
hit after that beat drains the newcomer's bar from its own HP. When the turn's beats leave a side at another HP than
the battle has, as Future Sight's landing does, a last Enter beat puts the battle's in. In a double battle a U-turn,
Baton Pass, Roar or Whirlwind brings its newcomer the same way, at the place of the battler the move sent back
(`Action::brought`). How the game draws a newcomer that comes in during a turn is not measured (O41). Tested in
`battle_screen_newcomer_test.cpp` on synthetic turns, and in play with trainer 247's two Pokémon: at every menu both
sides show the battle's name, level and HP, and "fainted" is said once for each.

**The next Pokémon** (`apps::NextFoe`, `playNextFoe`). When a trainer's Pokémon has fallen in a single battle, the next
one's place and its HP box's are empty from its Enter beat until its ball opens, through SHIFT's question too. The parts
keep one clock, in frames from the row's sound:

| From | What |
|---|---|
| 0 | Sound 0x711. The trainer's row slides in as one, 18 dots a step, to where the opening's stands; its balls make no sound |
| 24 | Line 972, the letters 4 frames each |
| letters out + 9 | The row fades, a sixteenth a step |
| + 53 | The ball is on the platform, as in the opening but with no trainer |
| + 96 | It opens, sound 0x706; the Pokémon grows out of it. It cries 19 later, and its delay |
| + 125 | The HP box begins to come in |
| + 182 | The menu, with no key, and its delay later |

The row is the trainer's party with the one that comes in changed places with the first: a party of five shows well, well,
fallen, well, well after the first fall, when the third came, and well, fallen, fallen, well, well after the second.
`confirmed` by `tools/harness/view_battle_next.py` (trainers 4 and 261) for the row, the lines, the sounds and the empty
place; the fade and the box are read off the same runs' pictures. After Keep
battling the row's sound is 15 frames after the answer, one run. Where the trainer switched earlier in the
battle, the row's order is `likely`. A Frontier's trainer, who has no name, says no line (`guess`). Not drawn: the opening
ball's particles.

**The delay before a cry** (`assets::readCryDelays`, `apps::cryWait`). A Pokémon that comes in cries after its species'
delay, a byte of its 0x59-byte record in `poketool/poke_edit/pl_poke_data.narc`: + 0 seen from the front, + 0x2B from
behind. 0 cries at once, else 2 x the byte - 1 frames later. `confirmed` by `tools/harness/view_battle_cry.py`, each to
within a frame: eight wild battles, the foes' bytes 0, 10 and 12 and the player's 4, 11, 12, 13 and 15; and the first
Pokémon of six trainers, bytes 0, 7, 12, 13 and 15. `view_battle_next.py` finds the same bytes in use for a trainer's
next Pokémon and for the one the player sends in after a faint, in single and double battles, within 3 frames; the
player's switch by choice was not run and is `likely`. What follows waits for its animation, below. One that
breaks out of a ball cries 18 frames after the break's sound, and the delay later: `confirmed` to within a frame for
seven species with the bytes 0, 10, 13 and 15, written over the wild one's. As a double battle opens, the second ball of a side opens 25 frames after the first, and each cries 18
frames after its own ball, the player's first 22, and the delay later: four battles, each cry within 2 frames.

**The animation as one comes in** (`apps::entranceWait`, `animationFrames`). A Pokémon that comes in moves and changes its
picture, and what follows waits for the longer of the two; neither is drawn. Both are in the species' record above, for a foe
from its start and for the player's side from + 0x2B:

| Record | What |
|---|---|
| + 1 | Which movement; both sides share one list. They take 31 to 135 frames (`MOVEMENTS` in the check below) |
| + 2 | Its delay, 2 frames each |
| + 3 | Ten steps of 4 bytes. The first byte is a picture, 0 or 1, and the second its time; a step takes 2 x (time + 1) frames, and the end 3 more |
| a step 0xFF | The end |
| a step 0xFE - n | Back to step n, until those steps have played as often as its second byte says |

| What follows | Frames |
|---|---|
| a wild one's line, 965 | the animation's from the frame it stands there |
| the player's, 979, after a trainer's Pokémon as the battle opens | 69 and the animation's after line 972 |
| the menu, after a trainer's next one | 39 and the animation's after its ball opens; 27 to the next row or line in a double battle |
| the line of one that breaks out of a ball | 21 and the animation's after the break's sound; never less than 72 |
| the menu, after the player's Pokémon | 44 and the animation's from the frame it stands there, 97 after the throw's start; never less than 95 |
| in a double battle's opening, the player's line 978 after the foes' | the longer of 70 and the first one's animation, and 95 and the second's, after line 973 |
| there, the menu | the longer of 171 and the first one's animation, and 192 and the second's, after line 978 |
| the turn's first move or the menu, after the player's switch | the same, from 69 after its line's letters |

`confirmed` by `tools/harness/view_battle_entrance.py` for the first two rows, to the frame, 32 species and six trainers, and the
rule gives the 93 openings it was found on; and for the player's Pokémon as the battle opens, to within a frame: 22 species, 22
of 22, and 138 of the 140 openings it was found on. The other two are Unown's, which comes 3 frames early, and why is not known.
One that breaks out of a ball: 19 species, each to within a frame, five of them at the least wait.
The movements 26, 27, 50, 53, 54, 56, 59, 60, 63, 70, 75, 76, 126, 127, 133 and 139 are never longer than the pictures of the
species that have them, so their own frames are not known. The other rows are `likely`: the times `view_battle_next.py` saw for
species 41 and 266, within 2 frames, and `view_battle_switch.py` for Turtwig. In a double
battle the foes' is right to the frame in two battles with one trainer, whose two Pokémon are alike; with two trainers their
line's letters took longer. The menu's was within 7 frames in eleven battles with other Pokémon on the player's side, and
`view_battle_double_opening.py` checks it in seven more: the spread is not explained. One of the player's side that comes in later in a double battle has the time of its cry's delay (O324).

**The player's switch** (`apps::OwnSwitch`, `playSwitch`), in a single battle. In frames from each part's start:

| From | What |
|---|---|
| line that calls back | Its letters, 4 frames each |
| letters out + 9 | Sound 0x706 on the player's side. From 2 frames after it the ball's colour washes the fighter, a sixteenth a step; its ball stands half open before it from 10 to 38 |
| sound + 38 | The fighter shrinks, an eighth a step, and is gone at 52 |
| sound + 78 | Its HP box leaves, 24 dots a step |
| sound + 95 | The line that sends the next one out |
| that line's letters out + 15 | The ball flies the opening's arc, from (9, 100) and with no trainer |
| + 76 | It opens, sound 0x706; the Pokémon grows from 5 frames later, the HP box comes from 11 later |
| + 69 | From here its animation counts, and then the turn's first move, or the menu, comes (The animation as one comes in) |

After a faint it starts at the line that sends out. The line is picked by the foe's HP, in thousandths of its full HP: under
100 it is 982, under 325 983, under 550 981, under 775 980, and else, or with none left, 979. The game picks the call-back
line by how much of its HP the foe has lost since anyone last came in, in percent rounded toward 0: 0 is 984,
under 25 985, under 50 988, under 75 986, else 987, and 987 too when it has gained 1 or more; the battle keeps that HP
(`BattleState::foeHpSeen`). `confirmed` by `tools/harness/view_battle_switch.py` for the ten
lines, one run on each side of every edge, that a switch takes that HP anew, and for the times, one run each; the pictures are read off the
same runs. Turtwig cried 45 frames after its ball opened, ours 21 for all, as for a trainer's next. Not
drawn: the particles.

**In a double battle** (`playComers`), whoever fell is replaced at the turn's end: the player picks their members
first, then all who come in do, one after the other in battler order 0, 1, 2, 3. With both of the player's down only
battler 0's member is picked then; when all these are in, the members show again for battler 2's, if one is left
(`confirmed` by `battle_doubles.py`'s `fell-` cases: the lines and the party screen of all 42, 6 with a foe down
too). A foe's next one has its row, line 972 and ball, and one of the player's side, a partner's too, line 979 and the
thrown ball, with the steps and times of the tables above and these differences:

| What | Battler 0 | 1 | 2 | 3 |
|---|---|---|---|---|
| The ball opens at | 40, 144 | 216, 88 | 80, 152 | 176, 80 |
| The row, above a single battle's | | 36 | | 0 |
| From the ball's opening to the next one's row or line, less the cry's delay | 77 | 78 or 114 | | |

A row shows two trainers' parties together: the first three of battler 1's trainer's, then the first three of battler
3's, each with the one that is out changed places with its first; a foe still to come in shows the fallen one.
`confirmed` by `tools/harness/view_battle_next.py`: two trainers (201 with 261), with foe 1 down and with both down; and
foe 1 down beside the player's second or first (trainer 204's side). The order, the lines, the rows' balls and the
frames were the same in an earlier run of each case by hand. One gap is left out of the check, from the last ball to the
menu when both foes fall, as there the newcomer's ability has its line first. `likely`: the places, read off the same
runs' pictures, battler 0's by the single battle's rule; and a partner's, from one run beside trainer 607. The wait
after a foe's ball depends on its Pokémon's cry and animation: 78 was read before the player's line and 114 before the
next row, and ours is 78. No single trainer of a double battle in the story has a third Pokémon, so one trainer's row,
with both that are out first, was not seen in the game and is a `guess`. A switch by choice
(`DoubleNewcomers::switches`) is the single battle's, before any move: line 985, whatever the foes' HP, the ball, line
979 and the next one's ball (one run each for battler 0 and battler 2: 985 to 979 in 182 frames, 979 to the ball in 126
and to the first move in 238; `likely` for the lines at other HP). Pokémon opens the members, Cancel goes back, and the
second battler cannot take the first's pick.

When one of two trainers or the partner switches (`DoubleNewcomers::switches`), it plays before the turn's moves. The
partner's is the player's own switch: line 985, back into the ball, line 979, the ball. A foe's:

| From | What |
|---|---|
| line 989 | Its letters, 4 frames each: the trainer withdrew it |
| letters out + 9 | Sound 0x706 on the foes' side. The colour, the shrinking and the HP box go as in the player's switch |
| sound + 4 | Its ball stands on the platform at its place, half open from 10 to 38, shut again, gone at 72 |
| sound + 86 | The next one's row, with its sound, then all as for a next one after a faint |

In the row the one that comes in has changed places with its trainer's first, who waits in the other's place.
`tools/harness/view_battle_trainer_switch.py` checks the order of the lines and sounds and the frames between them, for a
partner (985 to 979 in 186, 979 to the ball in 134) and for either of two foes: `confirmed`, two runs each. `likely`: the
ball's and the box's frames, read off one run's pictures, and the row's order, as both parties were whole. Not measured: a
trainer who fights a double battle alone.

**Two switches in one turn** play one after the other in the turn's order, the faster first (`Turn::switchOrder`).
`confirmed` by the same tool: with foe 3 at speed 400 and the partner at 300 the foe's comes first, and with the speeds
exchanged the partner's. Between the first's last ball and the next line pass 93 frames after the foe's and 124 after the
partner's, with the cry and the animation. The player's own two take the same order
([battle-doubles.md](../re/battle-doubles.md), A switch by choice); the frames between them are not measured.

`battle_screen_doubles_test.cpp` checks the order, the empty places and the rows.

**Two-turn moves** (Fly, Dig, Dive, Bounce, Shadow Force, SolarBeam, Razor Wind, Skull Bash, Sky Attack). The turn the user goes away or charges has no
"used" line: its animation plays, then one line of its own shows, bank 368's 223 (Fly), 226 (Dig), 229 (Dive), 232
(Bounce), 1082 (Shadow Force) or 214 (SolarBeam), + 1 for a wild user, + 2 for a trainer's (`likely`). The user's
sprite is gone from that animation until the strike's, its HP box stays, and the strike has its "used" line as any
move. The lines are `confirmed` by `tools/harness/audio_two_turns.py`, the player's and the wild foe's of each move.
The sprites are `likely`: pictures every 20 frames of one run each, the player's five that hide and the foe's Fly,
Dive and Shadow Force. The frames from the first turn's last sound to its line are 100, 150, 132, 66, 68 and 180 in
that order; the sprite goes 0, 62, 54, 14 and 54 frames after that sound, within 20, and is back within 60 frames of
the strike's last sound, before the hit; the engine shows it at that sound.

The same is `confirmed` by that tool for Razor Wind (line 211, 174 frames after the sound), Sky Attack (220, 118) and Skull Bash
(217, 154). Skull Bash's line is followed by its Defence's rise, whose sound the player's has 104 frames after the line and a wild
foe's 144; the engine times it as any rise (Stat changes). The game plays Skull Bash's sound again 72 frames after the first,
which its animation's script does not show; the engine plays it once.

In the engine an action of these moves that aims at its own user is the first turn. An Away beat hides or shows a
battler's sprite, and each turn's beats end with the sprites as the battle's state has them, so a user brought back
without its strike is shown again. The pictures of a first turn start with its sounds, and its
line waits for their end; the script alone hides the user, and the Away beat holds it so after them. `battle_screen_test` checks Fly on
both sides and in a double battle (`twoTurnMoves`).

**A move that does nothing.** A move that misses, or that the target's type is immune to, plays no animation and no
sound: its line, then the miss's or 27-29. `confirmed` by the same tool for the player's Tackle missing: no sequence
from the animations' code, and the next line 96 frames after its own was fetched. `likely`, one run, for Dig striking
a Flying type (76 frames). The engine holds the line `Pacing::statusNoScene` after its letters, within 5 frames of
both.

**Battle scene** (options word bit 7, [options.md](../re/options.md)). With the scene OFF, a move's line stays 51
frames after its letters, not 125: the game plays no animation. `tools/harness/view_battle_scene.py` (trainer 195,
the player's Tackle, the generator pinned) logs the frames: with the scene ON, the foe's HP drops 212 frames after the
move's line is fetched and the next line comes at 231; with it OFF, at 138 and 157, both 74 sooner (`confirmed` for one
damaging move). The foe's status move there (Mud Sport, entry 902, 32 letters with the foe's name) is fetched at 418
ON and 344 OFF, and the next line comes 459 and 143 frames after it. Taking the 11 frames from a fetch to its first
letter that Tackle's line gives OFF (138 to the HP's drop, less its 19 letters at 4 and 51), Mud Sport's line stays 4
frames after its letters OFF, not 51: a status move (kind 2) has no target's flash. With the scene OFF the engine
holds a status move's line `Pacing::statusNoScene` (4) after its letters and another's `Pacing::moveNoScene` (51)
(`likely`: one status move measured); with it ON both take `Pacing::move`, the animations not timed by move.
`BattlePlay` reads the scene as a battle begins; `battle_screen_test` checks that a move's beat is 74 frames shorter
with the scene OFF, and which hold a hit and a status move take. Not measured OFF: the stat change's and the status's own animations, which the engine does
not play.

**Battle style** ([battle.md](../re/battle.md), Battle style). Play passes the options' style to the trainer battle
(`TrainerStart::shift`). Under SHIFT, when a trainer sends in its next Pokémon and the battle asks
(`State::switchOffered`), the foe's place stays empty and the screen prints the question (bank 368, 835, with the
trainer's class from bank 619 and name from bank 618, and the foe's name) after the turn's beats. Below it, Switch
Pokémon (1215) over Keep battling (1216), Up and Down move the cursor. Switch Pokémon opens the members, and Cancel
there goes back to the question. A member who can fight and is not out comes in as a switch does, with no turn, through
`Game::answer`; Keep battling answers none. Then the foe's next comes in (The next Pokémon). The DS's two lower-screen
buttons and its party list are drawn in our one-screen form; the game's own menu opened 396 frames after the question
was read, one run, ours as its letters are out. `battle_screen_test` checks the question's menu on synthetic data, and
plays trainer 4 from a script under the new game's options: the question comes, the second member comes in and wins.
`battle_screen_test` checks the menu and the beats on synthetic data, and plays the grass battle with a lead at 1 HP
that cannot hurt the foe: it faints, the members come up, the second member comes out and wins. `battle_screen_test`
plays a battle from Route 201's grass start to end through the menu, and checks that the drawn scene is the screen's
picture pixel for pixel.

**Trainers' lines.** Before each turn's menu, once both sides are out and any fainted Pokémon is replaced (before the
first turn too, `likely`), a trainer of a single battle may say one line of bank 0x269, found by their number and its
kind (`formats::trainerLine`). The kinds are tried in this order; the first that holds, was not said and that the
trainer has is said (`apps::TrainerLines`):

| Kind | Holds when | Said |
|---|---|---|
| 13 | exactly one hit with HP damage landed, by either side, since the foe's Pokémon came in; a move of two hits is two | once a battle |
| 14 | the foe's HP is at half its maximum or less | once for each Pokémon; 15 stops it |
| 15 | no other member of the foe's party can fight | once for each Pokémon; 14 stops it |
| 16 | as 15, and the HP is at half or less | once for each Pokémon |

`confirmed` by `tools/harness/view_battle_lines.py` (trainers 850, 246, 320 and 261: each kind, the order, one line a
pass, 51 of 100 HP is not half; and none in a double battle, where 246 says kind 15 alone). From the explainer's
reading, `likely`: none in a Frontier facility's battle, and the rows' limits no trainer of the ROM meets: 14 and 15
stopping each other (none has both), 14 again for a new Pokémon (those with it have one), 15 before the first turn (none
with it has only one). It draws nothing from the battle's generator (the same reading), so the screen keeps what was
said and the simulation does not.

After a win over a trainer come the last experience's line, the victory's music, entry 839 (the trainer's class and
name), their line of kind 1 and the prize's (33). No key is waited for, also where a page ends: it stays 104 frames
more, give or take 2 (110 where it ends in a scroll), and the last page 54. A key ends either wait at once (`confirmed`,
the same tool: trainers 1, 288, 82, 26, 129, 276 and 320, from the line's reading to the prize's).

The trainer's front picture slides in before their line, 5 pixels every second frame, its 80 by 80 pixels to stand at
(184, 10), and out again 54 frames after the last letter; after a win they stay, the fallen foe and its HP box gone
(measured on pictures of trainer 246's line, matched to its picture in the ROM, and of trainer 1's end, `likely` for
others). Our screen turns a scroll's page as any other, after 104 frames.

A lone trainer of a double battle says kinds 4 and 8 in place of 1, one after the other. Two trainers are beaten in one
line, entry 953 with both classes and names; the first comes in, says kind 1 and slides out before the second does the
same and stays. The prize's line is one (`confirmed`, trainer 15 and trainers 1 and 2; `likely` with a partner).
`battle_screen_test` checks the rule and the beats on synthetic data, and with the ROM plays trainer 246 and a multi
battle to their ends.

**The Frontier's battles** ([frontier-scripts.md](../re/frontier-scripts.md#the-frontiers-battles)). Bag shows bank
368's 593 and goes back to the menu; Run asks 955 over Yes and No (940, 941), Cancel as No. Yes sends a Run, the
battle's end a loss, after 956 with the player's name.

**Catching** (`sim::wild`'s Item, [battle.md](../re/battle.md), Catching). Bag in the command menu opens the field's
pocket screen over the whole screen ([pocket-screen.md](pocket-screen.md)), with its own kept cursor: our one-screen
form of the DS's lower-screen bag (overlay 13's touch screen), which is not drawn. Cancel or CLOSE BAG goes back to
the commands. Confirm on a ball or on an X item, Dire Hit or Guard Spec. is the turn's choice. Other medicine opens the members
to pick who it is for, and an Ether then that member's moves; Cancel goes back a step (`BattleScreen::itemUse`). An
item that would do nothing shows NO EFFECT, and one the battle does not play (a ball in a trainer's battle) the other
notice; no turn is taken. The game's lines for items are not drawn. A throw plays as these beats, each at the
game's frame counted from the throw's sound:

| Frame | What |
|---|---|
| line out + 8 | before it, the throw's line, bank 368 entry 857: buffer 0 the player's name, buffer 1 the ball's name (bank 392); then sound 0x70A |
| 39 | sound 0x708, the ball opens |
| 91-105 | the foe shrinks into the ball; from 105 its sprite is hidden |
| 186, 200, 212, 220, 224 | sounds 0x5E6, 0x5E6, 0x5E7, 0x5E8, 0x5E9: the ball's drop and bounces |
| 272, 342, 412 | sound 0x5FE, one shake each: as many as the shakes that passed, three at most, and three on a catch |
| 285, 355, 425, 505 | after 0, 1, 2 or 3 shakes and no catch: sound 0x706, 2 frames later the foe grows out of the ball, and cries at its full size, 18 after the sound; 80 after it the line 863 + shakes (no buffers) |
| 476 | on a catch: sound 0x709; 54 frames later the line 867, buffer 0 the foe's name, which waits for a press |

With a Master Ball everything from the ball's shutting (130) on comes 4 frames sooner.

The ball drawn (`apps::throwStage`), by frames from the throw's sound; places are its middle, a step is 2 frames:

| Frame | What |
|---|---|
| 7-35 | it flies in 14 steps from (-3, 122) to (192, 55), highest (34) at x 122, an eighth of a turn a step |
| 37, 44 | it stands unturned; its first picture |
| 62, 82, 130 | half open (cell 8); open (cell 9, 64 x 64); shut again |
| 91 | the foe shrinks about its picture's middle by 32 of 256 a step, to nothing |
| 142-157 | it flashes toward colour 0x37F: 3, 6, 9, 12, 12, 9, 6, 3 of 16, a step each |
| 166-228 | it falls 28 dots to y 86 and bounces four times, 17, 10, 3 and 2 dots high, half open where it strikes |
| shake's sound - 6 | to the left for 2 steps, straight for 1, to the right for 2: 2 dots and 4 degrees at the first shake, 1 and 2 at the others |
| click + 6, + 8 | darker by 7, then 10 of 16; it stays so |
| break-out | open (cell 9), whiter by 2 of 16 a step up to 14, gone after 23 frames |

`confirmed` for the ball's places, turns, pictures and colours: `view_battle_throw.py --places` reads its sprite's OAM
entry and palette each frame, and the engine's table is held to them by `battle_screen_test`; `likely` for the foe's
shrinking, read off the pictures under the particles. The game draws the first angle with the field's generator
(`likely`); the engine shows one throw's. In the game the ball fades out after a catch's line; here it stays until the
battle ends.

After a failed throw the foe's move plays as in any turn; after a catch the battle ends and the Pokémon is in the
party. `confirmed` for the lines, the sounds and their frames: `tools/harness/view_battle_throw.py` from
`balls-wild-interp.dst` logs the battle's line fetches (0x0200B1EC) and sound starts (0x02005748) by frame from the
throw's line; Poké Balls on 11 seeds gave each of 0-3 shakes and catches with the frames above, the same with no press
and with A pressed every 50 frames, and an Ultra Ball at 1 HP (a catch with no shake draw) three shakes and line 867
with every frame 4 later, its name one letter longer. The engine's frames are checked on synthetic beats by
`battle_screen_test`. The game's player name in that state has 7 letters, so 8 frames after the line's letters at 4
frames each is `likely` for other names. Where to look came from the explainer session (bank entries, the shake and
drop sounds), as did the Master Ball's shakes, not run (the engine shows a catch's three). The throw's draws from the
field generator are the simulation's ([battle.md](../re/battle.md), Catching), not the screen's.
`battle_screen_test` plays Route 201's grass with a Master Ball in the bag through Bag, the ball pocket and Confirm:
the throw's sounds, three shakes, lines 857 and 867, the Pokémon added to the party and the ball taken from the bag.

**Held items** ([battle.md](../re/battle.md), Held items). A berry the turn used up (`Turn::berried`, the item gone
from the battler after the turn) shows where the game eats it: after a move, for the user and then the target, if
it stands at half its maximum or less, and otherwise at the turn's end; before a fainted line. With the scene on,
from the end of the line before it: sequences 2026 at 11 and 59 and 1807 at 107 frames (the item's animation, not
drawn), then from 186 the HP bar fills, 6 frames after it stops line 899 shows (900 for a wild one, 901 for a
trainer's) with the item's name in buffer 1, and the turn goes on 30 frames after its letters are out. With the
scene off, the bar fills at once after that line. `confirmed` by `tools/harness/view_battle_berry.py self`
(trainer 195's battle, Turtwig at half holding a Sitrus Berry, Tackle: the sounds at 429, 477 and 525 from the touch,
the line before printed at 256 and ending at 418 as it does without a berry, the bar moving from 606 to 624, HP and line 899 at 630, the next line at 888; with a
50-HP heal the line comes 74 frames later, as the longer fill). The order, the 30 frames and the scene off are the
explainer's reading (out/berry-heal.txt, `likely`); the scene off is not run. `battle_screen_test` checks the beats
in singles; doubles use the same beats, not run against the game.

**Items that act in a turn** (`HeldNote`, `tellHeld`; [battle-moves.md](../re/battle-moves.md), Items that act in a turn). After the
line before it: the sounds of a berry eaten (above), then by what the item did:

| What | Line of bank 368 | From the animation's start |
|---|---|---|
| Quick Claw | none | the move's own line at 190 |
| Custap Berry | 1254 | 184 |
| Power Herb | 1251, after the line of the move's first turn; then the strike | 184; no animation for a user that is away |
| Micle; Mental Herb | 1157; 893 | 184 |
| Jaboca, Rowap | 1160, by the two sides (`pairForm`): the hurt one, the holder in buffer 1, the item in 2 | the bar at 186, the line 6 after it |
| Destiny Knot | 1150, by the two sides: the holder, the item in buffer 1, the other in 2 | 184 |
| a run by Run Away; by a Smoke Ball | 783, the ability in buffer 1; 782, the item. Run Away comes first | no animation |
| a Focus item holds | 912, the item in buffer 1, after every strike | 184 |
| a berry weakens the hit | 1131, the item and the move in buffers 0 and 1, before the bar moves | 184 |
| Leftovers, Black Sludge, Shell Bell heal | 908 | the bar at 186, the line 6 after it |
| Black Sludge, Sticky Barb hurt | 1132 | the same |
| Life Orb | none, and no animation | the bar at once |
| a taste berry | 899; 594 if the holder dislikes it, the taste (bank 606) in buffer 2, then the confusion | the bar at 186, the line 6 after it |
| Toxic Orb, Flame Orb | 1168 after 1979 three times, 1171 after 2010 | the sound at 215, the line 91 and 61 after it |
| a stat rises | 756, or 759 by two; the stat in buffer 2 | 2059 at 189, the line 86 after it |
| White Herb; Lansat; Leppa | 905; 597; 902, the move in buffer 2 | 184 |
| Knock Off | 552, by the two sides (`pairForm`); the target in buffer 1, the item in 2 | no animation: 4 after the bar |
| Bug Bite, Pluck | 1141, by the user's side, the item in buffer 1; then what the berry gives the user, as above | the same |
| Sticky Hold keeps it | 714, by the target's side, the ability in buffer 1, the move in 2 | the same |

A foe's line is the entry + 1 (wild) or + 2 (a trainer's), but for 1131. A target that falls says so before Shell Bell and Life Orb
act, but after the three moves' lines and what the berry gives. `likely`: `tools/harness/view_battle_held.py`, one run a case; the steps between two items differ from the game's by up to 8 frames.

**The turn's end** ([battle.md](../re/battle.md), The order at the turn's end). `Turn::ends` tells the HP lost and
gained there step by step, in the game's order, and `playEnds` shows them. Frames are from the letters of the step's
line being out; the foe's lines are the entry + 1 (wild) or + 2 (a trainer's):

| Step | Line of bank 368 | Sound | The bar moves |
|---|---|---|---|
| poison | 73 | 1979 at 56 | 148 |
| a burn | 95 | 2010 at 54 | 116 |
| Shed Skin, Hydration | 717, the ability in buffer 1 and the status, of bank 219, in 2 (the bank `likely`) | none | none |
| Aqua Ring | 1030, the move's name in buffer 1 | 1956 at 55 | 150 |
| Wish | 533, then 184 as the bar stops; at full HP 187 at 69 in its place | 1956 at 55 | 150 |
| the weather goes on | 801 rain, 805 sand, 808 sun, 811 hail | 2044 at 70, 2022 at 52, 1532 at 53, 2052 at 80 | the next step at 208, 172, 200, 258 |
| the weather stops | 803 rain, 806 sand, 809 sun, 812 hail | | |
| sand and hail hurt | 285, the move's name in buffer 0, whose it is in buffer 1 | 1790 at 39 | 78 |
| Dry Skin | sun: 1090; rain: 635 as the bar stops; the ability's name in buffer 1 | sun: 1790 at 39 | sun: 78 |
| roots (Ingrain) | 539, after the animation: 1908 at 37, 73 and 213, 1999 at 91, the line at 274 | | 41 |
| a hold | 262, the move's name in buffer 1, after the move's animation (below) | | 41 |
| a hold lets go | 265, the move's name in buffer 1 | | |
| Heal Block wears off | 1060, its name in buffer 1 (`likely`: read, its time not recorded) | | |
| Perish Song | 439, the count before it falls in buffer 1: 3 at the first end, and at 0 the bar and the fall | | 40 |
| a curse | 424, after the animation: 1830 at 43, 69 and 95, the line at 168 | | 41 |
| Leech Seed | 296, after both bars; the animation: 2003 at 43, 1956 at 185 | | the loser's at 297 from the start, then the other's |

A line with no bar after it stays 40 frames to the next step. A hold's animation, its sounds and then its line, in frames
from its start: Wrap (35) 1919 at 17, line at 149; Bind (20) 1919 at 41, 107; Fire Spin (83) 2034 at 15, 169; Clamp (128)
1833 at 15, 1909 at 39, 1827 at 67, 115; Whirlpool (250) 2045 at 55, 265; Sand Tomb (328) 1923 at 17, 197; Magma Storm
(463) 2104 at 77, 271. Lines name moves from bank 647, in small letters (read off the game's picture for a hold, `likely`
for the others); the menus use bank 648. The line names the move that began the hold (`BattleState::trapMove`), not the
first such move that the holder knows: `confirmed` by the `second-hold` case, one run, where Wrap's sound played and its
name stood in the line for one that knows Whirlpool first. Wish's line names who stands there, where the game may name
who wished (not run after a switch).

A Pokémon that falls there has its cry 7 frames after its bar, then the drop and the line 30 as after a hit; the
experience for a trainer's Pokémon with a member left shows before the next battler's steps, or after the weather has
hurt both. The next step's line comes as the bar stops. `confirmed` by
`tools/harness/view_battle_end.py`, one run a case at level 6 and below, both sides, the weather's animation frames by a
trace of the same runs. Not run: a Pokémon with a badly low bar's alarm beside these sounds,
and all of it with the battle scene OFF, where the engine leaves the animations' sounds out (a guess). Wish, the
weathers' ends and all holds but Wrap are from one trace each of the same runs. Future Sight's landing is shown as before.
Their animations are not drawn. `battle_screen_end_test.cpp` checks the beats on synthetic turns, in single and double battles.

**A level** (`playLevel`, `drawStats`). The line 3 of bank 368, then its jingle, sequence 1155, 2 frames after its letters
are out. 180 frames after them a window of 14 by 12 tiles opens at tile (17, 7), its frame a tile round it, over the
message box's top: what each stat gained, after a plus; the first Confirm or Cancel, with sound 1500, shows the new
values in its place, and the second closes it. The rows' names are bank 551's entries 8, 1, 2, 4, 5 and 3 (read as
the window opens), not a Rare Candy's of bank 453; the numbers end 4 pixels further right than its and the plus stands 10
(compared with the game's picture). The times are `confirmed` by `view_battle_end.py`'s `level` case, one level of the player's
own fighter; for a level on the bench or in a double battle `likely`, not run. As with other lines that wait for the player,
ours goes on after 150 frames with no press; the game waits.

**Double battles** (`apps::doubleBattlePicture`, `apps::doubleHpBoxPicture`). Battlers 0 and 2 are the player's (left
and right), 1 and 3 the other side's ([battle-doubles.md](../re/battle-doubles.md#double-battles)). Each battler's box
is two 64 x 64 objects as in a single battle, from its own tiles member of `battle/graphic/pl_batt_obj.narc`: 200,
194, 203 and 197 by battler, with the same colours member. Their top lefts are (128, 75), (0, -12), (134, 104) and
(-6, 17); box 1 is drawn over box 3 and box 2 over box 0. The other side's boxes have the single battle's places for
the name, gender, level and HP bar; the player's have them at x 16, 80, 96 and 64, and show no HP numbers and no EXP
bar. The sprites' frames have their top lefts at (0, 73), (176, 11), (40, 81) and (136, 3), lowered as in a single
battle, drawn in battler order 3, 1, 0, 2. `confirmed` by `tools/harness/view_battle_double.py` in the trainer's
double battle of `doubles-trainer-interp.dst` (two Turtwig against Magnemite and Ralts, level 6), while the game asks
for the left Turtwig's command: every pixel of the game's objects in the four boxes equals the engine's (21,455), and
every pixel of the other side's sprites; the player's two differ only by their bob (the game's is one row lower at
that frame, as in a single battle, O41). Not known or drawn: the asked battler's box also bobs in the game (seen in
later frames; not measured), and the double battle's background and platforms come from the place as in a single
battle (O41). `pt_battle_view --double S0,S1,S2,S3` draws one.

In play (`apps::DoubleScreen`, `apps::BattlePlay`) a double battle (`Game::doubles`) asks each standing battler of the
player's in turn, 0 then 2, with the game's question (message 921 with that battler's name) and the single battle's
commands and moves. A move at one foe then shows our one-screen target grid: the other
side's battlers 3 and 1 in the top row, the player's 0 and 2 below, as the game's lower screen places them; the cursor
starts on battler 3, or 1 when 3 has fainted, and only a standing foe is taken. A move at both foes (Growl, Leer)
needs no target. Cancel goes back a menu. On battler 2's commands the fourth command is CANCEL (message 928) in place
of RUN, and it or B goes back to battler 0's commands. `likely`, from the game's lower screen in
`doubles-trainer-interp.dst` (the grid, its first cursor, Right to Magnemite, B back to the moves then the commands;
after battler 0's target, battler 2's commands with CANCEL, and B there back to battler 0's commands with RUN); that
the game's word is message 928 is a `guess` (928 reads CANCEL, after the command words 924-927); the grid's look is
ours. Both choices go to `Game::chooseDouble`; the turn is played as the single
battle's beats (the move's line once, then for each target its drain, critical hit, effectiveness or miss, and faint),
then each battler's experience and levels. A fainted battler's sprite and box are not drawn. When a turn leaves a
player battler fainted with members able to come in (`BattleState::replacing`), the single battle's members show
once the beats end, with no way back; a member that is out or has fainted is not taken, and the one taken goes to
`Game::replaceDouble`. It comes out for the fainted battler (In a double battle) and the menu asks again. Our members list is the single battle's, not the game's lower
screen. When the battle ends, the screen closes after the turn's beats, as a single battle's. The pacing is the single
battle's (`likely`, not measured in a double battle).

**Kept in** ([battle.md](../re/battle.md), Kept in). A member chosen for a Pokémon that can't be switched out is not
taken: the line (bank 3's 78) stands over the members until a press (`stays`). Run beside a trapping ability, or under a hold,
says 40 or 794 and opens the menu again, with no turn (`barredFromRunning`). Both also in a double battle, where the lines
are `likely`. A line the menu makes stays, once its letters are out, 150 frames if it ends in a wait
for the player and 50 if not, as our other lines do (`timeMenuLine`). In the game the next menu's line comes 192 frames after
the letters of 40 and of 794 with no press (`run-` cases, one run each); how much of that is the menu opening is not measured.

**A barred move** (`sim::battle::moveBars`, `refused`). A pick the battle does not allow takes no turn and makes no draw: a
line stands over the closed menu, and then the moves open again (`reopens`), with the cursor where it was. The first bar that holds speaks:

| Order | Bar | Bank 368 |
|---|---|---|
| 1 | Disable | 609, the move |
| 2 | Torment | 612 |
| 3 | Taunt | 613, the move |
| 4 | Imprison | 616, the move |
| 5 | Heal Block | 1057, Heal Block's name and then the move's |
| 6 | a Choice item | 911, the item's name and the move it allows |
| 7 | no PP | 823 |

With every move barred, FIGHT says 608 and the battler struggles. Under Encore FIGHT plays the held move at once, with no
menu and no line (`playedAtOnce`).

`confirmed`: `view_battle_barred.py`, which picks such a move in a wild single battle: each bar alone and each two at once (28
cases), every move with no PP or barred by Taunt or Heal Block (3), and Encore. The order holds in every pair that can
show it. A Choice item beside Torment, Taunt or Heal Block leaves nothing, so the battler struggles there; the item's place after those three is `likely`.
The second of two bars, and Imprison, are written in memory, not landed by a move. The line begins 4 or 5 frames after the touch. The time until the
menu is back is as Kept in's, not measured further. In a double battle the lines and the rest are `likely`, the
target of an encored move (its last one) a `guess`, and our 608 for the first battler comes once both have chosen.

**The bag in a double battle** (`stepDoubleItem`). Bag opens the pocket screen for the asked battler, then the members and
the moves as in Catching below; the item is that battler's action. The game plays it at once and then asks the next
battler, with RUN in place of CANCEL, as it cannot be taken back ([battle-doubles.md](../re/battle-doubles.md#items-from-the-bag)).
Ours is played as the turn starts, so CANCEL still goes back. While battler 2 is asked battler 0's item shows in the HP bar
(`showGiven`), without its lines. If the battle refuses an item,
as the last Potion chosen twice, NO EFFECT shows and battler 0 is asked again. A ball flies to the last wild Pokémon
standing: the single battle's flight, moved to that foe's place (`guess`, the game's flight is not measured there).

In a multi battle (`BattleRequest::partner`, the player and a partner trainer against two trainers) only battler 0 is
asked: battler 2 is the partner's, and the battle chooses for it (`Turn::partner`). When battler 0 falls, a member
left comes in as in a double battle; with none left the battle is lost, the partner standing or not (battle.md, Multi
battles), and the screen closes. A fallen partner or foe with a member left is
replaced at the turn's end, and one with none stays down. `likely`: from the game's lower
screen, which in a multi battle asks only for the player's battler (harness-rng's notes); the partner's choice in the
game is not measured here. The partner's name is in no line yet: the opening and the win lines are not played in a
double battle (O84). `battle_screen_test` runs Jubilife's multi battle (partner 613 against 414 and 415) from a
script in play with A at each menu: the partner is never asked, the player's Turtwig wins and both prizes are paid.

**Stat changes** (`battle_screen_stages.cpp`; `sim::battle::StageNote` says what each action did). Entries of bank 368, the
first for the player's battler, + 1 a wild one's, + 2 a trainer's; the stat's name is bank 551's, by its number.

| What happens | Line | When |
|---|---|---|
| A stage rises, by 2 or more | 750, 753 | after the move's animation, or after a hit's effectiveness line: sequence 2059 as the stage changes, the line 86 frames after it |
| A stage falls, by 2 or more | 762, 765 | the same, with sequence 2058 |
| The move's second stage at the same battler | the same | right after the first line, without a sound |
| It will not go higher, lower | 142, 145 | straight after the "used" line, with no animation of the move |
| Neither of a move's two stages will | 768, 771 | the same |
| Kept by Clear Body or White Smoke; by Hyper Cutter | 669; 704 | the same; of two stages, one line |

- The line goes by what the move asks: 765 for a fall of 2 with only one stage left.
- Of two stages that fall, a first that stays has its line before the animation, and the second then falls; a second
  that stays has none. Of two that rise, one at the limit has none.
- A chance after a hit that finds the stage at its limit or kept has no line, nor has a user's own fall at the lowest.
- With the battle scene off there is no sound and no wait: the line comes at once.
- In a double battle each target's lines stand at its place among the targets, the kept one's too.
- Intimidate, as its battler has come in: sequence 2058, and the line 86 frames after it, for each foe, the fastest first;
  or the keeping one's line alone. Seven entries for each, by whose ability it is and at whom: player's at player's side, at a
  wild one, at a trainer's; a wild one's at the player's, at a wild one; a trainer's at the player's, at a trainer's. They are
  662-668 for the fall and 727-733 for the kept one, whose holder is named first.

Evidence: `tools/harness/view_battle_stages.py` (single, a case each) and `battle_doubles.py` with `PT_DOUBLES_LINES=1`
(the double's order, and Intimidate at a switch: 664 and 732 for all three abilities). One run each: `likely`. The other
entries of the seven are `likely` too, read from the bank. `guess`: Intimidate's lines as a battle opens and after a faint, taken
as at a switch. Not told: Intimidate of one that a move brings in (O164), and one that takes Attack from -5 to -6 as it
comes in after a faint, which our screen sees only when it is at -6.

**Halts** (`battle_screen_halts.cpp`; `sim::battle::Halt`, in the order the engine meets them): what a battler's status does as
its move comes. The first entry of each, + 1 for a wild one's, + 2 for a trainer's; frames from the letters being out.

| Cause | Line | Sound of its animation | To what comes next | With the battle scene off |
|---|---|---|---|---|
| Frozen | 111 | 2052, twice, 18 apart | 179 | 48 |
| Thaws, by the draw or a hit | 114 | none | 45 | the same |
| Thaws, by its own move | 117, with the move | none | 50 (`guess`) | the same |
| Asleep; wakes, by itself or by Wake-Up Slap | 299; 302 | 2013; none | 189; 44 | 48; the same |
| Paralysed | 130 | 1970 | 140 | 48 |
| Confused, whether it then moves or not | 150 | 2001, 4 times, 10 apart | 156 | 36 |
| Hurts itself | 797, one form | the plain hit's, 1790, at 35 | its bar, then as after a hit | the same |
| Is confused no more | 153 | none | 42 | the same |
| In love, whether it then moves or not; held by it | 165-171, seven forms as Intimidate's; 172 | 2025, 4 times, 18 apart; none | 175; 48 | 36; the same |
| Flinches | 181 | none | 53 | the same |
| Recharges | 360 | none | 48 | the same |
| Loafs with Truant | 832 | none | 50 (`guess`) | the same |
| Taunted; its move is disabled | 613; 609, both with the move | none | the wait for the player | the same |
| Heal Block bars its move | 1057, Heal Block's name in buffer 1 and the move's in 2; 1054 after a drain that it keeps from healing, its name in buffer 1 (`likely`) | none | the wait for the player | the same |

The first sound of an animation comes 50 frames after the letters are out. A hit that thaws or wakes says so after its
effectiveness line. Evidence: `tools/harness/view_battle_halts.py`, a single battle, four seeds where a draw decides; one run
each: `likely`. Truant's and Disable's lines are read from the bank, not seen: `likely`; in a double battle none was
recorded, and the same lines and times are taken there: `guess`.

A held berry that cures (`Halt::Kind::Eats`) shows after the action before it, as a berry that heals does: 2026 at 11 and 59
and 1807 at 107 frames, and the line at 184, 30 frames once its letters are out (`guess`: the healing berry's). The lines, with
the item's name: paralysis 875, poison 878, a burn 881, a freeze 884, sleep 887, confusion 890, a status and confusion at once
896 (`view_battle_unsaid.py`'s `berry-` cases, single battles, a run each: `confirmed` but for the player's own 884 and 881's
wild form, read from the bank).

**Statuses and failures** (`battle_screen_statuses.cpp`; `sim::battle::Action`'s `outcome` and `given`). The first entry of
each. A status move's own animation is played first, then the status's, whose sounds stand `apart` frames from each other
and whose first is `to the line` frames before the line; a hit's comes after its effectiveness line. With the battle scene
off the line comes at once.

| Status | Brought by a move | By an ability | There already | Sound | To the line |
|---|---|---|---|---|---|
| Sleep | 47 | 50 | 57 | 2013 | 126 |
| Poison; bad poison | 63; 79 | 66 | 76 | 1979, 3 times, 8 apart | 90 |
| A burn | 85 | 88 | 98 | 2010 | 60 |
| Frozen | 101 | none | none | 2052, twice, 18 apart | 116 (`guess`) |
| Paralysis | 120 | 123 | 133 | 1970 | 80 |
| Confusion | 156 | none | 159 | 2001, 4 times, 10 apart | 106 |
| Love | 162 | 707 | none: 796 | 2025, 4 times, 18 apart | 125 (`guess`) |

An ability's line, Synchronize's too, names its holder, the ability and who has the status now, and has seven forms, as
Intimidate's. Rest says 205, 158 frames after its sleep's sound, fills the bar and says 184. A move that does nothing
has no animation: 12 for a miss, by its user; 796, one form, where it fails, another status standing among it; 15 for a target
that protects itself, 200 under Safeguard and 273 under Mist, by the target; 635 for one whose ability takes the move and
heals it, 638 where there is nothing to heal, with the ability's and the move's names.

Evidence: `tools/harness/view_battle_halts.py`, a single battle: each status but frost and love by a status move, paralysis,
confusion and a burn by a hit too, on eight seeds with the same times; Static, Effect Spore, Poison Point and Flame Body as
the player's; Synchronize both ways; Rest; the failures. `likely`, a run each. Read from the bank, not seen: frost, love, 635, 638
and Effect Spore's sleep and paralysis. In a double battle the same lines and times are taken: `guess`.

**What a move begins** (`battle_screen_begins.cpp`; `sim::battle::Action`'s `drained`, `recoiled`, `holds`, `told` and
`blows`). Its line comes as its animation ends, `usedHold` after the move's own line. The first entry of each, by whom it is about:

| About | Entries |
|---|---|
| Nobody, one form | rain 799, sand 804, sun 807, hail 810, Gravity 997, Haze 817, Perish Song 822, Mud Sport 587, Water Sport 588, Pain Split 820, Heal Bell 821, Aromatherapy 592, Splash 795 |
| The user's side, + 1 for the foes' | Light Screen 190 and Reflect 194 (in a double battle 192 and 196), with the move; Safeguard 198, Mist 271, Tailwind 1230, Lucky Chant 1241 |
| The other side, the player's first | Spikes 427, Toxic Spikes 1063, Stealth Rock 1077 |
| The user, three forms, and the target, three forms | Snatch 577 and Grudge 565; Gastro Acid 1012 |
| The user, three forms | Protect and Detect 282, Endure 442, Magic Coat 571, Focus Energy 276, Substitute 348, Belly Drum 449, Destiny Bond 388, Ingrain 536, Aqua Ring 1027, Magnet Rise 1033, Charge 487, Stockpile 317 with its count, Power Swap 1015, Guard Swap 1018, Mimic 836 and Sketch 385 with the move, a heal 184 |
| The target, three forms | Leech Seed 290, Disable 366 with the move, Encore 372, Torment 494, Taunt 500, Embargo 1135, Heal Block 1051 (`likely`), Mean Look 408, Worry Seed 1021 with the ability |
| The user, then the target, seven forms | A Ghost's Curse 417, Yawn 545, Foresight and Miracle Eye 432, Lock-On 378, Psych Up 452 |
| The target of a hold | Bind 235, Wrap 248 and Clamp 255, then the user, seven forms; Fire Spin and Whirlpool 242, Sand Tomb 245, Magma Storm 1247, three |

What the move costs or gives the user drains or fills its bar before the line; Charge's and Stockpile's come before their
stages. After a hit's effectiveness line: 82 with the target drained, 279 with the user's recoil. A crash says 268 after
the miss. The user's fall, by either or by Self-Destruct, Explosion and Memento, comes last, after the target's. A one-hit knock-out says 775. A move of several strikes plays its animation, the hit's sound and the bar once
for each strike, with 774 after a critical one, and at the end says 46 with how many. A miss of a move at both foes says 24, about
the target, and a healing move at full HP 187.

The lines of Spikes, Healing Wish, Gastro Acid, Snatch, Grudge, Psycho Shift and Color Change are read from the bank and not yet compared with the game's
screen: `likely`.

Evidence: `tools/harness/view_battle_halts.py`, a single trainer battle, `uses-`, `hurt-`, `ghost-` and `drawn-` cases for
both sides, one run each: `likely`. Read from the bank, not seen: Aromatherapy, Sketch, Toxic Spikes' and Stealth Rock's forms but
the two seen each, and the lines that only a double battle has (192, 196), a `guess` as to where they stand.

**What a hit meets and what runs out.** `tools/harness/view_battle_unsaid.py`, a single trainer battle, one run a case,
`confirmed` for the order and `likely` for the frames:

| What | On the screen |
|---|---|
| Rough Skin | after the hit's bar the mover's falls, then 672, the holder first: seven forms |
| Aftermath | the same with 1099, before the holder falls; a mover that it takes falls after the holder |
| A hit a substitute takes | its sound, no bar, and 354, which waits for the player; then how the type takes it (780) |
| The substitute's last | after 354 the doll breaks ([below](#a-substitutes-doll)), and 36 after the slide in begins, 357, which waits too |
| What runs out at the turn's end | first of all, before the weather: Reflect, Light Screen, Mist, Safeguard, Tailwind, Lucky Chant, each for the player's side, then the foes'; 40 frames after the letters the next step |

Read or guessed, not seen: Light Screen after Reflect, Tailwind's place and Safeguard's before Lucky Chant's (the order of the counts,
battle-moves.md, Reflect and Light Screen), Gravity's place, 357 before 780 in one hit, and a critical hit on a substitute,
which says nothing here. 148, a second line for a screen's end in the bank, came in none.

**What is said as one comes in.** The engine notes it by battler (`BattleState::arrivals`, saved, cleared as a turn begins), and
`src/apps/battle_screen_arrivals.cpp` tells it for a lead, a switch, a next Pokémon and a double battle's members, in this order:

| What | On the screen |
|---|---|
| Toxic Spikes | the poison's animation, then 63, or 79 for bad poison; 1065 or 1066, by the side, as a Poison type takes them up; 650 as Immunity, or Leaf Guard in sun, keeps the poison off; nothing with Magic Guard |
| Spikes | the bar falls, then 429 |
| Stealth Rock | the bar falls, then 1079 |
| Healing Wish's newcomer | after all of these 1005, and the bar fills |
| Trace | 679, the holder then whose ability, seven forms; then the copied ability's own line |
| Pressure, Mold Breaker | 1238, 1087 |
| Anticipation, Forewarn, Frisk | 1106, 1109 with a foe's move, 1118 with a foe's item; nothing where no foe has a strong move or an item |
| Drizzle, Sand Stream, Drought, Snow Warning | the weather plays (sounds 2044, 2022, 1532, 2052; 137, 119, 147 and 195 frames to the line), then 619, 695, 698, 701; nothing where that weather is up without end |
| Intimidate | as above |

`tools/harness/view_battle_unsaid.py`'s `in-` cases, the player's switch in a single trainer battle, one run each: the order is
`confirmed`, the frames `likely`. The same lines at an opening, for a foe and in a double battle are `likely`: the forms are read
from the bank. Which of two tied moves Forewarn shows, and which of two items Frisk does, is a `guess`; their draws are measured.
Slow Start (1112) and Download (622) were seen, but the engine does not play those abilities yet. One that Roar or Whirlwind
brings in is first told of as dragged out: it stands there 213 frames after the move's line, the ball's sound (1798) comes 49 to 67
after, and 92 later 603, `confirmed` for a foe and the player's own (`roar-` cases). That its arrival's lines follow, as those of
one U-turn or Baton Pass brings in, is `likely`.

**Moves whose lines come at other places.** The tool's cases of each name, single trainer battle, both sides; one run each, so
the lines and their order are `confirmed` and the frames `likely`; in a double battle all is `likely`.

| Move | What is said |
|---|---|
| Snatch taking a move | the move's own line by its first user, then 580 with the snatcher and whose move it was, seven forms, and the animation by the snatcher (`likely`) |
| A faint with Grudge | 568 with the move that lost its PP, after the faint (`likely`) |
| Color Change | 641 with the type, after the hit (`likely`) |
| Magnitude | its own line, 126 frames, 448 with the number, 90 to the animation |
| Bide | on its later turns 332 in place of the move's line, with the same animation, then 335 with the second one |
| Uproar | 308 after its first hit; at each turn's end 311, and at the last 314; 305 as it wakes one; 323 or 326 as it keeps one awake (battle-moves-3.md, Uproar) |
| Spite | 398 with the move and the PP it lost |
| Future Sight | 472; as it lands, at the turn's end, 475 with its name, then sounds 1948 and 1903 before the hit. Doom Desire's 478 is `likely` |

How well Future Sight's hit works is not said, as its landing reads no type.

**An item used** (`tellAid`, from `Turn::aids`). `tools/harness/view_battle_items.py`, a single trainer battle, one run a case: the
lines and their order are `confirmed`, the frames `likely`; in a double battle all is `likely`.

- The player's: 1206 with the item, and 73 frames after its letters sound 1807 (none for Guard Spec.). What follows, with the
  item's own sound, stays 90 frames once its letters are out:

| Item | Sound, after 1807 | Then |
|---|---|---|
| one that gives HP | 1956, 85 | after 90 the HP bar, then 1214 with the HP; a cure beside it is not said |
| a cure for one status | 1956, 85 | after 90: sleep 1210, poison 1207, paralysis 1208; a burn 1209, ice 1211, confusion 1212, love 1213 `likely`, read from the bank |
| Full Heal, whatever it cured | 1956, 85 | after 90, 1229 |
| Full Restore at full HP | 1956, 85 | after 90, 1250 |
| an X item | 2059, 74 | after 80, 1203 with the stat |
| Dire Hit | 1965, 82 | after 106, 1205 |
| Guard Spec. | 1985 three times, 10 apart | after 156, 1204 |

- A trainer's: sound 1516 and 858 with its class, name and item, and 41 frames after the letters the HP bar and no more, or the
  line: a cure's as a held berry's (878, 881, 887 and 875 seen, 884 and 890 `likely` for an item of the bag), an X item's 756 with the item and the stat.
- An item on a member that is not out, and an Ether, say nothing in the battle's box.

**The lines of a battle, said and not said.** Bank 368 of `msgdata/pl_msg.narc`, the first entry of each; a line about a
battler takes + 1 for a wild one, + 2 for a trainer's. The entries not said yet are `likely`: read from the bank, not seen
in the running game but where the last column says so. "Known" is what the engine keeps of the turn for the screen
(`sim::battle::Turn`): with no there, the engine must note it first.

| What | Entries | Said | Known |
|---|---|---|---|
| A miss, no effect by type, a critical hit, not very and super effective | 12, 27, 774, 779, 780 | yes | yes |
| A faint, experience, a level, a move learnt | 30, 1 and 2, 3, 4 | yes | yes |
| The first turn of Fly, Dig, Dive, Bounce, Shadow Force, SolarBeam | 223, 226, 229, 232, 1082, 214 | yes | yes |
| The same of Razor Wind, Skull Bash, Sky Attack | 211, 217, 220 | yes | yes |
| The turn's end: weather goes on or stops, sand and hail hurt | 801, 805, 808, 811; 803, 806, 809, 812; 285 | yes | yes |
| The turn's end: poison, a burn, a curse, Leech Seed, a hold and its end, Perish Song's count | 73, 95, 424, 296, 262, 265, 439 | yes | yes |
| The turn's end: Aqua Ring, Ingrain, Wish, Dry Skin | 1030, 539, 533, 635, 1090 | yes | yes |
| A berry that heals | 908 | yes | yes |
| A stage that rises, falls, goes no further, or is kept by an ability | 750-773, 142, 145, 664, 669, 704, 732 | yes | yes |
| A one-hit knock-out | 775 | yes | yes, by the move |
| How often a move of several strikes hit | 46 | yes | yes |
| Recoil; a drain; a crash | 279; 82; 268 | yes | yes |
| Liquid Ooze; with Magic Guard at Leech Seed | 720; 727 | yes | yes |
| Rapid Spin: free of a hold; what it blew away | 459; 466 | yes | yes |
| Asleep, paralysed, frozen, in love, in confusion, flinching, loafing as its move comes; a turn of recharging | 299, 130, 111, 165 and 172, 150 and 797, 181, 832, 360 | yes | yes |
| Falls asleep, is poisoned (badly), burned, paralysed, frozen, confused | 47, 63 (79), 85, 120, 101, 156 | yes | yes |
| Is so already; is not affected | 57, 76, 98, 133, 159; 60 | yes; no | yes; no |
| A status kept off by type; by an ability; a move an ability made ineffective | 27; 329, 644, 647, 650, 653, 686 and 625; 714, 734 | yes | yes |
| Flash Fire lit; Motor Drive's Speed | 656; 622 | yes | yes |
| What Mold Breaker let land, ended by the ability; Yawn's sleep, and one kept awake | 740; 47, 329 | yes | yes |
| Wakes, thaws, leaves confusion | 302, 114, 153 | yes | yes |
| Cured by an ability, by a held item | 717; 875-890 and 896 | yes | yes |
| Weather begins, by a move; by an ability | 799, 804, 807, 810; 619, 695, 698, 701 | yes | yes |
| Leech Seed planted; a curse laid; a hold begins | 290; 417; 235-255 | yes | yes |
| Reflect and Light Screen, Safeguard, Mist, Tailwind, Lucky Chant, Gravity begin; end | 190-196, 198, 271, 1230, 1241, 997; 288, 203, 288, 1232, 1085, 1004 | yes | yes |
| Protected by Protect, Mist, Safeguard | 15, 273, 200 | yes | yes |
| A move fails; nothing happens (Splash); has no target | 796; 795; 1234 | yes; yes; no | yes; yes; no |
| Disable, Taunt, Torment, Encore land; bar a move already chosen, or one picked (A barred move) | 366, 500, 494, 372; 609, 613; 609-616, 823, 1057 | yes | yes |
| Spikes, Toxic Spikes, Stealth Rock laid; they hurt | 427, 1063, 1077; 63 or 79, 1079 | yes but Spikes, which the engine refuses | yes |
| A substitute made, hit, gone | 348, 354, 357 | yes | yes |
| Magnitude's number, Bide, Uproar, Spite's PP, Future Sight, one dragged out by Roar | 448; 332, 335; 308, 311, 314; 398; 472, 475; 603 | yes | yes |
| Trick: the items change places; who obtained what | 510; 513 | yes | yes |
| Water Absorb and Volt Absorb heal | 635 | yes | yes |
| An ability shown as its battler comes in: Pressure, Mold Breaker, Frisk, Anticipation, Forewarn, Trace; Slow Start, Download | 1238, 1087, 1118, 1106, 1109, 679; 1112, 622 | yes; no | yes; no |
| Static and its like at a touch; Rough Skin and Aftermath | 123, 66, 88, 707, 50; 672, 1099 | yes | yes |
| An item used by the player; by a trainer | 1206, then 1203-1205, 1207-1214, 1229, 1250; 858, then 756, 875-890 | yes | yes |

**Not drawn yet** (O41): the particles; after a catch, the ball's fading, the jingle (sequence 0x467 in the game), the
Pokédex line (871) and page and the nickname question; the stats and moves a level brings, the fainted Pokémon's drop (it stays until the end), the
party's DS list in battle, a multi battle's opening and the bob.

## A substitute's doll

Measured by the player's Turtwig and a wild Starly, Substitute and then Tackle by both for some turns (a scratch harness script,
2027-01-02: the sprites' words in memory each frame, the script commands, a picture every sixth frame). `src/apps/battle_screen_doll.cpp`
puts it into a turn's beats; nothing of it is in the battle's state but the condition bit that the rules have.

| What | In the game | |
|---|---|---|
| Pictures | `pl_otherpoke.narc` (archive 117): 248 from behind, 249 from the front, colours 250 | `confirmed` |
| Place | Its middle at row 128 for the player's, 74 for a foe's; no shadow but the battler's own | `confirmed` |
| It comes | Within Substitute's script; it stands until it breaks or its owner leaves | `confirmed` |
| A slide | Scripts 16 (out) and 15 (in) of `we_sub.narc`, sound 1983: 144 dots to its own side in ten passes of two frames | `confirmed` |
| A move of its owner | The doll out at 0; the owner in at 33; the move at 65; 4 after the move's last command the owner out, and the doll in 33 later | `confirmed`, both sides |
| A hit on it | The move plays at it and it blinks; no HP bar | `confirmed` |
| It breaks | Script 26, sound 1984: it fades over 20 frames; the owner slides in at 72 | `confirmed`, both sides |

In a double battle the doll comes the same way, stands in its battler's place, and its owner's move has the same frames
(`confirmed` for battlers 0 and 3).

Guesses: with the battle scene OFF the doll is there
or gone at the turn's end, with no slides; the doll does not come back after the first turn of Fly and its like; of a move that
hits more than once, each strike that plays its animation has its own slides.

## A move that calls another

Metronome, Copycat and Mirror Move by the player, Metronome by a wild Starly, Assist by battler 0 of a double battle (a scratch harness script, 2027-01-02: a picture every sixth
frame and the script commands by frame). `tellBefore` in `src/apps/battle_screen_moves.cpp` tells the caller
(`Action::calledBy`) before the called move's first action.

| What | In the game | |
|---|---|---|
| Order | The caller's line, its animation, the called move's line, its animation | `confirmed`, either side |
| From the caller's last command to the next line | 12 to 17 frames | `confirmed` for Metronome, by both sides, Copycat and Assist |
| Mirror Move, whose script is empty | Its line stays about 40 frames after its last letter | `confirmed` |
| A later turn of a called move that holds its user | The caller is not told again | `guess` |

With the battle scene OFF both lines are told and no animation is played (`guess`).
