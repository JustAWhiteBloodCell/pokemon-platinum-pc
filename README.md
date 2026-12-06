# pokemon-platinum-pc

A from-scratch C++ engine that will run *Pokémon Platinum* on a PC from your own ROM: Vulkan or OpenGL, one screen,
keyboard, mouse or gamepad, and up to 10x speed with every frame drawn. Not an emulator: no DS code runs in it. It
comes without the game and downloads nothing.

## Status

**Started.** The reverse-engineering harness runs: DeSmuME headless at about 18x real time, with bulk memory traces,
watchpoints, save states, a fixed clock, and pictures only of the frames asked for. No engine code yet. Last updated 2026-12-06.

| | Part | Now |
|---|---|---|
| ✅ | Harness | Headless, deterministic within a CPU mode ([harness](docs/harness.md)) |
| 🟡 | ROM | Header read ([rom](docs/re/rom.md)) |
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

`python3 tools/check.py` runs the repository checks and tests. To run it on every commit:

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
