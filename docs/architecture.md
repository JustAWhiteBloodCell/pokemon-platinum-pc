# Architecture

Status: the engine skeleton runs: build, window, both renderers and fixed-step pacing, with a test pattern standing in
for the simulation. The harness runs ([harness.md](harness.md)).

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
| `input` | Actions and their bindings; the step's input from the actions held ([controls.md](design/controls.md)) | `sim` types |
| `ui` | The PC interface that replaces the lower screen and the game's menus ([pc.md](design/pc.md)) | `formats` |
| `render` | Vulkan 1.3 or OpenGL 3.3, drawing a scene of triangles offscreen; Accurate and Enhanced | asset types, read-only `sim` state |
| `audio` | Sequenced music and sound effects, mixed and handed to SDL3 | `formats` |
| `platform` | SDL3 window, input events named as `input` controls, presenting the picture letterboxed, pacing | everything above |
| `apps` | Programs: the game, viewers, checkers | everything above |

## Tools

Each runs in the Flatpak SDK like `pt_play` in the README, with `--rom /path/to/your.nds`.

| Program | What it does |
|---|---|
| `pt_play` | The game ([play.md](design/play.md)) |
| `pt_view` | The test pattern; `--rules scripts/pattern` runs a Lua step that reloads on save ([scripting.md](design/scripting.md)) |
| `pt_zone` | One zone through the field camera: arrows walk, [ ] turn, O from above, N P next zone ([overworld-view.md](design/overworld-view.md)) |
| `pt_model` | One model: arrows turn, = - zoom, N P next model, T texture frame, Space plays the clip; `--model ARCHIVE:N` |
| `pt_menu`, `pt_title`, `pt_battle_view` | Menus, the title and the battle screen alone ([field-menus.md](design/field-menus.md), [title-screen.md](design/title-screen.md), [battle-view.md](design/battle-view.md)) |
| `pt_listen` | Sequences, played offline ([sound.md](re/sound.md)) |
| `pt_save_edit` | Prints a battery save, or writes an edited copy as the game would ([saves.md](re/saves.md)) |
| `pt_controls` | Rebinds the controls ([controls.md](design/controls.md)) |
| `pt_story` | What play refuses, place by place in the story's order ([story-order.md](re/story-order.md)) |
| `tools/bench.py` | Speed with every step drawn; `--play 3 --require 10 --rom ROM` is R1's check ([pc.md](design/pc.md)) |
| `tools/harness/run.sh` | Runs a harness script, for example `smoke.py ROM` ([harness.md](harness.md)) |

## Decisions

- **D1** SDL3, and Vulkan or OpenGL, only.
- **D2** Native engine, not an emulator: no DS code runs in it. The harness is the only place an emulator runs.
- **D3** The harness is DeSmuME's library, patched, driven in-process from Python ([harness.md](harness.md)). melonDS
  is the second opinion for disputes.
- **D4** The ROM is `CPUE` rev 0 (Platinum, US). Others are refused by name until checked.
- **D5** Build and test in the Flatpak SDK 26.08 (SDL3, Vulkan headers, glslc), through `tools/check.py`.
  One check builds at a time on the machine (a lock in the common git directory); the others wait.
- **D6** C++23, for `std::expected`. Errors are returned, not thrown.
- **D7** The engine's fixed step is one DS frame. The game's clock (RTC) is an input to the simulation, never the host clock read inside it.
- **D8** One screen by default; screen layout is a render setting ([pc.md](design/pc.md) R2).
- **D9** Our save states are our own format. Battery saves are read and written in the game's format, so a player can
  move a save between the engine and real hardware once that format is confirmed.
- **D10** Experiment: rules that are still being worked out are Lua functions over the C++ state, reloaded live and
  paired with engine save states; scenario tests run on the engine and the harness alike ([scripting.md](design/scripting.md)).
- **D11** One renderer interface, `render::Renderer`, draws a scene (triangles in batches, for the main screen and the
  other) into its own image of 256x192 times a scale: Vulkan 1.3 with dynamic rendering, or OpenGL 3.3 core. Only
  `platform` shows that image, letterboxed to the window. `PT_RENDERER` (auto, vulkan, opengl) picks; automatic takes
  a graphics card, Vulkan first. Accurate is scale 1 and nearest filtering; Enhanced is scale 4 and linear. The layout
  setting holds one screen, or both with the main one above, each its full size.
- **D12** Pacing is the host's job (`platform::Pacer`): host time becomes due steps at speed times the DS's rate. Every
  due step runs and is drawn (`Renderer::draw` does not wait; Vulkan keeps three in flight), and the window shows the
  last at the display's rate. After a stall at most four pictures' worth of steps run; the rest are dropped and counted.
- **D13** Tests draw on software drivers (lavapipe, llvmpipe) in the SDK, under the address and undefined-behaviour
  sanitizers, so `tools/check.py` needs no graphics card. It also refuses includes against the module order and
  sources of the simulation that read a clock or iterate unordered containers.
- **D14** Until the simulation runs, a moving test pattern of our own (`src/apps/pattern.h`) stands in for it, so that
  pacing and drawing can be seen (`pt_view`) and measured (`tools/bench.py`). It has the shape D10 asks of the
  simulation: one state value, `step(state, input)` returning the next, and whole-state save and load (versioned,
  checksummed, refused whole when wrong). Drawing only reads the state. `pt_view` saves it on F5 and loads it on F9,
  reloading the Lua rules first when it runs them.
- **D15** Rules in Lua run through `lua::Rules` (`src/lua`): a sandbox without files, clocks, randomness or `pairs`,
  frozen globals, and the state and input as named integer fields with ranges, written back only when the step ends
  without an error. It builds against Lua 5.4 or LuaJIT from pinned, hash-checked sources (`cmake/sources.cmake`,
  fetched on the host by `tools/fetch.py`). Results and the language choice: [scripting.md](design/scripting.md).
- **D16** The player's folders come from the environment (`user`): XDG_CACHE_HOME, XDG_DATA_HOME and XDG_CONFIG_HOME,
  or their places in HOME, each with `pokemon-platinum-pc` below it; only an absolute path counts. Cache is what can be
  made again, data what the player made (battery saves, engine save states), config what the player chose. With no
  answer there is no folder: a program runs without it rather than guess one.
- **D17** A cache entry is one file (`cache::Store`), under a folder per converter and named by the SHA-256 of its key
  (source hash, converter name and version, options, each length-prefixed). It holds a SHA-256 of the rest, the
  converter's version, the whole key and the data. It is written beside its place and renamed into it. Anything that
  does not check out, another key's entry included, is a miss and is made again; losing the cache, or being unable to
  write it, costs time only. The source hash is the SHA-256 of the bytes an asset was made from, so equal files share
  an entry; parsing is part of a converter, so a change in `formats` that changes its output raises the version.
  `prune` deletes only regular files that begin as the store's do, and only in the folders of the converters it is
  given: entries of other versions, and partial writes over an hour old.
- **D18** A model converts (`convert::toMesh`) to a mesh in its rest pose: float vertices, each tied to the node whose
  matrix placed it, with batches by material and the nodes' parent links. A clip poses it by recomputing the node
  matrices for a frame (`convert::pose`), so a mesh is cached once and animations are not baked. Textures decode to
  RGBA (`convert::toImage`), with mirrored repeat unfolded into the image. Both go through the cache (D17).
  What the DS's 3D engine does on top, lighting and billboards among it, is not in the mesh yet (open-items O21).
- **D19** A zone is drawn as one still scene (`assets::loadZone`): every block and building posed at rest and moved
  into world space once, then merged into a few batches by texture. Only the camera changes from step to step, so a
  step costs one draw of a vertex list that is already made. `assets` knows nothing of the renderer; `apps` turns
  the scene into the renderer's types (`src/apps/pt_zone_draw.*`), for the viewer and the benchmark alike.
- **D20** The field (`sim::Field`, `src/sim/field.*`): the player's state is one value, saved and loaded whole; its
  step is the Lua rules of `scripts/field/` over that value, asking a `sim::FieldWorld` (read from the ROM once and
  kept) for permissions, heights, zones and warps through host functions. Drawing reads `sim::position`.
- **D21** Controls are actions bound to keys, mouse buttons and gamepad controls, in a text file in the
  configuration folder (`src/input/`, [controls.md](design/controls.md)). `platform` names each press as an
  `input::Control`; `input` knows no SDL, and the simulation sees only its own input type, made from the actions held.
- **D22** The game as played (`src/apps/play.*`, [play.md](design/play.md)) is two objects: `apps::Game` owns the field's
  world, rules and state; `apps::PlayDrawing` turns a state into a scene for one renderer and loads the cells near the
  player and the zone's people as they change, making scenes ahead on one worker thread and installing them on the
  main thread. The drawing reads the state and the people and nothing flows back, so render settings and how long a
  load takes cannot change the game. `pt_play` and R1's benchmark (`pt_play --bench`) share both.
