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
```

Check the harness on a ROM (about 15 s):

    tools/harness/run.sh tools/harness/smoke.py ROM

## What was measured

ROM `CPUE`, rev 0, SHA-1 `ce81046eda7d232513069519cb2085349896dec7`. Harness at DeSmuME `b549f71b`. One machine, 8 threads, 2026-12-06.
`smoke.py` from boot, 1,800 frames (the opening scenes; the overworld and battles are not yet measured, [O4](open-items.md)):

| Run | Frames/s | Real time |
|---|---|---|
| JIT, nothing drawn | 1,077 | 18.0x |
| JIT, 4 KiB traced every frame | 1,089 | 18.2x |
| JIT, every frame drawn | 500 | 8.4x |
| Interpreter, exec watch on one address | 569 | 9.5x |

All `confirmed` by `smoke.py`, JIT, 1,800 frames: two processes give the same RAM; drawing every frame or none gives the
same RAM; tracing does not change RAM; save, run, load, run gives the same RAM, and equals a run without the state.

## Rules and footguns

- **Runs repeat within one CPU mode, not across.** At frame 1,800 from boot, JIT and interpreter RAM differ. Do not
  compare a JIT run with an interpreter run. States record the mode they were made in only by their name: put `-interp`
  in the file name of an interpreter state.
- **Exec watches and hooks need the interpreter** (`Nds(jit=False)`): the JIT never calls them. Write and read watches
  fire under the JIT too (seen 2026-12-06); whether every JIT access path reaches them is unverified, and the `pc` of a
  hit under the JIT may be the start of the compiled block rather than the instruction ([O3](open-items.md)).
- **A picture needs two drawn frames.** The emulator's frame skip takes effect a frame late: `render=2` or more.
- **One `Nds` per process.** The library is a singleton. Compare runs in separate processes, as `smoke.py` does.
- **States belong to one DeSmuME revision.** Changing `DESMUME_REV` invalidates `.harness/states/`.
- **The clock is an input.** Every run starts it at `DEFAULT_RTC` unless told otherwise; the game seeds randomness from
  it at boot, so a different clock is a different game.
- **Battery saves** are `.harness/battery/<rom name>.dsv`, written by the game when it saves. Delete it for a fresh game.
- The DeSmuME log on stdout is buffered by C and comes out at exit; print your results with `flush=True`.
- Python callbacks (`hook`) cost a crossing per hit. Use `watch` and `trace`; use `hook` only to stop on a rare event.
