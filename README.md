# pokemon-platinum-pc

A C++ engine that runs *Pokémon Platinum* on a PC from your own ROM. Vulkan or OpenGL, one screen, keyboard or
gamepad, up to 10x speed with every frame drawn. Not an emulator, and it comes without the game.

## Status

You can start a new game or continue your save, walk the overworld, talk to people, choose a starter, fight wild and
trainer battles, catch Pokémon, shop and save. In play, A starts Surf, Rock
Climb, Waterfall and Strength, and the party screen uses Fly (by the town map), Flash, Defog, Teleport, Dig and Sweet Scent. The Pokédex, the trainer card and the options open from the menu, drawn as the game's; the bag registers items for Y,
gives them to the party, uses medicine, repels and the Escape Rope, and throws them away. Last updated 2026-12-13.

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

| | Part | Now |
|---|---|---|
| ✅ | Overworld | Walking, running, the Bicycle, warps, doors with their walk out, lifts, step triggers and egg cycles with the game's timings; reflections and outlines ([view](docs/design/overworld-view.md), [play](docs/design/play.md), [bike](docs/re/field-movement.md), [reflection](docs/design/field-moves.md)) |
| 🟡 | People and scripts | 3,473 of 4,079 scripts run to their end; level scripts run as the game runs them; trainers see the player and walk up ([game-scripts](docs/re/game-scripts.md), [level scripts](docs/re/field-movement.md#level-scripts), [sight](docs/re/trainer-sight.md)) |
| 🟡 | Battles | 764 of 926 trainers use only played moves; 733 singles clear of unplayed abilities; singles with trainers' bag items, and multi battles with foes' replacements, match the game turn by turn ([battle](docs/re/battle.md)) |
| ✅ | Trades | In-game trades: pick, swap, save and the demo, its backdrops as the game draws them, with a lit ball ([trade](docs/design/trade.md)) |
| 🟡 | Menus | Field, list and choice menus; the party, bag, mart, save and naming screens; egg hatch, Hall of Fame and credits ([field menus](docs/design/field-menus.md)) |
| 🟡 | Title and new game | Title, main menu, Rowan's talk, naming screens and a new game's save; talk text, figure fades and the ball's Pokémon and closing shrink timed ([intro](docs/design/intro.md)) |
| 🟡 | Saves | Read and written as the game does, records, score and Fashion Case included ([saves](docs/re/saves.md)) |
| 🟡 | Sound | Music, sound effects and cries in the field, Rowan's talk, the starter choice and battles, moves' sounds included ([play audio](docs/design/play-audio.md)) |
| 🟡 | Field moves | Surf, Rock Climb, Waterfall, Strength, every party screen move with its spins and fades, Fly by the town map ([field moves](docs/design/field-moves.md), [town map](docs/design/town-map.md)) |
| 🟡 | Pokédex | What it lists and records, and its unlocks, as the game does; list, entry and area pages with pictures drawn as the game's, in play too ([screen](docs/design/pokedex-screen.md)) |
| 🟡 | Trainer card | Front and back from the player entry, built from the save, turned with A; Down shows the badge case ([card](docs/design/trainer-card.md)) |
| 🟡 | Options | The options screen as the game's, kept in the save; play uses the frame, the text speed, the sound, the battle style and scene ([options](docs/design/options.md)) |
| 🟡 | Controls | Keyboard and gamepad; F1 or the pad's View button opens a controls screen that rebinds by pressing ([controls](docs/design/controls.md)) |
| 🟡 | Release | A Flatpak bundle for Linux and the Steam Deck; it asks for your ROM on the first run ([release](docs/design/release.md)) |

## Play

The release bundle installs with `flatpak install --user` and asks for your ROM on the first run; on a Steam Deck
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
actions, select + start quits; on a Steam Deck it starts fullscreen. More options:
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
