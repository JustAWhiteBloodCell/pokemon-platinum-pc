# Open items

| # | What | Why it matters |
|---|---|---|
| O2 | melonDS is not built as a second opinion | Timing and 3D disputes have nothing to settle them |
| O3 | Under the JIT, whether every load and store reaches read and write watches, and whether a hit's `pc` is exact, is unverified | Watches under the JIT may miss accesses or blame the wrong instruction; use the interpreter when it matters |
| O4 | Harness speed measured only on the opening scenes | The overworld and battles cost more; plans assume at least 10x |
| O5 | The game's RNG state is not located | Behaviour runs cannot pin it yet ([rng.md](re/rng.md)) |
| O6 | Widescreen | The game culls and places for 4:3 |
| O7 | Audio at 2x to 10x | Must never slow the simulation |
| O8 | Pictures from the harness are both screens or one, as DeSmuME composes them | Fine for looking; not checked against hardware |
| O9 | The DS's rate of 33,513,982 / 560,190 (about 59.8261) pictures a second is from public hardware documentation, not measured in the harness | Pacing at 1x is that rate; a wrong one drifts against real hardware |
| O10 | Only Linux is built; Windows and macOS are not tried, and windowless OpenGL needs EGL | Players on other systems |
| O11 | The renderer has none of the DS's 3D features yet: culling, alpha test, fog, toon and edge marking, its blending; Enhanced has no antialiasing | Come with the 3D formats (B5) |
| O12 | Which screen is the main one, per scene, is not decided; the both-screens layout shows no gap between them | R2 needs it per scene; comparing with the harness may need the gap |
| O13 | The window presents with vsync (FIFO) only; pacing on displays faster than 60 Hz and input latency are not measured | Fast displays show some pictures twice; latency matters for play |
| O14 | Speed is measured on the test pattern only; R1's benchmark in `tools/check.py` waits for the overworld | 10x must hold with the game's simulation and drawing |
| O15 | No engine readers for encounter records, the zone table and species data (`src/formats/encounters.*`, `species.*`) | The layouts are confirmed statically ([encounter-tables.md](re/encounter-tables.md), [species.md](re/species.md)); the simulation needs them for G4 |
| O16 | Lua rules can keep state of their own in upvalues or tables reachable from frozen globals; only the reload test (`tests/lua_test.cpp`) catches it, for the paths it runs | Hidden state breaks reload and determinism (D10) |
| O17 | `tostring` of a table or function in Lua gives an address, which differs from run to run | A rule that uses it is not deterministic |
| O18 | A Lua step has no limit on instructions or memory: a loop that never ends hangs the engine, and LuaJIT has doubles only (exact to 2^53) | Live editing makes such mistakes likely; the language is not decided (scripting.md) |
| O19 | A cache write cut off before its first 8 bytes leaves a partial file that `prune` does not recognise as the store's, so never deletes | Leftovers after a crash; harmless but unbounded |
