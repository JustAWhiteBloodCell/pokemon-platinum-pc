# Harness

DeSmuME's library build (`libdesmume`), at a pinned revision (`tools/harness/pin.env`) with one patch of our own, driven
in-process from Python (`tools/harness/nds.py`). Headless: no window, no audio output, nothing drawn unless asked.

## Why DeSmuME

Chosen 2026-12-06 over melonDS, the more accurate emulator. What decided it is what the harness must do at scale:

| Need | DeSmuME library | melonDS |
|---|---|---|
| Read and write memory, registers | Exported C API; we add zero-copy views of RAM | GDB stub only: a socket round trip per read |
| Watch reads, writes, execution | Hooks in the core (we fixed missing ones) | GDB breakpoints and watchpoints, slow |
| Save states from a script | Exported | Not over the GDB stub; would need a new API |
| Headless, many frames per call | Patched in: a C loop with optional drawing | Would need writing |
| Fixed clock | Patched in | Would need writing |

melonDS stays the second opinion: if DeSmuME and the engine disagree on something timing- or 3D-sensitive, check it
there ([O2](open-items.md)).

## Build

    tools/harness/bootstrap.sh

Clones DeSmuME and libpcap (DeSmuME links it even with wifi off; the SDK has none) into `.harness/`, applies
`tools/harness/patches/`, and builds in the Flatpak SDK 26.08 (no sudo). `DESMUME_LOCAL=/path` clones from a local checkout.

The patch (`0001-harness-api.patch`, zero-context so no DeSmuME code is copied here) adds to the library:

- `desmume_harness_init(jit, battery_dir)`: no SDL, dummy audio, software 3D; battery saves go to `.harness/battery`.
- `desmume_harness_fix_rtc(...)`: the clock starts at a fixed time and advances with emulated frames, not the host.
- `desmume_harness_region(name)`: pointers to main RAM, ITCM, DTCM, palette, OAM and VRAM, for reading without copies.
- `desmume_harness_run(frames, render_from, regions, trace)`: runs many frames in C, skipping 2D and 3D rasterizing
  before `render_from`, and copies chosen memory regions after every frame into one buffer.
- `desmume_harness_watch` / `drain`: watchpoints on write, read or exec that log (frame, kind, address, size, value, pc)
  in C, drained in bulk.
- Upstream's library missed its write hooks on 16- and 32-bit stores to main RAM in one path, and reported an 8-bit
  DTCM store as a read; both fixed.
- Every read watch crashed the library (exit 139): logging a hit reads the watched value, and upstream calls read hooks
  on its debug reads too, so the hook fired itself until the stack ran out. Debug reads no longer fire read hooks, and
  the harness's own reads (`read`, `trace`) are debug reads, so they never show up as hits. `test_nds.py` `WatchTest`
  fails on the old library and passes on this one. Seen after the fix, 60 frames from `grass-jit.dst`: a read watch
  on the field RNG logs the same 8 reads under the JIT and the interpreter.
- A script that ended with its `Nds` still open crashed as Python exited (exit 139), and its own exit code was
  lost: `message_pages.py` without its `close()` exits 139. `Nds` now frees the library at exit when the script
  did not, and the same script exits 0; `close()` stays safe to call, once or more. `test_nds.py` `CloseTest`.

## Use

Scripts run with Python inside the same SDK:

    tools/harness/run.sh tools/harness/nds.py ROM --frames 900 --save .harness/states/x.dst --screenshot .harness/shots/x.png

```python
from nds import Nds
nds = Nds(rom)                         # boots, clock fixed at 2026-01-01 12:00:00, JIT on
nds.load(".harness/states/x.dst")
nds.hold("up"); nds.run(30); nds.hold()           # inputs are held keys, time is frames
per_frame = nds.run(600, trace=[(0x02101234, 16)])  # 600 snapshots of 16 bytes, read in C
nds.watch("write", 0x02101234, 4); nds.run(60); who = nds.hits()   # every store, with its pc
nds.run(120, render=2); nds.screenshot(".harness/shots/event.png")  # draw only the frames you look at
ram = nds.region("main")               # live memoryview of 4 MiB, no copy
nds.w32(addr, value)                   # change memory to test a hypothesis
nds.pin_rng(0x12345678); nds.hold("right")  # the game's RNG set on the frame before the input under test
```

## States

    tools/harness/run.sh tools/harness/make_states.py ROM [--from STAGE] [--shots]

Drives a new game from boot (fixed clock, an empty battery folder of its own) and writes `.harness/states/`:

| State | Where | Frame |
|---|---|---|
| `title-jit.dst` | the title screen, waiting for a button | 2,410 |
| `newgame-jit.dst` | first control of the player, in the bedroom, after the professor's introduction | 17,956 |
| `battle-jit.dst` | the first battle (the rival's), just after it opens | 42,210 |
| `grass-jit.dst` | Route 201 at tile (115, 854), facing right; the next tile is the first tall grass with wild encounters, the player has a Pokémon | 66,401 |

The script is presses with set waits and walks that check the tile they reach, so a change in behaviour stops it with an
error instead of saving a wrong state. About 3 minutes from boot (walks run a frame at a time to watch the tile).
`--from STAGE` redoes the later stages from the state before; it gives the same states as a run from boot (checked
2026-12-06: grass RAM `bfdf8ac9…` both ways). `--shots` writes pictures of checkpoints to `.harness/shots/`, drawn from a
copy, so they do not change the run.

Compare a zone drawn by the engine with the game's own picture (about 10 s; [overworld-view.md](design/overworld-view.md#compared-with-the-game)):

    python3 tools/harness/compare_zone.py ROM [--state STATE --zone N] [--wide]

Check the player's movement timings against [field-movement.md](re/field-movement.md#timings) (about 6 s):

    tools/harness/run.sh tools/harness/field_timing.py ROM

Check the harness on a ROM (about 15 s):

    tools/harness/run.sh tools/harness/smoke.py ROM

For a scene of your own, keep the approach out of every run: `nds.checkpoint("spear-pillar", reach, HOUSE)` runs
`reach(nds)` once, saves the state in `.harness/states/auto/` and loads it from then on. The file is made again when the
ROM, the emulator, the clock, the CPU mode, `reach` itself or anything after it in the call changes, so name there the
state it starts from and the helpers it calls. Save one just before each part under study, not only at the scene's start.

## What was measured

ROM `CPUE`, rev 0, SHA-1 `ce81046eda7d232513069519cb2085349896dec7`. Harness at DeSmuME `b549f71b`. One machine, 8 threads, 2026-12-06.
`smoke.py` from boot, 1,800 frames (the opening scenes):

| Run | Frames/s | Real time |
|---|---|---|
| JIT, nothing drawn | 1,077 | 18.0x |
| JIT, 4 KiB traced every frame | 1,089 | 18.2x |
| JIT, every frame drawn | 500 | 8.4x |
| Interpreter, exec watch on one address | 569 | 9.5x |

`speed.py`, 3,000 frames from `grass-jit.dst` walking left and right along the grass (overworld), and from
`battle-jit.dst` pressing A every half second (battle), one run each on an idle machine:

| Run | Overworld | Battle |
|---|---|---|
| JIT, nothing drawn | 602 frames/s, 10.1x | 841 frames/s, 14.1x |
| JIT, every frame drawn | 237 frames/s, 4.0x | 268 frames/s, 4.5x |
| Interpreter, nothing drawn | 263 frames/s, 4.4x | 241 frames/s, 4.0x |

The overworld is the slow case: just over 10x undrawn, 4x drawn. Plan harness runs on 10x at best, and draw only the
frames you look at.

All `confirmed` by `smoke.py`, JIT, 1,800 frames: two processes give the same RAM; drawing every frame or none gives the
same RAM; tracing does not change RAM; save, run, load, run gives the same RAM, and equals a run without the state.

## Memory

One emulator with a battle case peaks at about 210 MB (measured 2026-12-12, `battle_doubles.py case`). A script that
starts cases side by side bounds how many run at once: `nds.jobs()`, one per core unless `PT_HARNESS_JOBS` says
otherwise (cases are bound by the CPU, so more than the cores gains nothing). Measured 2026-12-13 on this machine's
6 cores of 2 threads each, the first 96 `battle_doubles.py` cases: 806 s at 6 jobs (peak 1.2 GB), 771 s at 12 (peak
2.5 GB). The second thread of a core adds little. Before that bound, `record` started every case at once (its wait
was on the first case only), about 150 emulators and 30 GB, and the machine ran out of memory twice. `run.sh` also
caps each process's data at `PT_HARNESS_MEMORY` MiB (default 4096, `ulimit -d`): a run that grows past it fails
alone. A systemd scope around `flatpak run` does not cap it, since flatpak moves the sandbox into a scope of its
own. The backstop for many processes together is a machine setting, not a file here: a systemd drop-in,
`~/.config/systemd/user/app-flatpak-org.freedesktop.Sdk-.scope.d/memory-cap.conf`, caps each SDK instance at 10 GB
(`MemoryMax`; `MemoryHigh` 9 GB), so a run past it dies alone. Measure a new script's peak on a short run before a
long one.

## Rules and footguns

- **Runs repeat within one CPU mode, not across.** At frame 1,800 from boot, JIT and interpreter RAM differ. Do not
  compare a JIT run with an interpreter run. States record the mode they were made in only by their name: put `-interp`
  in the file name of an interpreter state.
- **Exec watches and hooks need the interpreter** (`Nds(jit=False)`): the JIT never calls them. Write and read watches
  fire under the JIT too (seen 2026-12-06); whether every JIT access path reaches them is unverified, and the `pc` of a
  hit under the JIT may be the start of the compiled block rather than the instruction ([O3](open-items.md)).
- **A picture needs two drawn frames.** The emulator's frame skip takes effect a frame late: `render=2` or more.
- **One `Nds` per process.** The library is a singleton. Compare runs in separate processes, as `smoke.py` does.
- **A load is not a no-op.** A run that loads a state continues differently from the run that saved it, though every
  run from the same loaded state is the same, and saving changes nothing. Seen 2026-12-06 in both CPU modes: from the
  title, press A into a new game, 100 more presses; with a save and load before the presses, RAM differs at the end (237
  words, the game's buffers of the battery save: 0 in the live run, 0xFF after the load). Likely DeSmuME's battery chip,
  still detecting its type in a fresh game, does not come back from a state as it was. Without input around it the load
  is exact (`smoke.py`). So compare runs that both start from the same state file; `make_states.py` reloads each state
  it saves for that reason ([O23](open-items.md)).
- **Stop on the exact event.** `nds.run_until("exec", CRY, 12000, when=lambda n: n.register("r0") == 484)` stops at that
  species' cry and fails if it never comes. A stop on a routine that many callers share is not evidence of an end: a run
  that stopped at the first cry took frame 1,880 for the end of command 763's scene, which lasts over 11,000. Before
  writing that a scene ends, run on past the stop and see that the script goes on.
- **Pin the RNG on the frame before the input under test** (`pin_rng`, [rng.md](re/rng.md)). Pinned earlier, other
  draws in between (people walking about) can change the result.
- **States belong to one DeSmuME revision.** Changing `DESMUME_REV` invalidates `.harness/states/`.
- **The clock is an input.** Every run starts it at `DEFAULT_RTC` unless told otherwise; the game seeds randomness from
  it at boot, so a different clock is a different game.
- **Battery saves** are `<battery folder>/desmume/<rom name>.dsv`, written by the game when it saves; the folder is
  `.harness/battery` unless `Nds(battery=...)` names another. DeSmuME on Linux resets its paths when it loads a ROM and
  keeps battery saves in `$XDG_CONFIG_HOME/desmume`, so `Nds` sets `XDG_CONFIG_HOME` to the battery folder; before that
  fix every save went to the sandbox's own config folder and was lost. A run that must not depend on an earlier game passes an
  empty folder of its own, as `make_states.py` does.
- The DeSmuME log on stdout is buffered by C and comes out at exit; print your results with `flush=True`.
- Python callbacks (`hook`) cost a crossing per hit. Use `watch` and `trace`; use `hook` only to stop on a rare event.
