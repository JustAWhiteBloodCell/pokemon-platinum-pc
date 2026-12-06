# Capabilities

Several sessions work on this project at once, each in its own worktree. One capability has one session at a time:
whoever takes it, with `tools/claim.py`, before researching, planning or writing anything in it.

    tools/claim.py board                           who holds what
    tools/claim.py take NAME "what you will do"    refused if another holds it, or the goal is about what another holds
    tools/claim.py release NAME                    once the work is on main, or with --abandon
    tools/claim.py guard                           whether your changes are in what you hold

- **Refused?** Do not build it under another name. Ask the holder for what you need, and do something else.
- **Nothing fits?** Add a row first, on main if you can, so that others see it. A file belongs to one capability.
- A holder is a branch. Claims are in the shared git directory, so every worktree sees them at once; they are not committed.
- The gate and, in Claude Code, a hook after each command run `guard`. Only with more than one worktree: a lone clone
  needs no claims. Files that a merge brings in do not count.
- `tools/claim.py break NAME "the user's words"` ends another's claim. Only the user decides that. It is logged.

Words: a goal is about a capability if it has all the words of one of its entries, each as the start of a word.
Paths: `*` matches anything. Files under `shared` need no claim: change few lines, and expect conflicts when you rebase.

| Capability | Words | Paths |
|---|---|---|
| shared | | README.md CLAUDE.md docs/architecture.md docs/open-items.md docs/capabilities.md docs/re/README.md docs/design/pc.md LICENSE |
| tooling | gate, hook, claim | tools/check.py tools/claim.py tools/test_*.py .githooks/* .claude/settings.json .gitignore .clang-format |
| harness | harness, emulator, desmume, melonds | docs/harness.md tools/harness/* tools/harness/patches/* |
| rom | rom header, file table, overlay, archive | docs/re/rom.md docs/re/archives.md src/rom/* src/fs/* tools/re/check_rom.py tools/re/check_archives.py |
| rng | rng, random, encounter rate, seed | docs/re/rng.md docs/re/encounters.md src/sim/rng.* tools/harness/rng_* tests/rng_test.cpp |
| renderer | vulkan, opengl, renderer, shader, screen layout | src/render/* src/platform/window* |
| controls | keyboard, gamepad, controls, touch | src/platform/controls* src/platform/bindings* |
