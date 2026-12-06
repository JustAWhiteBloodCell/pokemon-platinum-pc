# Game logic in Lua, reloaded live, and scenario tests

Status: **experiment**, decided 2026-12-06. Kept if it meets the criteria below, else reverted and noted here. The
stand-in meets all three (spike below); the decision waits for the first real rule set.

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

## Spike, 2026-12-06: the criteria on the stand-in

The stand-in simulation's step (`src/apps/pattern.h`) written as rules in `scripts/pattern/step.lua`, and again with
synthetic work added in `scripts/busy/step.lua` (a 16-entry table built, sorted and summed 200 times a step, much
more than a step of rules should cost). Both engines are built from pinned, hash-checked sources
(`cmake/sources.cmake`; `tools/fetch.py` downloads on the host, since the SDK build has no network): Lua 5.4.9 and
LuaJIT at commit `b82d612f`. `src/lua` is the same code against either, `pt_<app>_lua54` and `pt_<app>_luajit` the
two builds.

**What was built.** `lua::Rules` compiles a folder's `.lua` files (text only, binary chunks refused) into a sandbox:
no `io`, `os`, `debug`, `package`, `require`, `load`, `dofile`, `pairs`, `next`, `coroutine`, `jit`, `print`,
`collectgarbage`, `math.random` or `string.dump`; `sorted_keys(t)` instead of `pairs`; globals frozen once the files
have run, so a step cannot make or read one that is not there. A step sees the state and the input as two proxies over
named integer fields with ranges: writing an unknown field, a non-integer, a value out of range, or the input is an
error. A step is atomic: the fields are copied, and written back only if the step ends without an error. Errors name
the file and line, with a traceback. `pt_view --rules FOLDER` steps by them, looks at the folder's files four times a
second, and on a change reloads and loads the last saved state (F5, or `--save-at N`); F9 does the same by hand. A
failed compile keeps the old rules; a failed step stops stepping until the files change.

Measured on the reference machine (Iris Pro 580, i7-6770HQ), `tools/bench.py` with Vulkan, scale 1, 10 steps a
picture; steps a second; R1 asks for 598:

| step                   | drawn  | not drawn | reload and load |
|------------------------|--------|-----------|-----------------|
| C++                    | 10,600 | 3,100,000 | -               |
| Lua 5.4, pattern       | 12,800 |   707,000 | 0.10 ms         |
| LuaJIT, pattern        | 13,100 |   973,000 | 0.14 ms         |
| Lua 5.4, busy          |  7,900 |    36,000 | 0.33 ms         |
| LuaJIT, busy           | 10,400 |   116,000 | 0.17 ms         |

Drawn rates vary by about 20% from run to run (the C++ row ran first, cold); OpenGL gives the same picture.

1. **Edit to result under 2 s: met.** `pt_view_lua54 --speed 10 --save-at 300 --rules <copy of scripts/pattern>` with
   a file appended to three times: reload and load 0.2 to 0.3 ms, and 45 to 249 ms from the file's change to the
   first picture after the reload, nearly all of it the 250 ms between looks at the folder.
2. **10x with drawing on and the rules in Lua: met.** `pt_view` at 10x with the Lua rules ran 596.5 steps a second
   with nothing dropped (vsync at 60 Hz; the C++ step gives the same), and `bench.py` has 13x to 22x headroom with
   either engine, even with the busy rules. The pattern's step costs about 1.4 µs in Lua 5.4 against 0.3 µs in C++.
3. **Reload gives the same state as a fresh start: met, as a test.** `tests/lua_test.cpp` (ctest `lua_lua54` and
   `lua_luajit`): the Lua rules give the C++ step's state for 1000 steps; then rules reloaded from the files, plus the
   state saved at step 500, give the same state at step 1000 as the run without a reload. It also shows what the test
   is for: rules that keep a count in an upvalue give a different state after a reload.

**Lua 5.4 against LuaJIT.** Both meet the criteria with room to spare. LuaJIT is 1.4 to 3 times faster on the step
alone, which does not show once steps are drawn. Lua 5.4 has 64-bit integers, which the game's integer rules want,
where LuaJIT has doubles only (exact to 2^53, so a 64-bit field is refused past that, and 32-bit wrapping must be
written out either way); Lua 5.4 is a released, versioned source, where LuaJIT is a commit of a rolling branch.
**Recommendation: Lua 5.4.** Keep the LuaJIT build until the first real rule set has been measured, then drop it if
speed has not asked for it.

**Limits found** ([open-items.md](../open-items.md) O16 to O18): the sandbox cannot stop rules from keeping state in
upvalues or in tables reachable from frozen globals, only the reload test catches it; `tostring` of a table gives an
address, which differs run to run; there is no limit on a step's instructions or memory, so a loop that never ends
hangs the engine.

## Open

- The language decision on the first real rule set (above). The SDK has neither engine, so it stays built from a
  pinned, hash-checked source, never downloaded at run time.
- How the harness maps scenario fields to game memory: it grows with `docs/re/`.
- The first real rule set is the field's movement (`scripts/field/`, [field-movement.md](../re/field-movement.md)),
  on Lua 5.4. Rules ask the world through host functions (`lua::HostFunction`): integers in, one integer out, a
  function of its arguments and the ROM only. A host function's error fails the step. Its speed against R1 is not
  measured yet.
