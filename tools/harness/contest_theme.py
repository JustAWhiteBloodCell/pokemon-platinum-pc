"""The theme, the computers' dress-up and Acting's first order (design/contest.md; re/contest.md, C11-C13).
1. From the house state of script_commands.py, the test-bed script's 73 is rewritten to `250 R C 0 0`, 272 (whose
   helper, 0x02094828, gets the contest's work in r0), 251 and a cry, for several ranks and generator words. 250's
   first field draw r (the generator's high half) is logged. Checked at 272:
   - the theme (work +0x122) is themeOf(R, r): at Master r % 12, else {2, 3, 4, 0, 1, 5, 6, 7, 8}[r % 3(R + 1)];
   - the special judge's place (work +0x11E) is 1, and the judges (work +0xD0, 8 bytes each) are A[0], B[r' % |B|]
     and A[1], r' the second draw: of contest_data member 1's records whose tag (u16 +4, bits 10-11) is one value,
     A those whose 2-bit field for the category (bits 2c) is 1, B those where it is 2 or 3;
   - each entrant row k (work +0x10 + 0x30k) is contest_data member 0's record whole, so its 12 design bytes are the
     record's +0x22;
   - each computer's dress-up record (the pointer at work +0xF8 + 4k) holds design d = row +0x22 + theme of member 2
     (0x54 bytes a design): its count of entries at +0x44 + 4i (id, x, y; the fourth, signed byte is not always kept
     as the design gives it, and is not checked) with mask bits i at +0x40, and its +0x52 at +0x94.
2. From contest-dance.dst (contest_dance.py; mode 1, as the Dance starts), the work found as the computers' rows in
   memory: each computer's dress-up value (work +0x12A + 12k) is the sum of member (3 + theme)'s bytes over its
   design's accessories; Acting's order (work +0x172) is 0, 1, 2, 3 then, and after the Dance it is the entrants by
   Visual points + Dance score, highest first, an earlier entrant first on a tie.
About 8 min (the Dance). usage: run.sh contest_theme.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import contest_dance as cd  # noqa: E402
import contest_stage as cs  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from script_commands import words  # noqa: E402

LCRNG, DRAW, HELPER = 0x021BFB14, 0x0201D2E8, 0x02094828
ROW_AT, ROW, DESIGNS_AT, THEMES = 0x10, 0x30, 0x22, 12
THEME, DRESS_RECORDS, ORDER = 0x122, 0xF8, 0x172
JUDGES, JUDGE, SPECIAL, SPECIAL_PLACE = 0xD0, 8, 0x11E, 1
MASK, ENTRIES, BACKDROP = 0x40, 0x44, 0x94
DESIGN, COUNT, DESIGN_BACKDROP = 0x54, 0x50, 0x52
SETS = (2, 3, 4, 0, 1, 5, 6, 7, 8)
OUT = 0x40E0
MAIN_RAM, MAIN_RAM_SIZE = 0x02000000, 0x400000


def theme_of(rank: int, r: int) -> int:
    return r % THEMES if rank >= 3 else SETS[r % (3 * (rank + 1))]


def members(rom_path: str) -> list[bytes]:
    rom = Rom(Path(rom_path).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    narc = Narc(rom.file(ids["contest/data/contest_data.narc"]))
    return [narc.member(i) for i in range(len(narc.entries))]


def set_up(nds: Nds, rank: int, poke) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patch = words(250, rank, 0, 0, 0, 272, OUT, OUT + 1, OUT + 2, OUT + 3, 251, 0, 76, 0x8004, 0, 2)
    log = {"draws": []}

    def on250(a, n):
        if poke is not None:
            nds.write(LCRNG, poke.to_bytes(4, "little"))
        log["armed"] = True

    def on_draw(a, n):
        if log.get("armed") and "work" not in log:
            log["draws"].append(nds.u32(LCRNG))

    def on_helper(a, n):
        if "work" in log:
            return
        w = log["work"] = nds.register("r0")
        log["theme"] = nds.u8(w + THEME)
        log["special"] = nds.u8(w + SPECIAL)
        log["judges"] = [nds.read(w + JUDGES + JUDGE * j, JUDGE) for j in range(3)]
        log["rows"] = [nds.read(w + ROW_AT + ROW * k, ROW) for k in range(4)]
        log["records"] = [nds.read(nds.u32(w + DRESS_RECORDS + 4 * k), 0x98) for k in range(4)]

    hooks = {sc.handler(nds, 73): lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, patch),
             sc.handler(nds, 250): on250, DRAW: on_draw, HELPER: on_helper,
             sc.CRY: lambda a, n: log.setdefault("cry", True)}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(900):
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in log:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return log


def first_draw(word: int) -> int:
    return ((word * 0x41C64E6D + 0x6073) & 0xFFFFFFFF) >> 16


def judge_lists(data: list[bytes], category: int, tag: int) -> tuple[list[bytes], list[bytes]]:
    """Member 1's judges with the tag: those whose 2-bit field for the category is 1, and those where it is 2 or 3."""
    a, b = [], []
    for i in range(0, len(data[1]) - JUDGE + 1, JUDGE):
        rec = data[1][i:i + JUDGE]
        bits = struct.unpack_from("<H", rec, 4)[0]
        if bits >> 10 & 3 != tag:
            continue
        field = bits >> 2 * category & 3
        (a if field == 1 else b if field else []).append(rec)
    return a, b


def design_of(data: list[bytes], row: bytes, theme: int) -> bytes:
    d = row[DESIGNS_AT + theme]
    return data[2][DESIGN * d:DESIGN * (d + 1)]


def dress_up(data: list[bytes], design: bytes, theme: int) -> int:
    return sum(data[3 + theme][design[4 * i]] for i in range(design[COUNT]))


def find_work(nds: Nds, rows: bytes) -> list[int]:
    ram = nds.read(MAIN_RAM, MAIN_RAM_SIZE)
    found, at = [], ram.find(rows)
    while at >= 0:
        found.append(MAIN_RAM + at - ROW_AT - ROW)
        at = ram.find(rows, at + 1)
    return found


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    data = members(sys.argv[1])
    table = [data[0][i:i + ROW] for i in range(0, len(data[0]), ROW)]
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print("ok  " if ok else "FAIL", what, flush=True)

    for rank, poke in ((0, None), (1, 0x12345678), (2, 0xDEADBEEF), (3, None), (3, 0x0BADF00D), (1, None)):
        log = set_up(nds, rank, poke)
        if "work" not in log or not log["draws"]:
            check(False, f"rank {rank}: 272 or 250's draws not seen")
            continue
        r, theme = first_draw(log["draws"][0]), log["theme"]
        r2 = first_draw(log["draws"][1])
        hits = [(a, b) for tag in range(4) for a, b in [judge_lists(data, 0, tag)] if len(a) >= 2 and b
                and log["judges"] == [a[0], b[r2 % len(b)], a[1]]]
        check(log["special"] == SPECIAL_PLACE and len(hits) == 1,
              f"rank {rank}: special judge's place {log['special']}, judges A[0], B[r' % |B|], A[1] for one tag")
        check(theme == theme_of(rank, r), f"rank {rank}: r {r:#06x}, theme {theme}, predicted {theme_of(rank, r)}")
        for k in range(1, 4):
            row, rec = log["rows"][k], log["records"][k]
            design = design_of(data, row, theme)
            count = design[COUNT]
            entries = [rec[ENTRIES + 4 * i:ENTRIES + 4 * i + 3] for i in range(count)]
            mask = struct.unpack_from("<I", rec, MASK)[0]
            check(row in table and entries == [design[4 * i:4 * i + 3] for i in range(count)]
                  and mask == (1 << count) - 1 and rec[BACKDROP] == design[DESIGN_BACKDROP],
                  f"rank {rank} entrant {k}: design {row[DESIGNS_AT + theme]}, {count} accessories, mask {mask:#x}")

    # 2: the Dance's state. Its computers' rows are found in memory; the player's row (k 0) is not a record.
    cd.saved(nds)
    nds.load(str(cd.SAVED))
    works = []
    for row in table:
        for w in find_work(nds, row):
            rows = [nds.read(w + ROW_AT + ROW * k, ROW) for k in range(1, 4)]
            if all(x in table for x in rows) and nds.u8(w + THEME) < THEMES:
                works.append(w)
    works = sorted(set(works))
    check(len(works) == 1, f"the work found at {[hex(w) for w in works]}")
    if len(works) != 1:
        return 1
    w = works[0]
    theme = nds.u8(w + THEME)
    values = [nds.u16(w + cs.RECORDS + cs.RECORD * k + cs.DRESS_UP) for k in range(4)]
    conditions = [nds.u16(w + cs.RECORDS + cs.RECORD * k + cs.CONDITION) for k in range(4)]
    for k in range(1, 4):
        row = nds.read(w + ROW_AT + ROW * k, ROW)
        want = dress_up(data, design_of(data, row, theme), theme)
        check(values[k] == want, f"theme {theme} entrant {k}: dress-up {values[k]}, predicted {want}")
    before = list(nds.read(w + ORDER, 4))
    check(before == [0, 1, 2, 3], f"Acting's order as the Dance starts {before}")
    *_, scores = cd.dance(nds)
    visual = [cs.visual_score(c, d) for c, d in zip(conditions, values)]
    after = list(nds.read(w + ORDER, 4))
    want = sorted(range(4), key=lambda k: -(visual[k] + scores[k]))
    check(after == want, f"after the Dance {after}: Visual {visual} + Dance {scores} gives {want}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
