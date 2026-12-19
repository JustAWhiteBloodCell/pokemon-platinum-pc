# The Pokédex's screen

The Pokédex's list page and entry page: what the game draws on the upper screen, as the harness showed it, and what
the engine does of it: `src/apps/dex_screen.*`, tested by `tests/dex_screen_test.cpp`. What the list holds and in what
order is [pokedex.md](../re/pokedex.md), The list, and the entry page's text banks are its The text; this page is only
their pictures. The field menu opens it in play ([field-menus.md](field-menus.md)), with the pictures, the area page,
the cry page, the size page and the forms page. The lower screen is not done.

**Pages: 6 of 6.** The game's Pokédex has six pages: the list, and an entry's info, area, cry, size and forms pages.
The harness opens the area, cry, size and forms pages with touches on the lower screen's tabs at (69, 22), (106, 22),
(145, 22) and (188, 22) (`confirmed` for Turtwig; the forms tab shows only once the record's +0x318 is 1, which script
command 556 sets; the info tab is at about (25, 22), not touched). The engine draws all six: the list, the entry (info)
page, the area page, the cry page at rest, the size page (its height and weight checks) and the forms page.

## The list page

Every file is a member of `resource/eng/zukan/zukan.narc` unless the text names another archive.

**Background.** BG3 (priority 3): screen 38 at (0, 0), and screen 39 at tile (1, 4), with tiles 28 and the colours of
member 0. BG2 (priority 1), the same tiles: rows 29-31 of screen 40 (42 in the national order) at screen rows 0-2, and
its rows 0-5 at rows 18-23.
BG1 (priority 0) holds the bottom text in `pl_font.narc` member 0, colour 2 with shadow 1 of BG row 0: bank 697
messages 0 and 1 at (8, 152) and (128, 152), and the seen and caught counts in three digits at (48, 170) and (180, 170).
BG0 is the 3D layer that draws the Pokémon's picture.

**Rows.** The cursor's row is always in the middle; four rows show above it and four below, while the list has them.
The sprites (priority 2) are tiles 81, cells 79 and the colours of member 3, which the game loads from hardware row 1
on, and it adds 1 to a cell's own row. Row k from the middle (k = -4 to 4) has its centre at entry k + 5 of
X {189, 185, 181, 177, 175, 170, 175, 177, 181, 185, 180} and Y {12, 22, 26, 42, 58, 82, 106, 122, 138, 142, 152}, and
the hardware palette 1 for the middle, else 7 + min(|k|, 3). At each centre: cell 0, the plate; a 120 x 16 text bitmap
from 64 left and 8 above it, with the row's number in three digits at x 22 and the name at x 49; and, for a caught
species, cell 1 at 54 left of the centre. Rows farther from the middle lie under nearer ones.

The number is the species' regional number (`poketool/pl_pokezukan.narc`), or in the national order the species. A row
for a number not seen shows the row's place (index + 1) and the name of species 0 (bank 412 message 0). The text is
`pl_font.narc` member 2, whose glyph values 1, 2 and 3 take the row's colours 3, 2 and 1; 0 is clear.

**Other sprites.** The knob, cell 2, at (248, 58 + cursor x 54 / row count), hardware palette 1. When the middle row is a
number not seen, the picture box shows cell 0 of cells 109 with tiles 111 at (56, 80), the cell's own row (10, so
hardware 11).

Evidence, `confirmed` by `tools/harness/dexscreen_picture.py` from `grass-jit.dst` with the Pokédex given: the engine's
picture (`dex_screen_view`) equals the game's upper screen at every pixel, at 5 bits a colour, for the state's own two
species (cursor 0), with 9 and 12 more species marked seen and some caught at cursors 7 and 25, and in the national
order (flag +0x31B set) at cursor 3. The layers,
sprites and palettes were found by dumping VRAM, OAM and palette RAM in the same runs, and the font by matching the
text bitmap's tiles with each font's glyphs.

Not run: a list longer than 54 rows (the knob's division), the game's repeat while Up or Down is held, and what the
list does at its ends.

## The entry page

Confirm on a species opens its entry page; Cancel goes back to the list.

**Background.** Tiles 33 and the colours of member 6, but in the national order row 0 is member 24's row 0. BG3
(priority 3): screen 50 at (0, 0), then 51 at tile (0, 3), 52 at (12, 8) and 54 at (0, 16). BG2 (priority 1): screen 57
at (0, 0). BG1 (priority 0), `pl_font.narc` member 0 in colour 2 with shadow 1: bank 697 messages 9 and 10 at
(152, 88) and (152, 104), and the height and weight messages at (184, 88) and (184, 104). Then the entry's text from
y 136, a line every 16 pixels, every line from one x: 128 - w / 2 for the widest line's width w, or 8 when w is 240 or
more.

**Sprites** (all priority 0), the hardware rows as the page loads them: 0, member 3's row 0; 1, member 12; 2-6,
member 13's five rows; 7, `poketool/pokefoot/pokefoot.narc` member 0; 8-12, member 3's rows 7-11. From the top:

- the caught mark, cell 1 of cells 79 (tiles 81), at (118, 32), row 0;
- the number and name, as a list row's, in a text bitmap at (108, 24), row 0's colours;
- the title, bank 697 message 102, in a text bitmap at (16, 0), row 1's colours;
- the plate, cell 0 of cells 79, centred at (172, 32), row 0;
- the category, bank 711's message, in a text bitmap at (114, 44), row 0's colours, from x (136 - w) / 2 for its width w;
- cell 17 of cells 88 (tiles 90), the frame, centred at (192, 52), its own row + 2;
- the footprint: cell 0 of `pokefoot.narc` member 2, tiles = member species + 3, centred at (120, 88), row 7;
- the type icons: for type t, cell {0, 6, 14, 10, 8, 5, 11, 7, 9, -, 1, 3, 2, 4, 15, 13, 16, 12}[t] of cells 88,
  centred at (170, 72), and the second type, if it is another, at (220, 72); its own row + 2.

The text bitmaps are `pl_font.narc` member 2, as the list's. A species seen but not caught shows category, height and
weight message 0, and no entry text, footprint or type icons. The text banks follow the record and language
(pokedex.md, The text); the engine's tool uses language 2.

Evidence, `confirmed` by `tools/harness/dexscreen_picture.py ... ENTRY` from `grass-jit.dst`: the engine's picture
equals the game's upper screen at every pixel, at 5 bits a colour, for Turtwig caught, Chimchar seen only, Starly
caught (two types) in the regional order, and Bulbasaur caught (two types) in the national order. The type icons' cells
come from opening one caught species of each of the 17 types in one run and matching each icon sprite's tiles in VRAM
with member 90. The category's x fits five species of widths 82 to 111. The title and category messages were found by
matching the text bitmaps' tiles with each message drawn in font 2.

Not run: an entry text 240 or more wide, another language's banks, Giratina's second form, the page's lower screen and
its buttons, and Up and Down on the page.

## The Pokémon's picture

The game draws it on the 3D layer (BG0), which the harness shows when it renders two frames or more (the layer comes a
frame late). It is the species' front battle sprite (`assets::pokemonSprite`, the male's), its 80 x 80 sheet's top
left at (16, 41) on the list page and (8, 33) on the entry page, the same for every species: no height or rise moves
it. On the list it is the middle row's species, seen or caught. `dex_screen_view` draws it, and `dex_screen_test`
checks where a sheet's pixel lands. In play the field menu reads each species' sprite once and keeps it; a species
whose sprite the reader refuses (O41) shows no picture.

Evidence, `confirmed` by `tools/harness/dexscreen_picture.py` with no box skipped: 0 pixels differ on the list page at
cursors 0 (Turtwig caught), 3 (Chimchar seen only) and 9 (Starly caught), in the national order at cursor 5
(Charizard), and on the entry pages of Chimchar, Starly and Bulbasaur (national).

Not run: female sprites (the game may show the female's for a species seen only as female), forms, Spinda, and
whether the picture turns or moves (only still frames 30 frames after opening were compared).

## The area page

The page the bottom screen's AREA tab opens from an entry page (a touch on (69, 22) in the harness). Files are
`zukan.narc` members unless named. `dex_screen_view --area SPECIES [--blend N]` draws it, and in play Right on an entry page opens it
(Keys, below), at the time of the game clock's hour.

**Background.** The entry page's colours (member 6) and tiles 33. BG3 (priority 3): screen 64, the Sinnoh map, at
(0, 0). BG2 (priority 1): screen 57 at (0, 0), the frame. The Pokémon's picture (3D layer, priority 2) has its sheet's
top left at (0, 81). The title is bank 697 message 103 at (16, 0) in the outlined font, as the entry page's title.

**Time.** Bank 697 message 36, 37 or 38 (morning, day, night) in the outlined font, in the
colours of hardware sprite row 4 (member 14's row 2: the page loads member 14's five rows at rows 2-6), at y 32 and x
(72 - w) / 2 + 8 for its width w. The page opens at the time of the game clock's hour (`dexAreaTime`): morning for
4-9, day for 10-19, night for 0-3 and 20-23, which is command 438's periods with 0 morning, 1 and 2 day, 3 and 4
night ([script-commands/400-499.md](../re/script-commands/400-499.md), Command 438). Evidence, `confirmed` by `dexscreen_picture.py ...
AREA BLEND=13 CAUGHT=41 HOUR=N` against `dex_screen_view --area 41 --time T`: 0 pixels differ for Zubat, whose night
areas differ from its day ones, at hours 0, 3, 4, 9, 10, 16, 17, 19, 20 and 23. The explainer's reading said the
time comes from the period the field hands the Pokédex. The time dial on the lower screen, which changes it, is not
done.

**Lit areas.** Layer 1 (priority 0) is a bitmap in BG row 8. The page reads four lists of area numbers from
`zukan_enc_platinum.narc` ([pokedex.md](../re/pokedex.md), The area data): group *time*, 5 + *time*, 3 (4 national)
and 8 (9 national). Member 2 holds a record of 0x24 bytes for each area: x, y, width and height in cells of a 30 x 30
grid, then a piece number for each cell. Two grids are built: the routes (the second list) and the fourth list's areas
not in it, each area's pieces ORed in at its place. Then every empty cell next to a cell of value 1 takes an edge
piece by its mask of such neighbours (up 1, down 2, left 4, right 8; a diagonal 0x10, 0x20, 0x40 or 0x80 only where
neither side next to it counts), through the table in `dex_screen_area.cpp`. Piece *v* is the 5 x 5 block at x 5*v* of
member 30 (routes) or 31 (the other grid); cell (c, r) is drawn at (89 + 5c, 30 + 5r), the other grid first and the
routes over it. The bitmap blends once over the map: each 5-bit channel min(31, (a * EVA + b * 16) >> 4), and is drawn
as it is over the frame or the Pokémon. `DexArea::blend` is the EVA drawn.

**Markers.** The first list's areas, then the third list's not in it, each a semi-transparent sprite (OAM mode 1) of
cells 106 with tiles 108, its colour rows from hardware row 2 on. Member 0 of `zukan_enc_platinum.narc` holds 4 bytes
an area: x and y in cells, and a kind byte. The cell's centre is at (92 + 5x, 32 + 5y); the cell is 2 (first list) or
3 (third list) for kind 0, a 16 x 16 square, and 0 or 1 for any other kind, a bar 16 x 64 high. Feebas (349) uses y
base 14 and cells 4 and 5 for the bar. A marker blends over the map as the lit pieces do, at the same EVA.

**The blink.** One step every 2 frames from when the page opens; c = step mod 32, EVA = c up to 16 and 32 - c after.
In even cycles the lit pieces show but on the last step (c = 31); in odd cycles the markers show but on the first
step (c = 0). So each shows for about 62 of 128 frames, with 2 frames of neither between. `blinkDexArea` sets the
blend and the turn; the field menu runs it from the frame Right opens the page. In the game the count starts after the
page's fade-in, 38 frames after the touch; the engine has no fade.

**Area Unknown.** With no area in any list (area 10 dropped from the first and third, as the explainer read it), cell 2
of cells 91 with tiles 93 at (160, 96), its rows from hardware row 2, and bank 697 message 35 in the time's font and
colours, centred on x 160 at y 88.

Evidence, `confirmed` by `tools/harness/dexscreen_picture.py ... ENTRY AREA [BLEND=N] [MARKS]` from `grass-jit.dst`: 0
pixels differ for Turtwig (Area Unknown), for Starly at EVA 13, and for Wurmple at EVA 13, whose two grids overlap;
and in the markers' turn at EVA 13 for Starly (a square), Zubat (squares and a bar), Golbat (area 10 dropped) and
Feebas (its own bar). The blink: `... ENTRY AREA BLINK` on Starly's page finds all 256 frames' BG1 bit, EVA and
marker showing as the rule above says. The explainer's reading said where the markers' cells, places and kinds come
from. The
layers, tiles, screens and palettes were found by dumping VRAM, OAM and palette RAM on the page; the explainer's
reading said how the lists, the records, the edge pieces and the blend work, and its rule rebuilt the game's layer 1
bitmap for Starly with 0 of 417 lit pixels different. `dex_screen_test` checks the edges of one lit cell, the markers'
order and cells, the blink's steps, the refusals, and the ROM's Turtwig, Starly, Golbat and Feebas.

Not done: the bottom screen's time dial and its keys, the map's four extra pieces (screens 65-68, opened by flags the
dex is given), the national order, and the fades in and out.

## The size page

The SIZE tab opens it on its height check; the lower screen's two buttons choose the view, and a touch at (190, 120),
on Weight Check, opens the weight check: a seesaw scene, not built. `dexSizePicture` draws the height check; `dex_screen_view --size SPECIES`
writes it.

**Layers.** As the area page's: the page's colours (member 6) and tiles 33. BG3 (priority 3): screen 74. BG0 is the 3D
layer (DISPCNT bit 3), priority 2: the two pictures. BG2 (priority 1): screen 57, the frame. The title is bank 697
message 105 at (16, 0) in the outlined font, as the area page's. BG1 (priority 0), the entry page's font and colours:
message 43 centred at y 24; in the left box the species' name (bank 412) at (26, 152), message 9 at (32, 168) and the
entry's height (DexEntry::height) ending at x 110; in the right box the player's name at (146, 152), message 9 at
(152, 168) and message 95 (96 for a girl), the player's height, ending at x 230.

**The pictures.** The Pokémon's front picture (80 x 80, as the entry page's) and the trainer's, each scaled by
256 / value: for a boy zukan_data.narc member 6 for the Pokémon and 5 for the trainer, for a girl 4 and 3 (pokedex.md,
The lists). Screen pixel x shows the picture's column floor((x - pivot) x value / 256) from its pivot's, and rows
alike. At 1x the Pokémon's centre is at (88, 88.25) and the trainer's at (167, 79.25), each moved down by its y offset
in pixels (members 10 and 9 for a boy, 8 and 7 for a girl), not scaled. The Pokémon scales about its centre, the
trainer about (168, 88) plus its offset. The Pokémon's colours are kept as a trace, each 5-bit channel divided by 16
(0 or 1 of 31); the trainer is black. By the explainer's reading (`likely`) the trainer is a sprite of zukan.narc's
own (tiles 0x5D, colours 0x0E, cells 0x5B, animations 0x5C, animation 5 or 6 by the player's gender) placed at
(168, 88 + offset) with a double-size affine scale; the engine draws the player's front picture (`trfgra.narc`, class 0,
or 1 for a girl: `apps::trainerFront`), whose shape is the same at 1x (0 pixels differ), and the sprite's cells
scaling apart is likely what leaves the trainer's edge rows different at other scales.

Evidence, `confirmed` for a boy by `tools/harness/dexscreen_picture.py ... ENTRY SIZE [SCALE=387:A,B,C,D]` from
`grass-jit.dst` (the player's name seven 0x12B, given to `dex_screen_view --player`): 0 pixels differ with the Pokémon at 512 and the
trainer at 256 (offset 9), and with the Pokémon at 256 (offset 10) and the trainer at 512 (offset 0); for Turtwig's
own values (503, 28; 256, 9) 28 pixels differ, all at the Pokémon's silhouette's edge. Writing the four arrays where the
entry page has loaded them (members 6, 10, 5 and 9, found by comparing RAM with every member) moved and scaled the
pictures as above;
the scale's rule and the pivots were fitted to frames at Pokémon scales 256, 300, 503, 512, 640, 768 and 1024 and
trainer scales 128-512: exact at 256 and 512, and at 300 (16 pixels) and 503 the edge rows differ, as at trainer scales
384 (42 pixels) and 200 (55): how the 3D engine steps through the texture is not modelled. The colours: at 1x every
channel value 0-31 of Turtwig's picture showed as value / 16, every one of the trainer's as 0. `dex_screen_test`
checks a pixel's place and colour at 1x for both pictures, a 2x picture's 2 x 2 block, and the values' refusals.

Not done (O99): the lower screen, the edge rows at other scales, Giratina's values (487's differ
from member 6's in RAM), and a girl's page, not run.

## The cry page

The CRY tab opens it. `dexCryPicture` draws its upper screen at rest; `dex_screen_view --cry SPECIES` writes it.

**Layers.** As the area page's: the page's colours (member 6) and tiles 33; BG3 is screen 70 (the picture's box, the
meter's box and the band), BG2 screen 57 (the frame); the title is bank 697 message 104 at (16, 0) in the outlined
font. The Pokémon's picture (BG0, the 3D layer) has its top left at (8, 25). BG1 holds one line across the band, row
151, in the page's colours row 9, colour 6.

**While a cry plays** (the explainer's reading, `likely`, not run): the lower screen's play button plays the cry, and
a 9-band meter of sprites (zukan.narc tiles 116, colours 19, cells 117, animations 115) shows in the meter's box,
each band's level counted from the cry's own samples (runs between crossings of the middle value, binned by a
9-byte table in the ARM9 code at 0x020E4D0C), with a hold of 2 x (cell + 1) frames a cell and a peak marker that
holds 16 frames. Not built: the engine plays no cry on this page and draws no meter (O99).

Evidence, `confirmed` by `tools/harness/dexscreen_picture.py ... ENTRY CRY` from `grass-jit.dst`: 0 of 49152 pixels
differ for Turtwig at rest (the screen from frame 32 after the touch on is unchanged). The picture's place was fitted:
at (8, 24) every picture pixel differed, at (8, 25) none. `dex_screen_test` checks the picture's place and the line.

## The weight check

The size page's other view: a seesaw that weighs the Pokémon (zukan_data.narc member 1, in hectograms) against the
player (380 hectograms, 340 for a girl: the explainer's reading, `likely`; 380 `confirmed` for a boy, as the seesaw
stays level at 380). `dexWeightPicture` draws it `frames` after it opens; `dex_screen_view --weight SPECIES [--frames
N] [--mass HG]` writes it. With one screen, Right on the height check opens it and Left goes back.

**Layers.** As the height check's, with screen 73 in place of 74, message 44 for the heading, message 10 for the
label and message 97 (98 for a girl) for the player's weight; the Pokémon's is the entry's (DexEntry::weight). The
sprites are zukan.narc tiles 93 and cells 91 in colours 14 (cell palette p is colours 14's row p, loaded at hardware
rows 5-9): cell 0 a pan, cell 1 the fulcrum, at (128, 106), priority 1, over the frame; cell 3 the player's icon
(cell 4 a girl's, the explainer's reading, not run). The Pokémon's icon is the party screen's (pl_poke_icon), frame 0.
The icons and pans are priority 3, under the beam (BG0, the 3D layer, priority 2), the Pokémon's icon under the pans
and the player's over them.

**The balance.** Overlay 21's table at offset 0x19030 (`rom::CodeTable{21, 0x19030}`): 17 rows of 20 bytes, +0 the
most difference the row is for (u32), +4 whether the beam wobbles first (u32), +8 the tilt's step (u16), +0xA the
tilt's end angle (u16, 0x10000 a turn), +0xC whether the lighter side's icon hops (u16), +0x10 the hop's speed (s32).
The first row whose most is at least |Pokémon - player| is used. Positive angles lower the player's side, used when
the Pokémon is the lighter; at equal weights the sign is the Pokémon's side. The scene steps once every two frames;
on step 6 after it opens it starts:

- The wobble, if the row has one: two swings of 15 steps, 0, 1, 2, 3, 3, 2, 1, 0, -1, -2, -3, -3, -2, -1, 0 units of
  0xB6, times the sign, then 3 steps level.
- The tilt: step n shows min((n + 1) x step, end), times the sign.
- The hop, if the row has one: from the second step after the tilt's end, step t (from 1) lifts the lighter side's icon
  (its pan stays) by floor(speed x t + t x t / 2) pixels, for max(-2 x speed, 1) steps; then the icon moves 2 pixels
  right for two steps, 2 left for two, and back.

**The beam** is a quad on the 3D layer (the explainer's reading, `likely`; its picture and place `confirmed` below):
zukan.narc member 36, a 128 x 16 image stored row by row, in colours 6's first row (the entry page's), colour 0
clear; its top left at (64, 88) when level, turned about its centre by the same angle as the sprites, and drawn a
pixel lower. The engine draws it as the 3D layer was fitted to: each corner turned in the 1/4096 fixed point, its x
rounded up and its y down; each row filled between the edges' crossings at the row's middle, the texture's place
interpolated along the edges and then the row and taken at each pixel's left side.

The beam's ends are the icons' centres, (128 + C, 64 + S) for the player and (128 - C, 64 - S) for the Pokémon, with
C = 56 cos(angle) and S = 56 sin(angle) in the game's 1/4096 fixed point, rounded down; each pan's centre is 24 pixels
below its icon's.

Evidence: the table's angles, steps and hops are the explainer's reading (`likely`), and every one of them was
`confirmed` by `tools/harness/dexscreen_picture.py ... ENTRY SIZE WEIGHT MASS=387:HG` and a trace of OAM and the beam's
angle (RAM 0x022E20A0) from `grass-jit.dst`, weighing Turtwig at 0-4000 hectograms: the tilts settle where the table
says (101: 2730, 375: 728 after the wobble, 380: level after the wobble), the wobble's steps are 182 apart, the hop
at 1500 (speed -2) lifts the player's icon 2 pixels for three steps and at 4000 (speed -16) to -23 and back in 32
steps, and the shake is the same at speeds 0, -2 and -16. OAM shows an angle two steps after it is set; the steps above are
as shown, counted from the frame the scene appears. Settled, the whole picture is the game's at 380 hectograms (level: 0 pixels differ); at
101, 375 and 1500 the sprites, words and background equal the game's and 86, 86 and 117 pixels of the turned beam
differ, inside the bar, where the 3D layer's texture stepping is not modelled. `dex_screen_test` (`balances`) checks the steps of a tilt, a wobble, a hop and a shake, and the table's
rows from the ROM.

## The forms page

Every species has it once the record's +0x318 is 1 (script command 556; with 0 the tab does not show: `confirmed`, as
Shellos's entry showed no forms tab in `grass-jit.dst` until the byte was set). `dexForms` lists what it shows, from
the record ([pokedex.md](../re/pokedex.md), The save), in the order the record saw them (the explainer's reading,
`likely`; the order `confirmed` for Shellos only):

| Species | Forms | Word (bank 697) |
|---|---|---|
| Shellos, Gastrodon | +0x108, +0x109: bit 0 the first seen, bit 1 another if it differs | 15 + form |
| Burmy, Wormadam | +0x10A, +0x10B: three slots of 2 bits, 3 none | 17 + form |
| Unown | +0x10C: the letters, 0xFF none | 20 |
| Deoxys | the top bytes of +0x40 and +0x80: four slots of 4 bits, 0xF none | 111 + form |
| Shaymin, Giratina | +0x320, +0x321, as Shellos | 115 + form, 117 + form |
| Rotom | +0x31C: six slots of 3 bits, 7 none | 119 + form |
| any other | the gender first seen (+0x84), then another (+0xC4) if it differs; a species of one gender (personal data's ratio 0 or 0xFE) that gender; a genderless one (0xFF) one entry | 13 male, 14 female, 21 genderless |

`dexFormsPicture` draws one form; `dex_screen_view --forms SPECIES [--form N] [--shellos B] [--gender G]
[--other-gender G]` writes it. **Layers.** The entry page's background (screen 50) and frame; two panels and an arrow
are sprites from zukan.narc tiles 122, cells 123 (0 the front panel, 2 the back panel, 1 the arrow) in colours 22,
the panels centred at (76, 96) and (180, 96) and the arrow at (248, 96), shown only with more than one form. The form's
word is in the outlined font in colours 22 row 0, centred in the 128 pixels from x 64, its top at y 136; the title is
bank 697 message 106 at (16, 0). **Pictures.** The front picture's top left is (36, 49) and the back picture's
(140, 49) lowered by poke_height.narc's value for the back picture (as in battle); both are cut off below y 129.
The female pictures show for a female entry. The pictures of forms other than 0 are not read (O41).

**Changing forms.** In the game A or a touch on the lower screen's button shows the next form, wrapping, with a
256-pixel slide over 16 steps and sound 0x68B (the explainer's reading, `likely`, not run); the engine shows the next
form at once, on Right or Confirm, and plays no sound (O99).

Evidence, `confirmed` by `tools/harness/dexscreen_picture.py ... ENTRY FORMS` from `grass-jit.dst`: 0 of 49152 pixels
differ for Turtwig (male) and Grotle (`SEEN=388`, row 1); for Shellos (`SEEN=422 RECORD=108:02` and `108:01`, row 59)
0 pixels differ outside the pictures (`SKIP=36,40,220,129`), the West then the East sea first and the arrow shown. The
pictures' places were fitted on Turtwig (back drop 8) and Grotle (13): the front one a pixel below the panel's centre
less 40, the back one lower by its drop. `dex_screen_test` (`forms`) checks the lists from records; the field menu
test checks the page in play.

## Keys

On the list, Up and Down move the cursor one row, Confirm on a species opens its entry page, and Cancel closes the
screen; on the entry page, Cancel goes back to the list. The game opens the area page with a touch on the lower
screen's AREA tab; with one screen, Right opens it from the entry page and Left goes back, Right on the area page
opens the cry page and Left goes back, Right on the cry page opens the size page and Left goes back, Right on the size
page's height check opens its weight check and Left goes
back, Right on the weight check opens the forms page once it is given and Left goes back, Right or Confirm there shows
the next form, and Cancel goes to the list from any of them, as B does in the game. The engine's cursor stops at the list's ends, and Confirm on a number not
seen does nothing; the game's behaviour there is not run.

The mouse (`pointedDex`, controls.md): on the list a click on a row, right of x 108 and taken by the nearest row
centre's height, moves the cursor to it within the list, and a click on the cursor's row opens its entry; on the
entry, area, cry, size and forms pages a click on the right half (x 128 or more) pages on, as Right, and on the left half back, as
Left; the right button is Cancel. Our
own, as the game touches only its lower screen. Tested in `dex_screen_test` (`pointing`).
