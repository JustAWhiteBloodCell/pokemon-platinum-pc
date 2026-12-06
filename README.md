# pokemon-platinum-pc

A from-scratch C++ engine that will run *Pokémon Platinum* on a PC from your own ROM: Vulkan or OpenGL, one screen,
keyboard, mouse or gamepad, and up to 10x speed with every frame drawn. Not an emulator: no DS code runs in it. It
comes without the game and downloads nothing.

## Status

**Started.** The reverse-engineering harness runs: DeSmuME headless at about 18x real time, with bulk memory traces,
watchpoints, save states, a fixed clock, and pictures only of the frames asked for. The engine's skeleton runs: a window,
Vulkan and OpenGL, and pacing at 1x to 10x with every step drawn, showing a test pattern; no game yet. Last updated 2026-12-06.

| | Part | Now |
|---|---|---|
| ✅ | Harness | Headless, deterministic within a CPU mode ([harness](docs/harness.md)) |
| 🟡 | ROM | Header read ([rom](docs/re/rom.md)) |
| 🟡 | Engine | Window, renderers, pacing; draws a zone of the overworld from your ROM, with no characters or game rules yet ([architecture](docs/architecture.md), [overworld](docs/design/overworld-view.md)) |
| ❌ | Everything else | Not started |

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
both, F3 switches Accurate and Enhanced, F5 saves the state and F9 loads it. `pt_controls` rebinds them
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

Play: walk the player around your ROM's overworld (docs/design/play.md). Your controls as in `pt_view`; warps change
zones; `--zone N` and `--at X,Z` choose where to start:

```bash
flatpak run --filesystem=$PWD --filesystem=/path/to/your.nds:ro --device=dri --socket=wayland --socket=fallback-x11 --share=ipc --command=build/bench/pt_play org.freedesktop.Sdk//26.08 --rom /path/to/your.nds
```

R1's benchmark, 10x with `pt_play` stepping and drawing every step (`tools/check.py` runs it too when PT_ROM names your
ROM):

```bash
python3 tools/bench.py --play 3 --require 10 --rom /path/to/your.nds
```

`python3 tools/check.py` runs the repository checks, and builds and tests in the SDK. To run it on every commit:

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

No game content, disassembly or decompiler output in the repository, and no DeSmuME code in the engine.
Much of the code was written with an AI assistant, Claude.

## License

Copyright (C) 2026 the pokemon-platinum-pc contributors. GPL-3.0-or-later, see [LICENSE](LICENSE). The patches in
`tools/harness/patches/` change DeSmuME and are under its license, GPL-2.0-or-later.

The license covers this engine. It gives no rights to the game. Pokémon is a trademark of its owners; this project is
not affiliated with or endorsed by Nintendo, Game Freak or The Pokémon Company.
