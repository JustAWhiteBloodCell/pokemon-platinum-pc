# The town map

Fly in the party screen's member menu opens the town map: the overworld drawn as the game draws it, a cursor over its
blocks, and the open towns to fly to. What the game does is in [town-map.md](../re/town-map.md); this page says what
the engine does of it: `src/apps/town_map.*`, tested by `tests/town_map_test.cpp`, and its place in play,
`apps::FieldMenus` (tested by `tests/field_menu_test.cpp`).

## The map

`apps::readTownMapData` reads the blocks (`data/tmap_block.dat`), the 20 icons and 13 extra zones (overlay 80) and the
overworld grid's zone plane; `apps::readTownMapArt` the two screens, their tiles and colours, and the cursor's, player's
and icons' cells. `apps::openTownMap` puts the cursor on the player's block and opens each icon whose Fly flag is set.

`apps::stepTownMap` runs a frame. A held direction steps the cursor a block on the first frame the engine sees it held
(the game: the second), then once each 6 frames (the game: 6 or 7), both ways for two directions, within x 1-28 and
z 6-28. After a step, the open icon its block picks is selected. A, between steps, on a block of the table with a
selected icon chooses it; B closes. `apps::townMapLanding` finds the open town's outside tile in the icon's zone (and
for zone 172, the one in the cursor's block) among `Game::flyTowns`.

`apps::townMapPicture` draws the top screen: the map, the roads blended over it, the icons in their colour rows (the
selected one flashing), the player and the cursor, the question (bank 615 entry 0) and the block's place name. In one
run its picture matched the game's but for 12 pixels where the cursor meets Twinleaf's icon.

## In play

When the party menu's check allows Fly, `FieldMenus::flyFrom` hides the menus and opens the map; `FieldMenus::step`
then gives it the frame, with the held keys. B brings the party screen back. A on a town closes it and hands the
member and the landing to `pt_play` (`FieldMenus::takeFly`), which makes the use (`Game::use` with Fly and the tile);
`field_menu_test` flies from Route 201 to Twinleaf, which it reaches on frame 346.

## Not done

O98: the footprints, the bottom screen, the fades and sounds, the cursor's step drawn between blocks, the cursor's
animation (cell 1 is always drawn), which blocks the unlock bits name and what sets them (no masked block is named),
and slot 17 (Route 221), whose flag is not its heal point row's: it can be selected while the row's flag is clear,
and A then does nothing.
