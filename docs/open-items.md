# Open items

| # | What | Why it matters |
|---|---|---|
| O1 | No checker for the ROM header and file tables in `tools/re/` yet | `rom.md` is confirmed by one read, not a tool |
| O2 | melonDS is not built as a second opinion | Timing and 3D disputes have nothing to settle them |
| O3 | Under the JIT, whether every load and store reaches read and write watches, and whether a hit's `pc` is exact, is unverified | Watches under the JIT may miss accesses or blame the wrong instruction; use the interpreter when it matters |
| O4 | Harness speed measured only on the opening scenes | The overworld and battles cost more; plans assume at least 10x |
| O5 | The game's RNG state is not located | Behaviour runs cannot pin it yet ([rng.md](re/rng.md)) |
| O6 | Widescreen | The game culls and places for 4:3 |
| O7 | Audio at 2x to 10x | Must never slow the simulation |
| O8 | Pictures from the harness are both screens or one, as DeSmuME composes them | Fine for looking; not checked against hardware |
