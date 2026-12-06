# Open items

| # | What | Why it matters |
|---|---|---|
| O2 | melonDS is not built as a second opinion | Timing and 3D disputes have nothing to settle them |
| O3 | Under the JIT, whether every load and store reaches read and write watches, and whether a hit's `pc` is exact, is unverified | Watches under the JIT may miss accesses or blame the wrong instruction; use the interpreter when it matters |
| O6 | Widescreen | The game culls and places for 4:3 |
| O7 | Audio at 2x to 10x | Must never slow the simulation |
| O8 | Pictures from the harness are both screens or one, as DeSmuME composes them | Fine for looking; not checked against hardware |
| O9 | The DS's rate of 33,513,982 / 560,190 (about 59.8261) pictures a second is from public hardware documentation, not measured in the harness | Pacing at 1x is that rate; a wrong one drifts against real hardware |
| O10 | Only Linux is built; Windows and macOS are not tried, and windowless OpenGL needs EGL | Players on other systems |
| O11 | The renderer has few of the DS's 3D features yet: texels of alpha 0 are skipped, as the DS does, but there is no culling, alpha test, fog, toon and edge marking, its blending; Enhanced has no antialiasing | Come with the 3D formats (B5) |
| O12 | Which screen is the main one, per scene, is not decided; the both-screens layout shows no gap between them | R2 needs it per scene; comparing with the harness may need the gap |
| O13 | The window presents with vsync (FIFO) only; pacing on displays faster than 60 Hz and input latency are not measured | Fast displays show some pictures twice; latency matters for play |
| O14 | R1's benchmark draws a real zone (`tools/bench.py --zone`, gated in `tools/check.py` on zone 3 when `PT_ROM` is set), but its step is still the test pattern's, and it draws the whole zone with no culling: the largest zone (104,000 triangles) is 8.8x under OpenGL ([overworld-view.md](design/overworld-view.md#r1s-benchmark)) | 10x must hold with the game's simulation as well as its drawing |
| O16 | Lua rules can keep state of their own in upvalues or tables reachable from frozen globals; only the reload test (`tests/lua_test.cpp`) catches it, for the paths it runs | Hidden state breaks reload and determinism (D10) |
| O17 | `tostring` of a table or function in Lua gives an address, which differs from run to run | A rule that uses it is not deterministic |
| O18 | A Lua step has no limit on instructions or memory: a loop that never ends hangs the engine, and LuaJIT has doubles only (exact to 2^53) | Live editing makes such mistakes likely; the language is not decided (scripting.md) |
| O19 | A cache write cut off before its first 8 bytes leaves a partial file that `prune` does not recognise as the store's, so never deletes | Leftovers after a crash; harmless but unbounded |
| O20 | In 1,080 of the 6,876 rotation matrices that joint animations use, the second row's last element does not fit the 15-bit field as described; the engine picks its sign so that the rows are orthogonal (`src/formats/model_animation.cpp`, [animations-3d.md](re/animations-3d.md#rotations)) | A wrong sign turns a joint the wrong way; the harness should settle it |
| O21 | Model conversion (`src/convert/model.*`) has no lighting (lit shapes are drawn white), draws billboard nodes as plain nodes, refuses the one skinned model, and the character viewer picks a texture set by hand (`--textures`, `--texture-frame`) | Characters and effects will not look like the game until lighting, billboards and the game's own model-to-texture choice are specified |
| O22 | Drawing a zone ([overworld-view.md](design/overworld-view.md)): the field camera is confirmed on Route 201 only; where the game takes it from when a zone is entered, and other zones' values, are not known. Which building texture set an area takes, and the lookup order for buildings, are guesses. The grid's height plane is not applied. The engine's pixels sit about one pixel left of the DS's | Other places may be framed wrong or drawn at the wrong height until each is compared with the harness (`tools/harness/compare_zone.py`) |
| O23 | Loading a state is not exact around input in a new game (likely DeSmuME's battery chip, [harness.md](harness.md#rules-and-footguns)) | Runs compare only from the same state file; a run from boot and one from a state saved on the way differ |
| O24 | The Mersenne twister's index is not found and nothing is known to draw from it ([rng.md](re/rng.md)) | `pin_rng` sets only the LCG; a behaviour drawn from the twister would not be pinned |
| O25 | The field's timings (`scripts/field/timing.lua`: frames to turn, walk, run and bump) are placeholders, and its rules for turning, the frame between steps, blocking and warps are guesses ([field-movement.md](re/field-movement.md)) | Movement does not match the game until the harness answers field-movement.md's questions |
