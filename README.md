# pokemon-platinum-pc

A C++ engine that runs *Pokémon Platinum* on a PC from your own ROM. Vulkan or OpenGL, one screen, keyboard or
gamepad, up to 10x speed with every frame drawn. Not an emulator, and it comes without the game.

## Status

You can start a new game or continue your save, walk the overworld, talk to people, choose a starter, fight wild and
trainer battles, catch Pokémon, shop, trade in the game, use field moves and save. The table says how far each part is.
Last updated 2027-01-01.

**Overall: 110 of 124 places in story order (89%) have no trainer, wild Pokémon or script command that play refuses**
(`pt_story`; [story](docs/re/battle.md#coverage)). This does not mean that 89% can be played through: an automatic
[story walk](docs/design/story-walk.md) has played the story without help from a new game to the Hall of Fame, on 5 of
5 seeds, through 63 of the 124; a lost battle is tried again after training. It was played in pieces: each of the five
stopped two to five times, the walk or its list was repaired, and it went on from there. In one run from a new game
with no repair 0 of 5 got there; all five stopped after 39 places, three by a fault of play, now mended, and two by one
of the walk's list. On all five a battle rule was replaced by a simpler one, most often for a move at a Pokémon behind
a substitute; play has all of those rules now.

**Known problems, being fixed.** Where something is not made yet, play drops it, says so and goes on.

- Where a battle rule is not measured yet, the battle goes on by a simpler one than the game's: a move may do only
  its damage, and a trainer may choose otherwise.
- 114 of the 146 kinds of held item do in a battle what they do in the game ([battle](docs/re/battle.md)). Those that do nothing yet are mostly
  one Pokémon's own items, the weather rocks, and a few such as the Amulet Coin and Smoke Ball. Knock Off, Bug Bite and Pluck only
  hit, and leave the item.
- A battle leaves a few lines unsaid, and only 279 of the 467 moves show their animation
  ([move pictures](docs/design/move-pictures.md)); the others only sound.
- A Ball Capsule's seals show in its editor, but do not burst when the ball opens.
- After the League, the Battle Factory ends when its first battle starts.
- Pokémon evolve after a battle, by a stone or by a Rare Candy, but not yet by a trade, which needs link play.

Most of the others were found by reading the code and wait for a test.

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
| 🟡 | Overworld | 23 of 23 [movement kinds](docs/re/movement-kinds.md) | Walking, running, the Bicycle, the rods, watering berries, ice with its snowballs, deep snow, push tiles, side walls, warps, doors with their walk out, lifts, step triggers and egg cycles with the game's timings; each place's own camera and weather, light by the time of day, moving water, lamps and screens, footprints, dust and splashes, the heal at a Pokémon Center, swarms, roaming Pokémon, the Poké Radar, the sign with its name, reflections and outlines ([view](docs/design/overworld-view.md), [play](docs/design/play.md), [bike](docs/re/field-movement.md), [ice](docs/re/ice-and-snow.md), [reflection](docs/design/field-moves.md)) |
| 🟡 | People and scripts | 688 of 720 commands; 3,493 of 4,079 scripts run to their end | Scripts and level scripts run as the game runs them; text waits for A or B; people walk and look round by themselves; trainers see the player, show the "!" and walk up, hidden ones pop out ([game-scripts](docs/re/game-scripts.md)) |
| 🟡 | Battles | 884 of 927 trainers | The trainers' side matches the game turn by turn, singles and multi; the player's choices have gaps; the way in, the opening, a next Pokémon and a thrown ball are drawn ([battle](docs/re/battle.md#coverage)) |
| 🟡 | Move animations | 279 of 467 moves | Tackle, Ember, Earthquake and others show their particles, paths, shakes, tilts and colours; five timed against the game; the rest only sound ([move pictures](docs/design/move-pictures.md)) |
| ✅ | Trades | 4 of 4 trades | In-game trades: pick, swap, save and the demo, its backdrops as the game draws them, with a lit ball ([trade](docs/design/trade.md)) |
| 🟡 | Menus | 23 of 23 screens scripts open | Field, list and choice menus; party with SWITCH and ITEM, bag, mart, save, naming and Town Map screens; berries, vitamins and PP items; scratch cards, the Spear Pillar scene, hatching, tutors, letters, Hall of Fame, Ball Capsules, credits ([field menus](docs/design/field-menus.md)) |
| 🟡 | Title and new game | 6 of 7 screens | Title, main menu, Rowan's talk, naming screens and a new game's save; talk text, figure fades and the ball's Pokémon and closing shrink timed ([intro](docs/design/intro.md)) |
| 🟡 | Saves | 38 of 38 sections | 30 read and written, each block from the copy the game loads; 8 that need link play or Wi-Fi kept as they are; play writes the journal, but adds nothing to TV yet ([saves](docs/re/saves.md)) |
| 🟡 | Sound | 27 of 27 kinds of sound | Music by place, time and story, trainers' own and victory music, the low HP alarm, cries, field and move sounds ([play audio](docs/design/play-audio.md)) |
| 🟡 | Field moves | 12 of 12 moves | Surf, Rock Climb, Waterfall, Strength, Cut and Rock Smash, every party screen move with its spins and fades, Fly by the town map ([field moves](docs/design/field-moves.md), [town map](docs/design/town-map.md)) |
| 🟡 | Pokédex | 6 of 6 pages | Lists, records and unlocks as the game's; all six pages drawn, in play too; no lower screen ([screen](docs/design/pokedex-screen.md)) |
| 🟡 | Contests | 4 of 5 parts played with the keys | Visual, Dance, Acting and the results score as the game's, on a screen of our own; the hall's script runs, practice too ([contest](docs/design/contest.md)) |
| 🟡 | Trainer card | 3 of 3 views | Front and back from the player entry, built from the save, turned with A; Down shows the badge case ([card](docs/design/trainer-card.md)) |
| ✅ | Options | 6 of 6 settings | The options screen as the game's, kept in the save; play uses every setting, timed as the game's ([options](docs/design/options.md)) |
| ✅ | Controls | 7 of 7 lower-screen parts | Keyboard, gamepad and mouse in battle, the field's screens, its prompts and the Pokétch's 23 apps; F1 or View rebinds ([controls](docs/design/controls.md), [Pokétch](docs/design/poketch.md)) |
| 🟡 | Time machine | 3 of 3 steps | F6 goes back up to two hours, out of a bug too; after a crash play offers its last minute; what led there is kept to play again ([time machine](docs/design/time-machine.md)) |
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
