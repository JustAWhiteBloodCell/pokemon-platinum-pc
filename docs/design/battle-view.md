# Battle view

A battle drawn on one screen ([pc.md](pc.md) R2, R3): what the game shows on its main screen, from the player's ROM,
with the lower screen's commands moved onto it as a menu. The view reads the battle; it never changes it.

## The picture

`apps::battlePicture` makes the DS's 256 x 192 main screen from `apps::BattleArt`: the background, then the other
side's Pokémon, then the player's. `pt_battle_view` writes it as a picture for comparing with the game's.

Evidence is `tools/harness/view_battle_picture.py`, run on two battles while the game asks for the player's command:
the wild one of `wild-jit.dst` (Turtwig against Starly) and the rival's of `battle-jit.dst` (Turtwig against Chimchar).
The game's picture is taken with only BG0 (the 3D layer the Pokémon are drawn on) and BG3 shown.

**Background** (`assets::battleBackground`). From `battle/graphic/pl_batt_bg.narc`: tiles member background + 3,
screen member 2 (the same for every background), colours member 0xAC + 3 x background + time of day, the screen's top
left 256 x 192, the backdrop where a tile's colour is 0. `confirmed` for background 0 by day in both battles: BG3's
screen in VRAM is member 2, its colours 0-111 are member 0xAC, and the tiles shown are member 3's but under the two
platforms. The time of day, 0-2, is picked from the battle's clock value (0-1 day, 2 evening, 3-4 night) and only for
backgrounds 0-5: a `guess` from the explainer, not run. Which background a battle has comes from the map; not read.

**Platforms.** The two grass or dirt platforms under the Pokémon are drawn into BG3's tiles by the game: about 130 of
its 641 tiles on screen differ from member 3, and none of them is whole in any member of `pl_batt_bg` or
`pl_batt_obj`. Not drawn (O41).

**Sprites** (`assets::pokemonSprite`). From `poketool/pokegra/pl_pokegra.narc`, six members a species: back female,
back male or genderless, front female, front male or genderless, colours, shiny colours. A female-only species has its
sprites in the female members alone. The tiles are scrambled (graphics-2d.md) and hold two 80 x 80 frames side by
side; the still picture is the left one. `confirmed`: the engine's sprites equal the game's in every pixel they cover,
2,483 in the wild battle and 2,470 in the rival's (male Starly and Chimchar from the front, Turtwig from behind).

**Placement.** A sprite's frame is drawn with its top left at (24, 73) for the player's and (152, 11) for the other
side's, lowered by its height less its rise. Its height is the byte of `poketool/pokegra/height.narc` member species x 4
+ the same choice as above, and equals the frame's blank rows below the sprite for all 960 sprites drawn
(`tests/battle_view_test.cpp`). Its rise is the species' signed byte of `poke_yofs.narc` member 0. `likely`: the rule
fits Starly (height 20, rise 1, at row 30), Chimchar (18, 2, row 27) and Turtwig (8, 1, row 80) and no other species
has been run. The player's sprite bobs in the game, its top going 80, 81, 82, 81 and back over about 36 frames; the
engine draws it at the top of its bob (O41).

**Not drawn yet** (O41): the platforms, the HP boxes with names and levels, the text box and its messages, the
command menu, forms (Unown, Castform, Deoxys, Burmy and Wormadam, Cherrim, Shellos and Gastrodon, Rotom, Giratina,
Shaymin, Arceus; refused with an error) and Spinda's spots (refused), trainers' sprites, and the bob.
