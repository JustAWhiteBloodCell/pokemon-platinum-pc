# Battle view

A battle drawn on one screen ([pc.md](pc.md) R2, R3): what the game shows on its main screen, from the player's ROM,
with the lower screen's commands moved onto it as a menu. The view reads the battle; it never changes it.

## The picture

`apps::battlePicture` makes the DS's 256 x 192 main screen from `apps::BattleArt`: the background, then the other
side's Pokémon, then the player's, then the message box. `pt_battle_view` writes it as a picture for comparing with the game's.

Evidence is `tools/harness/view_battle_picture.py`, run on two battles while the game asks for the player's command:
the wild one of `wild-jit.dst` (Turtwig against Starly) and the rival's of `battle-jit.dst` (Turtwig against Chimchar).
The game's picture is taken with only BG0 (the 3D layer the Pokémon are drawn on), BG1 (the message box) and BG3
shown.

**Background** (`assets::battleBackground`). From `battle/graphic/pl_batt_bg.narc`: tiles member background + 3,
screen member 2 (the same for every background), colours member 0xAC + 3 x background + time of day, the screen's top
left 256 x 192, the backdrop where a tile's colour is 0. `confirmed` for background 0 by day in both battles: BG3's
screen in VRAM is member 2, its colours 0-111 are member 0xAC, and the tiles shown are member 3's but under the two
platforms. Other times of day (members + 1 and + 2) are a `guess`, not run. Which background a battle has comes from the map; not read.

**Platforms** (`assets::battlePlatform`). Two cells from `battle/graphic/pl_batt_obj.narc`, picked by the battle's
platform kind (0-23) through tables in overlay 16 (`assets::readPlatformTables`): the tiles member from the side's
u16 table (0x0227009C for the player's side, 0x0227006C for the other), the cells member 0x80 or 0x83 (cell 0), and
the colours from the table at 0x02270134, three a kind (day, evening, night). In both battles the game shows the
platforms in BG3, its 8-bit tiles holding the platforms' 4-bit tiles shifted to colours 0x70-0x7F, which hold the
platforms' colours. `confirmed`: kind 2 (members 127 and 130, colours member 1) in the wild battle and kind 0 (135 and
136, colours 7) in the rival's. With them the engine's whole picture equals the game's but for the shadow under the
other side's Pokémon: 64 and 68 pixels. Each cell's origin rests at (64, 136) for the player's side and (192, 88) for
the other. Not drawn or confirmed: how they move during the battle's opening, and how the kind and the time of day
follow from the map and the clock.
Kind 23's other-side platform (member 176) is blank.

**Sprites** (`assets::pokemonSprite`). From `poketool/pokegra/pl_pokegra.narc`, six members a species: back female,
back male or genderless, front female, front male or genderless, colours, shiny colours. A female-only species has its
sprites in the female members alone. The tiles are scrambled (graphics-2d.md) and hold two 80 x 80 frames side by
side; the still picture is the left one. The other side's Pokémon has a shadow under it in the game, not drawn (O41). `confirmed`: the engine's sprites equal the game's in every pixel they cover,
2,483 in the wild battle and 2,470 in the rival's (male Starly and Chimchar from the front, Turtwig from behind).

**Placement.** A sprite's frame is drawn with its top left at (24, 73) for the player's and (152, 11) for the other
side's, lowered by its height less its rise. Its height is the byte of `poketool/pokegra/height.narc` member species x 4
+ the same choice as above, and equals the frame's blank rows below the sprite for all 960 sprites drawn
(`tests/battle_view_test.cpp`). Its rise is the species' signed byte of `poke_yofs.narc` member 0. `likely`: the rule
fits Starly (height 20, rise 1, at row 30), Chimchar (18, 2, row 27) and Turtwig (8, 1, row 80) and no other species
has been run. The player's sprite bobs in the game, its top going 80, 81, 82, 81 and back over about 36 frames; the
engine draws it at the top of its bob (O41).

**Messages.** The battle's message box is the field's ([play.md](play.md), Talking: frame style 0, the same tiles,
colours and window, the text at the same place), with one change: where the field's frame is clear (its colour 0),
the battle's shows the frame's colour 10. `confirmed` in both battles: BG1's frame tiles in VRAM are
`graphic/pl_winframe.narc` member 2's with every colour-0 pixel written as 10, palette 10's colours 1-15 are member 25's,
palette 11 holds `graphic/pl_font.narc` member 7's, and the engine's box with message 921 of bank 368 ("What will
{0} do?") and buffer 0 the species' name equals the game's in every pixel. Bank 368 of `msgdata/pl_msg.narc` is the
battle's: the game fetched entries 921 and 924-927 (the command words) from it while asking for the command, seen
by a harness hook on the message-fetch routine. Bank 412 entry s is species s's name: `confirmed` for Turtwig, 387,
whose name in buffer 0 the box shows (a nickname would take its place; not run). Whether the box follows the
player's frame style option is not known: the saves run have style 0. `pt_battle_view --message N` draws message N
of the battle's bank with the player's species' name.

**Not drawn yet** (O41): the shadow, the platforms' slide, the HP boxes with names and levels, messages other than
the box's first page, the command menu, forms (Unown, Castform, Deoxys, Burmy and Wormadam, Cherrim, Shellos and Gastrodon, Rotom, Giratina,
Shaymin, Arceus; refused with an error) and Spinda's spots (refused), trainers' sprites, and the bob.
