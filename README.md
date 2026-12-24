# pokemon-platinum-pc

A C++ engine that runs *Pokémon Platinum* on a PC from your own ROM. Vulkan or OpenGL, one screen, keyboard or
gamepad, up to 10x speed with every frame drawn. Not an emulator, and it comes without the game.

## Status

You can start a new game or continue your save, walk the overworld, talk to people, choose a starter, fight wild and
trainer battles, catch Pokémon, shop and save. In play, A starts Surf, Rock
Climb, Waterfall and Strength, and the party screen uses Fly (by the town map), Flash, Defog, Teleport, Dig and Sweet Scent. The Pokédex, the trainer card and the options open from the menu, drawn as the game's; the bag registers items for Y,
gives them to the party, uses medicine, repels, the Escape Rope, TMs and HMs, and throws them away. Move tutors teach on the game's screen, a contest plays with the keys, and
the PC's boxes take, give back, move and compare Pokémon, move their held items and jump between boxes on a first screen of our own. At the Battle Frontier the scenes draw their rooms and print their text, and the Battle Tower's single battles are fought. Last
updated 2026-12-23.

**Overall: 108 of 124 places in story order (87%) have nothing that play refuses** (trainers, their AI, wild Pokémon and
the commands of their zones' script files, counted by `pt_story`; [story](docs/re/battle.md#coverage)). A scripted walk from a new game has played
24 of them through, to Roark's badge, the double battle beside Dawn in Jubilife, Rock Smash through Ravaged Path, Mars in Valley Windworks and Eterna Forest beside Cheryl, to Eterna City.

| | |
|---|---|
| <img src="docs/screenshots/city-enhanced.png" width="420"> | <img src="docs/screenshots/city-accurate.png" width="420"> |
| Enhanced: four times the DS's size | Accurate: the DS's own picture |
| <img src="docs/screenshots/talking.png" width="420"> | <img src="docs/screenshots/route.png" width="420"> |
| Talking | A route |
| <img src="docs/screenshots/pokemon-center.png" width="420"> | <img src="docs/screenshots/title.png" width="420"> |
| A Pokémon Center | The title |
| <img src="docs/screenshots/bag.png" width="420"> | <img src="docs/screenshots/battle.png" width="420"> |
| The bag | A battle |

| | Part | Progress | Now |
|---|---|---|---|
| 🟡 | Overworld | 20 of 22 [movement kinds](docs/re/movement-kinds.md) | Walking, running, the Bicycle, ice with its snowballs, deep snow, side walls, warps, doors with their walk out, lifts, step triggers and egg cycles with the game's timings; reflections and outlines ([view](docs/design/overworld-view.md), [play](docs/design/play.md), [bike](docs/re/field-movement.md), [ice](docs/re/ice-and-snow.md), [reflection](docs/design/field-moves.md)) |
| 🟡 | People and scripts | 629 of 720 commands; 3,486 of 4,079 scripts run to their end | Scripts and level scripts run as the game runs them; trainers see the player, show the "!" and walk up, hidden ones pop out ([game-scripts](docs/re/game-scripts.md)) |
| 🟡 | Battles | 866 of 927 trainers | Trainer battles, singles and multi, match the game turn by turn; what is played is counted in [battle](docs/re/battle.md#coverage) |
| ✅ | Trades | 4 of 4 trades | In-game trades: pick, swap, save and the demo, its backdrops as the game draws them, with a lit ball ([trade](docs/design/trade.md)) |
| 🟡 | Menus | 15 of 19 screens scripts open | Field, list and choice menus; party, bag, mart, save, naming and Town Map screens; hatching, tutors, Hall of Fame, credits ([field menus](docs/design/field-menus.md)) |
| 🟡 | Title and new game | 6 of 7 screens | Title, main menu, Rowan's talk, naming screens and a new game's save; talk text, figure fades and the ball's Pokémon and closing shrink timed ([intro](docs/design/intro.md)) |
| 🟡 | Saves | 38 of 38 sections | 30 read and written, each block from the copy the game loads; 8 that need link play or Wi-Fi kept as they are; play adds nothing to the journal or TV yet ([saves](docs/re/saves.md)) |
| 🟡 | Sound | 25 of 27 kinds of sound | Music by day and night, surfing, sound effects and cries in the field, Rowan's talk, the starter choice and battles, moves' sounds included ([play audio](docs/design/play-audio.md)) |
| 🟡 | Field moves | 12 of 12 moves | Surf, Rock Climb, Waterfall, Strength, Cut and Rock Smash, every party screen move with its spins and fades, Fly by the town map ([field moves](docs/design/field-moves.md), [town map](docs/design/town-map.md)) |
| 🟡 | Pokédex | 6 of 6 pages | Lists, records and unlocks as the game's; all six pages drawn, in play too; no lower screen ([screen](docs/design/pokedex-screen.md)) |
| 🟡 | Contests | 4 of 5 parts played with the keys | Visual, Dance, Acting and the results score as the game's, on a first screen of our own; no dressing yet ([contest](docs/design/contest.md)) |
| 🟡 | Trainer card | 3 of 3 views | Front and back from the player entry, built from the save, turned with A; Down shows the badge case ([card](docs/design/trainer-card.md)) |
| ✅ | Options | 6 of 6 settings | The options screen as the game's, kept in the save; play uses every setting, timed as the game's ([options](docs/design/options.md)) |
| ✅ | Controls | 7 of 7 lower-screen parts | Keyboard, gamepad and mouse in battle, the field's screens, its prompts and the Pokétch's 23 apps; F1 or View rebinds ([controls](docs/design/controls.md), [Pokétch](docs/design/poketch.md)) |
| 🟡 | Release | 6 of 11 checks | A Flatpak bundle for Linux and the Steam Deck; it finds your ROM, or asks for it once ([release](docs/design/release.md)) |

## Play

The release bundle installs with `flatpak install --user`, finds your ROM in the usual folders or asks for it once; on a Steam Deck
add it to Steam as a non-Steam game ([release](docs/design/release.md)). To run a build of your own, Linux with
[Flatpak](https://flatpak.org):

```bash
flatpak install flathub org.freedesktop.Sdk//26.08
```

```bash
flatpak run --filesystem=$PWD --filesystem=/path/to/your.nds:ro --device=all --socket=wayland --socket=fallback-x11 --share=ipc --command=build/bench/pt_play org.freedesktop.Sdk//26.08 --rom /path/to/your.nds
```

Add `--save FILE` to continue from your battery save. Keys: arrows or WASD move,
[ and ] change the speed, M (or F3) switches Accurate and Enhanced, H (or F4) the HP drain speed, F11 fullscreen.
A gamepad plays it all (`--device=all` lets the sandbox see it): select held with a button does the engine's
actions, select + start quits; X opens the menu, B held runs, the shoulders are the DS's L and R and the triggers
change the speed, as on a Steam Deck, where it starts fullscreen. More options:
[play](docs/design/play.md), [controls](docs/design/controls.md).

## Develop

```bash
git config pt.rom /path/to/your.nds
```

```bash
git config core.hooksPath .githooks
```

```bash
python3 tools/check.py
```

`tools/check.py` builds, tests and runs the 10x speed check. The harness is set up by `tools/harness/bootstrap.sh`.

| | |
|---|---|
| [AGENTS.md](AGENTS.md) | Rules for code and reverse engineering |
| [docs/architecture.md](docs/architecture.md) | Modules and tools |
| [docs/design/pc.md](docs/design/pc.md) | What changes for the PC |
| [docs/harness.md](docs/harness.md) | The emulator harness |
| [docs/re/](docs/re/README.md) | The game's formats and behaviour, with evidence |
| [docs/re/story-order.md](docs/re/story-order.md) | What play refuses, place by place in the story (`pt_story`) |

The repository holds no game content, disassembly or decompiler output, and the engine holds no DeSmuME code. Much
of the code was written with Claude, an AI assistant.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). The patches in `tools/harness/patches/` are under DeSmuME's license,
GPL-2.0-or-later. This gives no rights to the game. Pokémon is a trademark of its owners; this project is not
affiliated with Nintendo, Game Freak or The Pokémon Company.
