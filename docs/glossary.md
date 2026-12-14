# Glossary

Words this project uses in its own sense. Each entry says where the term is defined or used most.

**Test-bed script.** The talk script of the rival's mother in the rival's house (zone 412, local id 0: script file
1053, entry 0). A harness run talks to her and, as her script's command 73 starts, writes the command under test
over the rest of her script, usually followed by a cry (76) that marks when the script went on. The house state
and the helpers are in `tools/harness/script_commands.py`; the results are in [game-scripts.md](re/game-scripts.md).

**Test-bed person.** The rival's mother, whose talk script is the test-bed script. Runs read and change her person
record (her local id, tile, facing and flag words) to see what a command did.

**Cry marker.** A cry (command 76, usually of species 25) written after the command under test. The frame it plays
says when the script went on, and a cry of a variable shows the variable's value. See `tools/harness/script_commands.py`.

**Level script.** A zone's second script file (zone header word 6), whose entries run on entering a zone or while
a variable has a value, not when someone is talked to. [game-scripts.md](re/game-scripts.md), Level scripts.

**Common script.** A script numbered 2000 or more, kept in a shared file rather than a zone's own, such as the
nurse's (2021) or the SAVE script (2005). [game-scripts.md](re/game-scripts.md), Script numbers.

**Local id.** A person's number within its zone, as the zone's events list it; scripts name people by it. 255 is
the player. [events.md](re/events.md), People.

**Special objects 0xF1 and 0xF2.** Ids scripts use in place of a local id. 0xF2 is the first person whose movement
code is 0x30, a follower; 0xF1 is the hidden stand-in command 776 makes on a tile, for 94 to move. [game-scripts.md](re/game-scripts.md), Movement lists.

**Choice menu and list menu.** The two menus a script asks a question with. A choice menu (64 or 65, then 66s and
67) wraps from the last option to the first; a list menu (68, 70s, 71) scrolls and does not wrap. Both write the
picked option's value to a variable. [game-scripts.md](re/game-scripts.md), Choice menus and List menus.

**Field move.** A move used outside battle (Cut, Rock Smash, Strength, Rock Climb, Surf, Defog, Waterfall, Flash),
run by a common script of file 409, started by facing the thing or from the party menu. The **cut-in** is the
picture of the Pokémon that 197 shows before the move. [script-commands/100-199.md](re/script-commands/100-199.md), Commands 154, 214 and 197.

**Pokétch and its apps.** The watch the player gets in Jubilife City (command 305) and the programs on it, numbered
0-24, which scripts add one at a time (307). Kept in save section 5. [script-commands/300-399.md](re/script-commands/300-399.md), Commands 305-308.

**Runner pass (ROM pass).** The part of `tests/script_test.cpp` that, when `PT_ROM` is set, runs every entry of
every script file of the player's ROM in our script runner for up to 64 frames, with fixed answers in place of a
field, a party and a screen, and counts how many end. Its count is the one in the README.

**Stop.** Where the runner pass leaves a script that did not end: an unknown command, another error (such as a
person the pass does not place), or still running after 64 frames. `PT_SCRIPT_STOPS` writes them to a file.

**`Until::*`.** What a waiting script waits for in our runner: a number of frames, a fade, a sound, the starter
screen and so on. `src/script/state.h`, `enum class Until`.

**Save section N.** The game's own index for a part of the save that its code asks for by number (for example 7,
the Pokédex). Where each lies in block 0 is in [saves.md](re/saves.md), Block 0, or in the paragraph that uses it.

**Block 0, block 1.** The two halves of the save's contents: block 0 the player, the bag, the party and the flags,
block 1 the PC's boxes. [saves.md](re/saves.md), Halves and blocks.

**House state.** The harness state the test-bed runs start from: standing inside the rival's house, before the talk
(`.harness/work/field-house-jit.dst`, made by `make_house` in `tools/harness/field_timing.py`).

**The explainer.** The one session that reads the game's code, outside every checkout, and answers in plain prose
with addresses and a confidence of at most `likely`. [re/README.md](re/README.md), Asking the explainer.

**Field generator.** The game's random number generator used outside battle, at 0x021BFB14. [rng.md](re/rng.md).

**Capability.** A named area of work that one session takes before it works there, with `tools/claim.py`.
[capabilities.md](capabilities.md).

**Plane.** In the Distortion World, the surface the player walks on: 1 the normal map, 2 a region's floor, 3 and 4
its walls, 5 its ceiling. A step's direction means another axis on each plane ([distortion-world.md](re/distortion-world.md), Planes).

**Region.** In the Distortion World, a box of the shared space with its own 32 x 32 grid of permission words, which
the walk reads in place of the map ([distortion-world.md](re/distortion-world.md), The data files).

**Sequence.** In the Distortion World, a list of ops that a step trigger starts, each a list of step routines run a
frame at a time ([distortion-world.md](re/distortion-world.md), Step triggers and sequences).
