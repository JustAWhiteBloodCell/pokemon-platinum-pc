# Architecture

Status: design only. The harness runs ([harness.md](harness.md)); no engine code yet.

    rom (.nds) -> fs -> formats -> convert + cache -> assets
                                                        |
    platform (SDL3) -> input map -> simulation (state) -> render (Vulkan or OpenGL), audio, ui

| Module | Job | May depend on |
|---|---|---|
| `rom` | Read the cartridge image: header, file name and allocation tables, ARM9 overlays, banner | nothing |
| `fs` | The ROM's files as one tree, and the game's archives inside it | `rom` |
| `formats` | Parse game formats into plain structs: archives, 2D graphics, models, textures, animations, maps, events, scripts, text, sound | `fs` |
| `user` | Where a system keeps caches, settings and saves | nothing |
| `cache` | Keys, storage, invalidation | `user` |
| `convert` | Turn parsed data into engine assets | `formats`, `cache` |
| `assets` | Load what a scene needs | `convert`, `formats`, `cache` |
| `script` | Run the game's event scripts: flow, variables, waits | `formats` |
| `sim` | Fixed-step game state: overworld, battles, RNG, save and load | `formats`, `script` |
| `lua` | Rules in Lua, reloaded live, in a deterministic sandbox; scenario tests ([scripting.md](design/scripting.md)) | `sim` |
| `ui` | The PC interface that replaces the lower screen and the game's menus ([pc.md](design/pc.md)) | `formats` |
| `render` | Vulkan 1.3 or OpenGL 3.3; Accurate and Enhanced | asset types, read-only `sim` state |
| `audio` | Sequenced music and sound effects, mixed and handed to SDL3 | `formats` |
| `platform` | SDL3 window, input, pacing | everything above |
| `apps` | Programs: the game, viewers, checkers | everything above |

## Decisions

- **D1** SDL3, and Vulkan or OpenGL, only.
- **D2** Native engine, not an emulator: no DS code runs in it. The harness is the only place an emulator runs.
- **D3** The harness is DeSmuME's library, patched, driven in-process from Python ([harness.md](harness.md)). melonDS
  is the second opinion for disputes.
- **D4** The ROM is `CPUE` rev 0 (Platinum, US). Others are refused by name until checked.
- **D5** Build and test in the Flatpak SDK 26.08 (SDL3, Vulkan headers, glslc), through `tools/check.py`.
- **D6** C++23, for `std::expected`. Errors are returned, not thrown.
- **D7** The engine's fixed step is one DS frame. The game's clock (RTC) is an input to the simulation, never the host clock read inside it.
- **D8** One screen by default; screen layout is a render setting ([pc.md](design/pc.md) R2).
- **D10** Experiment: rules that are still being worked out are Lua functions over the C++ state, reloaded live and
  paired with engine save states; scenario tests run on the engine and the harness alike ([scripting.md](design/scripting.md)).
- **D9** Our save states are our own format. Battery saves are read and written in the game's format, so a player can
  move a save between the engine and real hardware once that format is confirmed.
