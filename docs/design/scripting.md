# Game logic in Lua, reloaded live, and scenario tests

Status: **experiment**, decided 2026-12-06. Kept if it meets the criteria below, else reverted and noted here.

## Why

Most of this project is getting the game's rules right, one hypothesis at a time. The loop that costs is: change a
rule, rebuild, get back to the moment that shows it, look. With rules in Lua, the loop becomes: save the file, the
engine reloads the scripts and loads the engine save state of that moment, and the step runs again. Seconds, not minutes.

## Shape

- **C++ keeps**: the state object and its save and load, formats and assets, rendering, audio, platform, the fixed
  step, the RNG implementations, and anything hot enough to threaten R1 ([pc.md](pc.md)).
- **Lua holds rules that change while they are being worked out**: event script commands, encounter logic, battle
  rules, menus' behaviour. A rule can move to C++ once it is stable and only if speed asks for it.
- **Lua holds no state.** Between steps everything lives in the state object. Scripts are functions of (state, input)
  that change the state through an API. So a reload swaps functions and never loses or corrupts state, and engine save
  states stay valid across reloads, unless the state layout itself changed (then the version check refuses, as always).
- **Deterministic sandbox**: no `io`, `os`, `debug`, `require` of files outside the script tree, or `math.random`.
  Randomness only through the game's RNG in the state. No iteration whose order depends on hashing: `pairs` over
  non-array tables is not offered to rule code; the API gives arrays or sorted keys. Integer arithmetic where the game
  is integer (Lua 5.4 has 64-bit integers; the DS's 32-bit wrapping is a helper, not an accident).
- **Scripts are ours.** They are written from `docs/re/` specs, like C++ engine code. No game scripts or text in them.

## Reload

- The engine watches its script tree in development builds. On a change: compile everything; if it fails, keep the
  old scripts and show the error. If it compiles: swap, then (setting) load the last engine save state or a chosen
  one, and continue at the current speed.
- A key saves an engine state at "this moment", for the loop above.

## Scenario tests

A scenario is a Lua file: start from a named state, pin the clock and RNG, feed inputs frame by frame, assert on state.

    scenario "first grass, pinned RNG, encounter on step 3"
    from "first-grass"          -- an engine save state made from the ROM, under the user's cache, never committed
    rng(0x12345678)
    walk("up", 3)
    expect(battle.active() and battle.wild_species() == 0x0123)

- **Against the engine**: runs headless at full speed, as part of `tools/check.py` when a ROM is configured.
- **Against the harness**: the same scenario's inputs, clock and RNG pin run on DeSmuME through `nds.py`, and the
  assertions are checked against memory there, through a table that maps each queried field to its address. This is how a
  rule is proven equal to the game. Expected values derived from the ROM live in `.harness/` or the cache, never in the repo.
- Scenarios name states; a script builds each state from boot by inputs, so anyone with the ROM can rebuild them.

## Criteria to keep it

1. Edit, reload, load state, see the result: under 2 s on the reference machine.
2. R1 still holds: 10x with drawing on, with the rules in Lua.
3. Same state and inputs give the same state after a reload as after a fresh start (a test).

## Open

- Lua 5.4 or LuaJIT: measure both on the first real rule set. The SDK has neither, so it is built from a pinned,
  hash-checked source in the build, not downloaded at run time.
- How the harness maps scenario fields to game memory: it grows with `docs/re/`.
