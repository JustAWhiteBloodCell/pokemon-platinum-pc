# Backlog

The manager session hands these out. Order is rough priority; "after" says what each waits on. A worker that runs dry
says so, and gets the next one it can start.

| # | Work | Capability | After |
|---|---|---|---|
| B1 | Lua spike: Lua 5.4 against LuaJIT, sandbox, reload with engine state load, criteria in [scripting.md](design/scripting.md) | scripting | engine skeleton |
| B2 | Scenario runner on the harness: run a scenario's inputs, clock and RNG pin through `nds.py`, check fields by address | scripting, harness | B1, RNG located |
| B3 | Text: the message archives' layout and character encoding, a checker over every message, a dump tool to `.harness/` | text | ROM files map |
| B4 | 2D graphics: tiles, palettes, screens, cells and their animations; checkers; a viewer in the engine | graphics-2d | ROM files map, renderer |
| B5 | 3D models, textures and animations of the overworld; checkers; drawn in the engine | models | ROM files map, renderer |
| B6 | Maps: the world's grid of map blocks, each block's terrain, heights, collision, buildings | maps | ROM files map |
| B7 | Encounter tables per area, and the species data they point at (static); joins G4 in [rng.md](re/rng.md) | encounters | ROM files map |
| B8 | Event data and the game's script format: commands, flow, variables, flags | events | ROM files map |
| B9 | Sound: sequence and bank formats, playback in `audio` | sound | ROM files map |
| B10 | Battery save format: layout, checksums, read and write; harness proof by editing a save | saves | harness states |
| B11 | melonDS as a second opinion (O2): built pinned, a minimal driver, one comparison | harness | — |
| B12 | Controls: actions, bindings, keyboard, mouse, gamepad; the PC interface that replaces the lower screen ([pc.md](design/pc.md) R2, R3) | controls | engine skeleton |
| B13 | `user` and `cache` modules: where settings, saves and converted assets live | cache | engine skeleton |
| B14 | Battles in the harness: the battle state's layout, where the enemy's choice is made and how to force it (move, target, switch, item), and a `force_enemy()` in `nds.py`; then the AI's choices as distributions | battle, harness | harness states |
| B15 | The Battle Frontier, post-game: the script side (477's 58 sub-functions on the Tower's work block, 474, 478, 716, 722, 729; 27 entries of the pass stop there), the Tower's battles and their opponents (with B14's battle work), and the Frontier's screens (708); a plan in `docs/design/` and its own capability first. Survey: the explainer's cmds-477-527-567-727.txt, survey-refused-2.txt and sweep-05/06.txt. Scope (the user's decision, 2026-12-12): after the main story; the five facilities (Tower, Factory, Arcade, Castle, Hall) played alone ship with the game; link, Wi-Fi and multi modes are out of scope | frontier (new) | a plan; battles in play |
| B16 | Link play between players over the local wireless: trades and battles in the Union Room and the Colosseum first, then the Frontier's partner modes and the Underground. Needs an overview of what the players send, and a harness that links two games (DeSmuME may not; melonDS says it does, not tried). The Nintendo Wi-Fi Connection stays out | link-play | the script commands; the two-game harness |
