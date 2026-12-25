"""The Battle Hall's, Castle's and Arcade's counters (script-commands/700-799.md, Commands 716, 722 and 729, Commands
720, 724 and 731, Command 734; 800-899.md, Command 804, Commands 806 and 810), from the house state of
script_commands.py, each case patched over the test-bed script as 73 starts, with a cry after it. The parts, and
what each checks:
- modes: with the Frontier records (save section 23) 1000 + id and every streak bit set, mode 1 gives the kind's bit,
  not the streak (0 with the bits clear), mode 2 of 716 record 0x24 + 12 kind, and
  mode 3 changes what 721, 725 and 732 do;
- enter: mode 0 for parties given by 150;
- screen: mode 4 opens the party screen's mode 0x16 (the Hall) or 0x17 with the size and level it asks for; the label
  each member gets (0x02082964), CONFIRM's message (0x02082708) with the picks written in its block, and
  720, 724 or 731;
- wins: 806, 804 and 810 with cells written in the copy of extra block 1 as it is loaded (0x020308A0), which is marked
  valid. 804's numbers are seen as the number routine (0x0200B60C) gets them;
- list: 734 with every cell or four of them set, with keys pressed, against the Pokédex's name groups.
The explainer named the routines and the tables. Each part takes 1 to 15 min.
usage: run.sh script_frontier_counters.py ROM [PART...]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCKS, SPAN = 0x0227E1B0, 0x20000
SECTIONS = BLOCKS - 0x14 + 0x2002C
FRONTIER, POINTS_AT, BITS_AT = 23, 0x954, {716: 0x161C, 722: 0x1620, 729: 0x1624}
MAKE, GIVE, HALL, CASTLE, ARCADE = 726, 150, 716, 722, 729
PICKED = {HALL: (720, 2), CASTLE: (724, 3), ARCADE: (731, 3)}
LIST, REWARDS, WINS, LEADER = 734, 804, 806, 810
LOAD, CELL, NUMBER, RECORD_ADD = 0x020308A0, 0x020308BC, 0x0200B60C, 0x0202CF70
PARTY_INIT, LABEL, SAY = 0x0207E0B8, 0x02082964, 0x02082708
ABLE, BARRED = 7, 8
REWARD_TABLE, REWARD_ROWS = 0x020EC078, 47
HALL_BYTES, COLUMNS = 0xBA0, (0x004, 0x3E2, 0x7C0)
DEX_LISTS, FIRST_GROUP, GROUPS = "zukan_data.narc", 18, 9
OUT, SCRATCH, UNTOUCHED, NONE, CANCELLED = 0x4050, 0x8004, 0x7777, 0xFF, 0xFFFE
load_returns = set()


def run(nds: Nds, patch: bytes, setup=None, cells=None, hooks=None, keys=None, frames=600, each=None) -> dict:
    """Runs `patch` and a cry. `out` holds the six variables from OUT, `cry` the frame, `changed` the bytes of the
    save's blocks that changed, from section 23."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]
    base = BLOCKS + nds.u32(SECTIONS + 16 * FRONTIER)

    def on73(_a, _n):
        if "at" not in got:
            got["at"] = frame[0]
            nds.write(sc.variable(OUT), struct.pack("<6H", *[UNTOUCHED] * 6))
            if setup:
                setup(base)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 1, 0, 2))
            got["before"] = nds.read(BLOCKS, SPAN)

    def on_cry(_a, _n):
        if "cry" not in got:
            got["cry"], got["after"] = frame[0], nds.read(BLOCKS, SPAN)

    def on_load(_a, _n):
        got["status"] = nds.register("r2")
        load_returns.add(nds.register("r14") & ~1)

    def loaded(_a, _n):
        block = nds.register("r0")
        nds.write(block, bytes(HALL_BYTES))
        for at, value in cells.items():
            nds.write(block + at, struct.pack("<H", value))
        nds.write(got["status"], struct.pack("<I", 1))

    table = {sc.handler(nds, 73): on73, sc.CRY: on_cry}
    if cells is not None:
        table |= {LOAD: on_load} | {a: loaded for a in load_returns}
    for a, f in (hooks or {}).items():
        table[a] = (lambda f: lambda _a, _n: f(got))(f)
    for a, f in table.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        if keys and f in keys:
            nds.hold(*keys[f])
        if each:
            each(got, f)
        nds.run(1)
        if "cry" in got:
            break
    for a in table:
        nds.hook("exec", a, None)
    got["out"] = [nds.u16(sc.variable(OUT + i)) for i in range(6)]
    if "cry" in got:
        got["changed"] = {i - (base - BLOCKS): got["after"][i] for i in range(SPAN)
                          if got["before"][i] != got["after"][i]}
    return got


def pressed(presses: list[str], first: int, gap=12) -> dict:
    keys = {}
    for i, k in enumerate(presses):
        keys[first + gap * i], keys[first + gap * i + 4] = (k,), ()
    return keys


def cells_of(*wins) -> dict:
    """The block's bytes for (kind, species, wins)."""
    return {COLUMNS[kind] + 2 * species: count for kind, species, count in wins}


def record(n: int, value=0) -> dict:
    return {2 * n: value & 0xFF, 2 * n + 1: value >> 8}


def modes(nds: Nds, check, _rom) -> None:
    def records(bits):
        def setup(base):
            nds.write(base, struct.pack("<100H", *(1000 + n for n in range(100))))
            for at in BITS_AT.values():
                nds.write(base + at, bytes([bits]))
        return setup

    cleared = {HALL: lambda k: record(0x23 + 12 * k), ARCADE: lambda k: record(0x5F + 2 * k),
               CASTLE: lambda k: {at: v for n, one in ((0x47, 0), (0x48, 0), (0x4B, 1), (0x4C, 1), (0x4D, 1))
                                  for at, v in record(n + 8 * k, one).items()}}
    for command in (HALL, CASTLE, ARCADE):
        for kind in range(3):
            for bits in (0xFF, 0xFF & ~(1 << kind), 1 << kind):
                got = run(nds, words(command, 1, kind, OUT), records(bits), frames=60)
                check(f"{command} 1 {kind}, bits {bits:#x}: the bit, in the command's frame",
                      got["out"][0] == bits >> kind & 1 and got.get("cry") == got["at"], got["out"][0])
            got = run(nds, words(command, 3, kind, OUT), records(0xFF), frames=60)
            want = cleared[command](kind) | {BITS_AT[command]: 0xFF & ~(1 << kind)}
            check(f"{command} 3 {kind}: the records and the bit cleared, the variable left",
                  got.get("changed") == want and got["out"][0] == UNTOUCHED, got.get("changed"))
    for kind in range(3):
        got = run(nds, words(HALL, 2, kind, OUT), records(0xFF), frames=60)
        check(f"716 2 {kind}: record {0x24 + 12 * kind:#x}", got["out"][0] == 1000 + 0x24 + 12 * kind, got["out"][0])


def given(party) -> bytes:
    return b"".join(words(GIVE, species, level, item, 0x800C) for species, level, item in party)


def enter(nds: Nds, check, _rom) -> None:
    three, items = ((387, 30, 0), (390, 30, 0), (393, 30, 0)), ((387, 5, 17), (390, 5, 17), (393, 5, 0))
    four = items + ((396, 5, 0),)
    for name, party, hall, others in (
            ("three of level 30", three, {0: 1, 1: 1, 2: 0, 3: 1}, {0: 0, 1: 0, 2: 1, 3: 1, 4: 0, 5: 0}),
            ("levels 29 and 30", three[1:2] + ((387, 29, 0),), {1: 1, 2: 0, 3: 0}, {2: 1, 3: 0}),
            ("two of a species", ((387, 30, 0), (387, 31, 0)), {1: 1, 2: 1, 3: 0}, {2: 0, 3: 0}),
            ("two of a species, one of level 29", ((387, 30, 0), (387, 29, 0)), {1: 1, 2: 0}, {2: 0}),
            ("Mewtwo and another", ((150, 50, 0), (387, 30, 0)), {1: 1, 2: 0, 3: 0}, {2: 0}),
            ("level 5, two holding the same item", items, {1: 0, 2: 0}, {2: 1, 3: 1}),
            ("four of level 5", four, {0: 1, 1: 0}, {0: 1, 1: 1, 2: 1, 3: 1, 4: 1, 5: 0})):
        for command, want in ((HALL, hall), (CASTLE, others), (ARCADE, others)):
            asked = b"".join(words(command, 0, v, OUT + i) for i, v in enumerate(want))
            got = run(nds, given(party) + asked, frames=100)
            answers = dict(zip(want, got["out"]))
            check(f"{command} 0, {name}, by V", answers == want, answers)


def screen(nds: Nds, check, _rom) -> None:
    party = given(((387, 29, 17), (390, 30, 17), (387, 31, 0), (150, 40, 0), (393, 100, 17), (396, 30, 0)))

    def opened(got):
        got["block"] = nds.u32(nds.register("r0") + 0x18)
        got["asked"] = nds.u8(got["block"] + 0x20), nds.u8(got["block"] + 0x32), nds.u8(got["block"] + 0x33)

    def labelled(got):
        got.setdefault("may", {}).setdefault(nds.register("r1"), nds.register("r2"))

    # To CONFIRM and A, then B until the screen is left; a frame before, the picks are written.
    keys = pressed(["down"] * 3 + ["a"], 310, 20) | pressed(["a"], 520) | pressed(["b"] * 6, 540, 40)
    left = [NONE, UNTOUCHED, UNTOUCHED]
    hall = {slot: BARRED if slot in (0, 3) else ABLE for slot in range(6)}
    others = {slot: BARRED if slot == 3 else ABLE for slot in range(6)}
    cases = [(HALL, 0, [], 0x1D, left), (HALL, 0, [1], None, [1, 0, UNTOUCHED]), (HALL, 1, [1, 2], 0xC9, left),
             (HALL, 1, [0, 2], None, [0, 2, UNTOUCHED]), (HALL, 1, [1], 0x6B, left),
             (HALL, 2, [1], None, [1, 0, UNTOUCHED])]
    for command in (CASTLE, ARCADE):
        cases += [(command, 0, [0, 1, 4], None, [0, 1, 4]), (command, 0, [0, 2, 1], 0xB6, left),
                  (command, 1, [0, 1], 0x77, left), (command, 2, [1, 4], None, [1, 4, 0]),
                  (command, 2, [1], 0x6B, left), (command, 3, [1, 4], None, [1, 4, 0])]
    for command, v, picks, said, out in cases:
        read, count = PICKED[command]
        size = (2 if v == 1 else 1) if command == HALL else (3 if v < 2 else 2)

        def write_picks(got, f, picks=picks):
            if f == 300:
                nds.write(got["block"] + 0x2C, bytes(p + 1 for p in picks) + bytes(6 - len(picks)))

        hooks = {PARTY_INIT: opened, LABEL: labelled,
                 SAY: lambda got: got.setdefault("said", nds.register("r1"))}
        got = run(nds, party + words(command, 4, v, SCRATCH, read, *(OUT + k for k in range(count))), hooks=hooks,
                  keys=keys, frames=900, each=write_picks)
        name = f"{command} 4 {v}, picks {picks}"
        want = (0x16, size * 0x11, 30) if command == HALL else (0x17, size * 0x11, 100)
        check(f"{name}: the screen's mode, size and level", got["asked"] == want, got["asked"])
        check(f"{name}: CONFIRM says", got.get("said") == said, got.get("said"))
        check(f"{name}: {read} gives", got["out"][:3] == out, got["out"][:3])
        check(f"{name}: each member's label", got.get("may") == (hall if command == HALL else others), got.get("may"))


def wins(nds: Nds, check, _rom) -> None:
    def numbers(got):
        got.setdefault("told", []).append((nds.register("r1"), nds.register("r2")))

    def added(got):
        got.setdefault("records", []).append((nds.register("r1"), nds.register("r2")))

    got = run(nds, words(WINS, OUT), cells={}, frames=60)
    check("806 with the extra save data not made", (got["out"][0], got.get("cry")) == (0, got["at"]), got["out"][0])
    for command in (words(WINS, OUT), words(REWARDS) + bytes([1, 2, 3, 4]) + words(OUT, OUT + 1)):
        run(nds, words(MAKE) + command, cells={})  # learns where the load returns
    got = run(nds, words(MAKE, WINS, OUT), cells=cells_of((0, 0, 3), (1, 0, 50), (2, 0, 700), (0, 492, 2000),
                                                          (0, 493, 9)))
    check("806 adds kind 0's cells 0-492 alone", got["out"][0] == 2003, got["out"][0])
    got = run(nds, words(MAKE, WINS, OUT), cells=cells_of((0, 1, 9999), (0, 2, 9999)))
    check("806 stops at 10000", got["out"][0] == 10000, got["out"][0])

    rows = [struct.unpack("<2I", nds.read(REWARD_TABLE + 8 * i, 8)) for i in range(REWARD_ROWS)]
    patch = words(REWARDS) + bytes([1, 2, 3, 4]) + words(OUT, OUT + 1)

    def start(paid):
        def setup(base):
            nds.write(sc.variable(OUT), struct.pack("<H", paid))
            nds.write(base + POINTS_AT, struct.pack("<H", 100))
        return setup

    got = run(nds, patch, start(3), hooks={NUMBER: numbers}, frames=60)
    check("804 with the extra save data not made", got["out"][:2] == [3, 0] and "told" not in got, got["out"][:2])
    every = {COLUMNS[0] + 2 * n: 9999 for n in range(493)}
    for total, paid in ((0, 0), (0, 2), (9, 0), (10, 0), (10, 1), (30, 0), (9999, 0), (9999, 47), (0, 47),
                        (493 * 9999, 0), (493 * 9999, 40)):
        got = run(nds, words(MAKE) + patch, start(paid), hooks={NUMBER: numbers, RECORD_ADD: added},
                  cells=every if total > 9999 else cells_of((0, 5, total)))
        new = paid
        while new < REWARD_ROWS and rows[new][0] <= total:
            new += 1
        points = sum(r[1] for r in rows[paid:new])
        answer = 0 if not total else 3 if paid == REWARD_ROWS else 1 if points else 2
        told = [(1, total)]
        if answer != 3:
            told += [(2, rows[new - 1 if new > paid else 0][0]), (3, rows[new][0] if new < REWARD_ROWS else None), (4, points)]
        seen = [(n, None if n == 3 and new == REWARD_ROWS else v) for n, v in got.get("told", [])]
        held = {k: v for k, v in got["changed"].items() if k in (POINTS_AT, POINTS_AT + 1)}
        now = min(100 + points, 9999)
        name = f"804 with {total} wins and {paid} paid"
        check(f"{name}: how many are paid, and the answer", got["out"][:2] == [new, answer], got["out"][:2])
        check(f"{name}: the numbers", seen == told, got.get("told"))
        check(f"{name}: the points and record 0x44",
              held == {k: v for k, v in ((POINTS_AT, now & 0xFF), (POINTS_AT + 1, now >> 8))
                       if v != (100, 0)[k - POINTS_AT]} and
              got.get("records", []) == [(0x44, points)], (held, got.get("records")))
    for streak, species, want in ((50, 0, 1), (49, 50, 0), (51, 60, 0), (50, 200, 1)):
        got = run(nds, words(LEADER, OUT), lambda base: nds.write(base + 2 * 0x23, struct.pack("<2H", streak, species)),
                  frames=60)
        check(f"810 with a streak of {streak}, the next record {species}", got["out"][0] == want, got["out"][0])


def name_groups(rom_path: str) -> list[list[int]]:
    rom = Rom(Path(rom_path).read_bytes())
    number = next(i for i, path in rom.names.items() if str(path).endswith(DEX_LISTS))
    archive = Narc(rom.file(number))
    members = [archive.member(FIRST_GROUP + i) for i in range(GROUPS)]
    return [list(struct.unpack(f"<{len(m) // 2}H", m)) for m in members]


def species_list(nds: Nds, check, rom_path: str) -> None:
    groups = name_groups(rom_path)

    def listed(kind, group, cells, presses, start=(0, 0), made=True):
        patch = (words(MAKE) if made else b"") + words(LIST, kind, group, OUT, OUT + 1, OUT + 2)
        got = run(nds, patch, lambda base: nds.write(sc.variable(OUT), struct.pack("<3H", 0, *start)), cells=cells,
                  keys=pressed(presses, 600 if made else 60), frames=1000)
        return got["out"][:3]

    every = {COLUMNS[0] + 2 * n: 1 for n in range(494)}
    listed(0, 0, every, ["b"])  # learns where the load returns
    got = listed(0, 0, {}, ["a"], made=False)
    check("734 with the extra save data not made: the last line alone", got == [CANCELLED, 0, 0], got)
    for group, species in enumerate(groups):
        got = listed(0, group, every, ["a"])
        check(f"734 group {group}: the first species", got == [species[0], 0, 0], got)
    some = (24, 386, 389, 392)
    for group, species in enumerate(groups):
        want = [s for s in species if s in some] + [CANCELLED]
        got = listed(1, group, cells_of(*((1, s, 1) for s in some), *((0, n, 1) for n in range(9, 20))), ["a"])
        check(f"734 kind 1 group {group}: cell n is species n's", got == [want[0], 0, 0], got)
    lines = groups[0] + [CANCELLED]
    for presses, start, (top, row) in ((["b"], (0, 0), (0, 0)), (["down"] * 3 + ["a"], (0, 0), (0, 3)),
                                       (["down"] * 6 + ["a"], (0, 0), (2, 4)),
                                       (["down"] * 6 + ["up"] * 5 + ["a"], (0, 0), (0, 1)),
                                       (["right", "a"], (0, 0), (4, 4)),
                                       (["right", "right", "left", "a"], (0, 0), (5, 3)), (["a"], (5, 2), (5, 2)),
                                       (["down"] * 3 + ["a"], (5, 2), (6, 4)), (["up", "a"], (0, 0), (0, 0)),
                                       (["down", "a"], (len(lines) - 8, 7), (len(lines) - 8, 7))):
        got = listed(0, 0, every, presses, start)
        want = [CANCELLED if presses == ["b"] else lines[top + row], top, row]
        check(f"734 from {start}, {' '.join(presses)}", got == want, got)


PARTS = {"modes": modes, "enter": enter, "screen": screen, "wins": wins, "list": species_list}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for part in sys.argv[2:] or PARTS:
        PARTS[part](nds, check, sys.argv[1])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
