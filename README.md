# pokemon-platinum-pc

A from-scratch C++ engine that will run *Pokémon Platinum* on a PC from your own ROM: Vulkan or OpenGL, one screen,
keyboard, mouse or gamepad, and up to 10x speed with every frame drawn. Not an emulator: no DS code runs in it. It
comes without the game and downloads nothing.

## Status

**The overworld plays, and wild battles play from start to end.** `pt_play` walks the player around your ROM's
overworld with the game's timings, people where the game puts them, and talking: their scripts run and the message
box pages as in the game. It continues from your battery save and runs at up to 10x with every step drawn (Vulkan does
about 30-40x on the reference VM). Battles and wild encounters run in the engine and match the game turn by turn in
tests, and a step into tall grass starts a wild battle in play, with HP and PP written back to the party. The battle's background, platforms, both Pokémon, HP boxes and message box are drawn from the ROM; a trainer's script starts a single trainer battle in play, with the trainer's Pokémon built as the game builds them. In play the battle is shown on the one screen: its lines and HP drains at the game's pace, and a command menu on the keyboard or pad to fight with the four moves, switch to another Pokémon of the party, or run, with the game's escape rule; when the Pokémon out faints, the next one is chosen from the same list. HP bars drain fast by default, in a quarter of a second whatever the hit; F4 switches to the game's slow drain (pc.md R5). A win gives experience and level-ups by the game's formulas, and the battle screen shows them on the EXP bar; a beaten trainer pays its prize money, a loss costs money as the game takes it and wakes the player at the last Pokémon Center, healed there by the nurse's script, or at home (not yet healed). The YES/NO menu, signboards, the field menu on X, the party screen (names, levels, HP, balls and moving icons) and scripts' screen fades to black or white are drawn as the game draws them, in play and by `pt_menu`; BAG opens the bag's screen, its pockets and items drawn as the game draws them; SAVE runs the game's own save script, with its info window drawn as the game draws it, and writes the battery save play started from; the field menu's other entries do not work yet. When the scripts on Route 201 open the starter screen, the case opens and the three balls, the hand, the question and its YES/NO are drawn as the game draws them, and the ball picked goes to the scripts. A mart clerk's script opens the mart's screen, drawn as the game draws it: buy from the list with the quantity box and YES/NO, or sell from the bag, with the money and the bag changed as the game changes them. In play the zone's music, battle music and the game's sound effects play. The save's bag is read, pocket by pocket with its counts, and shown on the bag's screen; only balls can be used, in battle. In a wild battle, Bag opens the same screen and a ball thrown from it plays the game's lines, sounds and shakes, by the game's catch rule, and a caught Pokémon joins the party, or a PC box when the party is full (the ball is not drawn yet); other items, the party screen outside battle and the battle's own place are under way. Last updated 2026-12-07.

Pictures of our engine (not an emulator) drawing your ROM:

| | |
|---|---|
| <img src="docs/screenshots/city-enhanced.png" width="420"> | <img src="docs/screenshots/city-accurate.png" width="420"> |
| A city, Enhanced: drawn at four times the DS's size | The same, Accurate: the DS's own picture (here doubled) |
| <img src="docs/screenshots/talking.png" width="420"> | <img src="docs/screenshots/route.png" width="420"> |
| Talking: the person's script runs, in the game's message box and font | A route, with the girl as the player |
| <img src="docs/screenshots/pokemon-center.png" width="420"> | <img src="docs/screenshots/title.png" width="420"> |
| Inside a building, its people placed as the game places them | The title's top screen, drawn by `pt_title` as the game draws it |
| <img src="docs/screenshots/bag.png" width="420"> | <img src="docs/screenshots/battle.png" width="420"> |
| The bag's screen, as BAG on X opens it in play (`pt_menu --bag 0,2,4 --items 12`), its pockets, items and words read from the ROM | The battle screen of `pt_play`, its command menu on the one screen (`pt_battle_view --screen commands`) |

| | Part | Now |
|---|---|---|
| ✅ | Harness | DeSmuME headless, deterministic within a CPU mode; memory changes prove claims; RNG pinned ([harness](docs/harness.md)) |
| ✅ | ROM and formats | File system, archives, text, models, textures, 2D graphics, maps, events, scripts, sound, items, moves, species, trainers ([re](docs/re/README.md)) |
| ✅ | Overworld | Zones drawn through the field camera, loaded ahead; walk, run, turn, bump and warps with the game's timings; doors that scripts open swing open and shut ([play](docs/design/play.md)) |
| 🟡 | People and talking | Placed and drawn as the game does; talking runs their scripts, with the game's message box, frame, font and names. Signs can be read, with their board drawn as the game draws it, but with no slide (O46) |
| 🟡 | Scripts | 3,141 of 4,079 scripts run to their end, and they wait for sounds, jingles and cries as long as the game does; trainers' scripts ask for their battle and show their lines; their screen fades show in play ([game-scripts](docs/re/game-scripts.md)) |
| 🟡 | Saves | Your battery save is read (position, flags, variables, party, names, money, badges, the bag, the PC boxes) and written as the game writes it, and the game loads what is written; play can write its state into the save it started from, catches included, and the game loads it; no menu entry yet ([saves](docs/re/saves.md)) |
| 🟡 | Battles | Single battles and the enemy's choices match the game over 611 turns in 134 runs, speed ties, running away, switching, throwing Poké, Great, Ultra and Master Balls (64 throws, 29 caught), healing with Potions to Full Restores (78 uses), the trainer's test to switch out, its switch out and its pick of the next Pokémon (6 runs with three left, 16 picks of 16) included; experience and level-ups the same as the game's in 11 of 11 wins; the money a loss costs the same in 6 of 6; trainers' Pokémon built the same as the game's for 100 of 102 trainers; a Pokémon a script gives built the same as the game's in 4 of 4 runs, not yet in play; a double battle's turn (both enemies' choices, the speed sorts, Tackle, Growl and Leer, experience and level-ups as foes fall) the same as the game's in 83 of 83 recorded turns, not yet in play; background, platforms, sprites, HP boxes and message box drawn; grass and trainers' scripts start one in play, shown there with its lines, HP drains (fast or the game's, R5), experience and a menu to fight, switch or run, with the next Pokémon chosen after a faint; Bag in the menu throws a ball, with the game's lines, sounds and shakes, and a caught Pokémon joins the party, or a PC box when the party is full; the ball itself is not drawn yet ([battle](docs/re/battle.md), [trainers](docs/re/trainers.md), [battle view](docs/design/battle-view.md)) |
| 🟡 | Encounters | The grass rule matches 600 of the game's trials; 24 of 24 recorded walks into grass reach the same battle and first turn in play. The field's other draws and the battle seed are the game's only when pinned (O39, O43) ([encounters](docs/re/encounters.md)) |
| 🟡 | Sound | Sequences play offline (`pt_listen`); in play, the zone's music, battle music and victories, jingles that hold the music, and the sounds of menus, bumps and scripts, at 1x whatever the speed; no cries yet ([play audio](docs/design/play-audio.md)) |
| 🟡 | Menus | The YES/NO menu, signboards, the field menu, the party screen, the bag's screen and the mart's screen drawn as the game draws them, in play and by `pt_menu`; the bag's pockets, cursor and sounds as the game's; in battle the same screen throws balls; no other item can be used; marts buy and sell in play; SAVE writes the battery save through the game's save script, its window drawn as the game's; the starter screen on Route 201 (the case, the balls, the hand, the question and YES/NO) runs at the game's pace and gives the pick to the scripts ([field menus](docs/design/field-menus.md), [bag](docs/design/pocket-screen.md), [mart](docs/design/shop-screen.md), [starter screen](docs/design/starter-screen.md)) |
| 🟡 | Title and new game | The title's top screen and the main menu's CONTINUE and NEW GAME drawn as the game draws them, PRESS START blinking and the cursor's frame pulsing at the game's pace (`pt_title`); a new game's save built from the ROM, its random parts included, the same as the game's byte for byte in two runs, and `pt_play` opens on the title and the main menu: CONTINUE starts from the save, NEW GAME starts a new game in the bedroom, named on the command line; no intro, fades or sounds, and no bottom screen, music or Wi-Fi rows ([title screen](docs/design/title-screen.md)) |
| ❌ | Not started | Menus behind the field menu's other entries (Pokédex, trainer card, options), the intro (the professor and naming), surfing and other field moves |

## Develop

Linux with [Flatpak](https://flatpak.org):

```bash
flatpak install flathub org.freedesktop.Sdk//26.08
```

```bash
tools/harness/bootstrap.sh
```

```bash
tools/harness/run.sh tools/harness/smoke.py /path/to/your.nds
```

The engine's test pattern in a window, then its speed with every step drawn (`--software` without a graphics card):

```bash
python3 tools/bench.py
```

```bash
flatpak run --filesystem=$PWD --device=dri --socket=wayland --socket=fallback-x11 --share=ipc --command=build/bench/pt_view_lua54 org.freedesktop.Sdk//26.08
```

In `pt_view`, arrows, WASD or a gamepad move, [ and ] lower and raise the speed (1x to 10x), F2 shows one screen or
both, F3 switches Accurate and Enhanced, F4 (in `pt_play`) switches the HP drain, F5 saves the state and F9 loads it. `pt_controls` rebinds them
(docs/design/controls.md). With `--rules scripts/pattern` the step is the Lua one there: edit and save a file
and the rules reload, with the saved state loaded (docs/design/scripting.md).

One model of your ROM at a time, textured and posed by a clip, with `pt_model` (arrows turn it, = and - zoom, N and P
step through the archive, T switches the texture set's frame, Space plays the clip):

```bash
flatpak run --filesystem=$PWD --filesystem=/path/to/your.nds:ro --device=dri --socket=wayland --socket=fallback-x11 --share=ipc --command=build/check-sdk/pt_model org.freedesktop.Sdk//26.08 --rom /path/to/your.nds --model fielddata/build_model/build_model.narc:5
```

A zone of your ROM, with its buildings and textures, through the field camera (arrows walk, [ and ] turn, O from above,
N and P the next and previous zone):

```bash
flatpak run --filesystem=$PWD --filesystem=/path/to/your.nds:ro --device=dri --socket=wayland --socket=fallback-x11 --share=ipc --command=build/bench/pt_zone org.freedesktop.Sdk//26.08 --rom /path/to/your.nds --zone 3
```

Play: walk the player around your ROM's overworld and talk to people (docs/design/play.md). Your controls as in
`pt_view`, Confirm talks; warps change zones. It opens on the title; A opens the main menu. `--save FILE` is your
battery save (the 512 KB chip image, or a DeSmuME `.dsv`; add `--filesystem=FILE` to the command), which CONTINUE
starts from and SAVE writes. NEW GAME, or `--new-game` without the title, starts a new game in the bedroom: give the
player's name with `--name NAME` (capitals A-Z), and `--rival NAME` and `--girl` if you like, as the game's intro is
not drawn yet. With no save file, A on the title starts the new game at once, as in the game. `--zone N` and
`--at X,Z` skip the title and choose where to start:

```bash
flatpak run --filesystem=$PWD --filesystem=/path/to/your.nds:ro --device=dri --socket=wayland --socket=fallback-x11 --share=ipc --command=build/bench/pt_play org.freedesktop.Sdk//26.08 --rom /path/to/your.nds
```

Edit a copy of your battery save and write it as the game would: the other half, with new checksums
(`build/check-sdk/pt_save_edit SAVE --out OUT --money 5000 --place ZONE,X,Y ...`, options in src/apps/pt_save_edit.cpp).
Without `--out` it prints the save's fields.

R1's benchmark, 10x with `pt_play` stepping and drawing every step (`tools/check.py` runs it too when PT_ROM names your
ROM):

```bash
python3 tools/bench.py --play 3 --require 10 --rom /path/to/your.nds
```

`python3 tools/check.py` runs the repository checks, and builds and tests in the SDK. Tell it where your ROM is, once,
so that it runs the tests that read it (`PT_ROM` does the same for one run):

```bash
git config pt.rom /path/to/your.nds
```

To run it on every commit:

```bash
git config core.hooksPath .githooks
```

| | |
|---|---|
| [CLAUDE.md](CLAUDE.md) | Rules for code and reverse engineering |
| [docs/architecture.md](docs/architecture.md) | Modules and decisions |
| [docs/design/pc.md](docs/design/pc.md) | What changes for the PC: speed, one screen, controls, renderers |
| [docs/harness.md](docs/harness.md) | The emulator harness |
| [docs/re/](docs/re/README.md) | The game's formats and behaviour, with evidence |
| [docs/capabilities.md](docs/capabilities.md) | Who works on what |

No game content, disassembly or decompiler output in the repository, and no DeSmuME code in the engine. The game's
code is read only by one isolated session that explains behaviour in prose; every claim rests on a harness run ([CLAUDE.md](CLAUDE.md)).
Much of the code was written with an AI assistant, Claude.

## License

Copyright (C) 2026 the pokemon-platinum-pc contributors. GPL-3.0-or-later, see [LICENSE](LICENSE). The patches in
`tools/harness/patches/` change DeSmuME and are under its license, GPL-2.0-or-later.

The license covers this engine. It gives no rights to the game. Pokémon is a trademark of its owners; this project is
not affiliated with or endorsed by Nintendo, Game Freak or The Pokémon Company.
