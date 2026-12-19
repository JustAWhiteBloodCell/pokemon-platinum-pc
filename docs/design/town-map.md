# The town map

Fly in the party screen's member menu opens the town map: the overworld drawn as the game draws it, a cursor over its
blocks, and the open towns to fly to. What the game does is in [town-map.md](../re/town-map.md); this page says what
the engine does of it: `src/apps/town_map.*`, tested by `tests/town_map_test.cpp`, and its place in play,
`apps::FieldMenus` (tested by `tests/field_menu_screens_test.cpp`).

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
selected one flashing), the player, the cursor in its cell for the map's age (`apps::townMapCursorCell`), the
question (bank 615 entry 0) and the block's place name. In one run its picture matched the game's but for 12 pixels where the cursor meets Twinleaf's icon.

## The way in and out

`TownMap::age` counts frames from the A on Fly (1), and `TownMap::closing` from the map's A or B. `apps::townMapCover`
gives what shows on each frame, as town-map.md, Fades measured. First the party screen under a black cover of 2 to 16
sixteenths. Then the map in a circle (`apps::townMapIris`, black outside) of radius 42, 85 and 127, then whole. The
way out is the circle at 128, 85 and 42, then black, then the party screen or the field under a cover that fades
back. `apps::stepTownMap` takes no keys before age 72, and none after A or B. `apps::townMapDone` says when the cover
is gone: closing 66 after B, 115 after A. `town_map_test` checks every change of the cover against the run's frames,
the circle's rows at radius 42, and the cursor's cell on both sides of each change.

## In play

When the party menu's check allows Fly, `FieldMenus::flyFrom` closes the member menu and opens the map over the party
screen; `FieldMenus::step` then gives it the frame, with the held keys. B: the menus keep every frame until the way
out ends, and the party screen is back. A on a town hands the member and the landing to `pt_play`
(`FieldMenus::takeFly`), which makes the use (`Game::use` with Fly and the tile) on that frame. The party screen
closes, and the field runs under the map's way out, which `FieldMenus::overlays` draws over it. `field_menu_test`
drives the whole of it through `apps::stepMenusInPlay`, as pt_play does. It flies from Route 201 to Twinleaf and
reaches it on frame 346, and checks the frames on which B's way out gives the party screen back. None of it has been
seen in a window.

Command 170 opens the same map to look at (script-commands/100-199.md, Commands 169, 170, 800 and 738): play keeps
its screen open (`apps::serveAtOnce`), and `FieldMenus::step` opens the map over the field as `ScriptState::screen`
names it, the cursor on the player's block. A on a town chooses nothing; B's way out runs as Fly's, and when it ends
`stepMenusInPlay` closes the script's screen (`Game::closeTownMapView`) and the script goes on. A state loaded without
the screen closes the map. `field_menu_test` (`townMapView`) checks that A does nothing, that the screen stays open
until the way out ends, and that the field has the frame back after. Whether the game's way in and out for 170 are
Fly's is not run.

## Not done

O98: the footprints, the bottom screen, the sounds, OAM 6's moving sprite, row 0 keeping the circle's frame before,
the cursor's sprite lagging its block by a frame or two, which blocks the unlock bits name and what sets them (no
masked block is named), and slot 17 (Route 221), whose flag is not its heal point row's: it can be selected while the row's flag is clear,
and A then does nothing.
