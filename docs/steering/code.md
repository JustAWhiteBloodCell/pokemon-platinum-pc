# Code

For all C++. The language rules (C++23, warnings are errors, RAII, no exceptions across modules) are in
[AGENTS.md](../../AGENTS.md).

`tools/check.py` counts three of these rules in each module of `src/`: `std::tuple` in headers, hex numbers on a line
that does not name them, and one value compared with more than four ids. `tools/style_baseline.json` holds the counts
now. A count may fall, never rise. When yours falls, run `tools/style.py --update` and commit the new baseline.

## Names

- Types `PascalCase`, functions and variables `camelCase`, constants `kPascalCase`, enumerators `PascalCase`.
- A name says what a thing is in the game's terms or ours: `kCriticalOdds`, not `kSixteen`; `Effect::MultiHit`, not
  `Effect::E29`.
- Use the words of [glossary.md](../glossary.md). A new term the code needs goes there first.

## Numbers

- **No bare number that needs context.** Ids are an `enum class` (move effects, script commands, sounds, flags).
  Chances, masks, limits, offsets, frame counts and screen positions are named constants.
- Constants sit at the top of the module that owns them, or in its `constants.h` when several files share them.
- A game address as evidence (where the game decides something) never goes in code. The RE doc holds it; the
  comment names the doc section.
- A table the engine must read from the ROM's code (ARM9 or an overlay) is a named constant: the overlay and its
  offset in that overlay, not an absolute RAM address. Each module keeps its tables together in one place, and the
  RE doc names the same constant.
- 0, 1, -1, and a size read from the data need no name.

## Structure

- **One handler per kind.** Behaviour that varies by an id (a move effect, a script command, a field rule, a menu
  entry) is a table of handlers keyed by the id, not an `if` or `switch` chain inside one long function. An id with
  no handler returns an error that names it. The pattern: [battle-engine.md](../design/battle-engine.md).
- **Hooks for what stacks.** When several things act at one point (abilities, items, conditions), they are hooks
  called at a fixed point, in the game's order. Do not chain handlers.
- **Structs, not tuples.** More than two values travel in a struct with named fields. No `std::tuple` or `std::pair`
  in a header except for a true pair.
- **Short functions.** A function does one step. Past about 60 lines, split it. Past 800 lines, split the file by
  job: `check.py` refuses a C++ file in `src/` or `tests/` past 800 lines. The files already past it are listed in
  `tools/size_limits.txt` with a ceiling that only goes down; a change that would pass one splits the file first.
- **One copy.** Two places with the same logic become one function or one module. A second variant of an engine
  (singles beside doubles) is a parameter of the one engine, not a copy.
- **Modules** under `src/<module>/`, one job each, depending only on modules listed before them in
  [architecture.md](../architecture.md). No `utils` or `common`.

## Memory

- **No manual `new` or `delete`, ever.** Not in `src/`, not in `tests/`, not behind a smart pointer
  (`std::unique_ptr<T>(new T)`), not placement `new`, and no `malloc`, `calloc`, `realloc` or `free`. `tools/check.py`
  refuses them.
- **Who owns memory.** A value owns it. When it must live on the heap, `std::make_unique` makes it, and
  `std::make_shared` makes it only when ownership is truly shared. A library handle (SDL, Vulkan, OpenGL) is held by a
  `std::unique_ptr` with a deleter, or by a class that frees it in its destructor.
- **A private constructor behind a factory** takes a key only the class can make, so the factory can still use
  `std::make_unique`:

  ```cpp
  class Window {
      struct Made {
          explicit Made() = default;
      };
  public:
      explicit Window(Made);
      static Result<std::unique_ptr<Window>> open();  // auto w = std::make_unique<Window>(Made{});
  };
  ```

- **Borrowing.** `T&` borrows and is never null. `T*` borrows and may be null; it never owns.

## Errors

- Fallible work returns `Result<T>` (`std::expected<T, Error>`). The error says what failed and what is missing:
  `"battle: effect 42 on two targets is not measured"`.
- No stub that pretends to work. An unsupported path returns an error.

## Comments

- A comment says why, in a few words, where the code cannot.
- No comment that restates the code, tells the history of a change ("now", "no longer", "was", "fixed"), carries a
  confidence word, cites the explainer, or copies evidence. Name the doc section instead.
- No commented-out code. A TODO needs its entry in [open-items.md](../open-items.md).
- One trailing comment to a line. When you insert a member after another's line, keep that line's comment on it:
  `tools/check.py` fails a code line with two.

## Format

`clang-format` with the repository's `.clang-format`: tabs, 110 columns.
