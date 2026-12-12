"""Commands 742, 748 and 749 (script-commands/700-799.md, Commands 742, 748 and 749), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `40 0x8004 G`,
`742 0xFF 0x8004 0x800C`, `41 0x8003 0x800C`, a cry of 0x800C, `748 21 1 0x8003 0x800C`, a cry of 0x8003, `749` and a
cry of 1. Keys are pressed 2 frames from 742's frame + 30, 10 frames apart. The list's row adder (0x021F7F2C, r1 the
row's entry), the cost window's routine (0x021DD250, r1 and r2 its tile) and its freeing (0x021DD3A8) are watched,
and overlay 5's table at 0x02200CE4 (38 rows of 12 bytes: u16 move, four u8 costs, two bytes, u32 group) is read.
Checked, each from a fresh load:
- the table: 38 rows, groups 0, 1 and 2 holding 13, 17 and 8 moves; 291 costs 2, 4, 2, 0 and 189 4, 4, 0, 0;
- 742 lists group G's moves in the table's order and then entry 5 (of bank 361), for each group;
- A on the first row gives its move (291 in group 0, 189 in group 1), down and A the second (210), and B 0xFFFE; the
  cry comes 5 frames after A pressed at 742 + 30;
- 748 calls the cost window at (21, 1) in its frame, and the next command runs 7 frames later; 749 frees it and the
  next command runs in its frame.
The explainer named the routines and the table. About 1 min. usage: run.sh script_tutor_list.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ROW, COSTS, FREE = 0x021F7F2C, 0x021DD250, 0x021DD3A8
TABLE, ROWS, ROW_BYTES = 0x02200CE4, 38, 12
LAST_ROW = 5
LIST, WINDOW, CLOSE = 742, 748, 749


def script(group: int) -> bytes:
    return (words(40, 0x8004, group, LIST, 0xFF, 0x8004, 0x800C, 41, 0x8003, 0x800C, 76, 0x800C, 0, WINDOW) +
            bytes([21, 1]) + words(0x8003, 0x800C, 76, 0x8003, 0, CLOSE, 76, 1, 0, 2))


def ran(nds: Nds, group: int, keys: list[str]) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    log, frame = [], [0]

    def on73(a, n):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script(group))

    hooks = {sc.handler(nds, 73): on73,
             ROW: lambda a, n: log.append(("row", frame[0], nds.register("r1"))),
             COSTS: lambda a, n: log.append(("costs", frame[0], (nds.register("r1"), nds.register("r2")))),
             FREE: lambda a, n: log.append(("free", frame[0], 0)),
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0"))),
             sc.handler(nds, LIST): lambda a, n: log.append(("742", frame[0], 0)),
             sc.handler(nds, WINDOW): lambda a, n: log.append(("748", frame[0], 0)),
             sc.handler(nds, CLOSE): lambda a, n: log.append(("749", frame[0], 0))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(200):
        frame[0] = f
        if f == 4:
            nds.hold()
        start = next((e[1] for e in log if e[0] == "742"), None)
        if start is not None:
            for i, key in enumerate(keys):
                if f == start + 30 + 10 * i:
                    nds.hold(key)
                if f == start + 32 + 10 * i:
                    nds.hold()
        nds.run(1)
        if sum(e[0] == "cry" for e in log) >= 3:
            break
    table = [struct.unpack_from("<H4B2xI", nds.read(TABLE + ROW_BYTES * i, ROW_BYTES)) for i in range(ROWS)]
    for a in hooks:
        nds.hook("exec", a, None)
    first = {k: next((e for e in log if e[0] == k), None) for k in ("742", "748", "749", "costs", "free")}
    cries = [e for e in log if e[0] == "cry"]
    return {"rows": [e[2] for e in log if e[0] == "row"], "cries": cries, "first": first, "table": table,
            "press": first["742"][1] + 30 if first["742"] else None}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    g = ran(nds, 0, ["a"])
    table = g["table"]
    groups = [[t[0] for t in table if t[5] == k] for k in range(3)]
    costs = {t[0]: t[1:5] for t in table}
    check("the table: 13, 17 and 8 moves; 291 and 189's costs", [len(x) for x in groups] == [13, 17, 8] and
          costs.get(291) == (2, 4, 2, 0) and costs.get(189) == (4, 4, 0, 0), ([len(x) for x in groups],
          costs.get(291), costs.get(189)))
    rows = [g["rows"], ran(nds, 1, ["a"])["rows"], ran(nds, 2, ["a"])["rows"]]
    check("742 lists the group's moves, then entry 5", rows == [x + [LAST_ROW] for x in groups],
          [len(r) for r in rows])
    answers = [ran(nds, 0, ["a"]), ran(nds, 1, ["a"]), ran(nds, 0, ["down", "a"]), ran(nds, 2, ["b"])]
    got = [a["cries"][0][2] if a["cries"] else None for a in answers]
    check("A gives the row's move, B 0xFFFE", got == [291, 189, 210, 0xFFFE], got)
    check("the cry 5 frames after A at 742 + 30", g["cries"][0][1] - g["press"] == 5 if g["cries"] else False,
          (g["press"], g["cries"][:1]))
    f = g["first"]
    timing = (f["costs"][2], f["costs"][1] - f["748"][1], g["cries"][1][1] - f["748"][1], f["free"][1] - f["749"][1],
              g["cries"][2][1] - f["749"][1]) if all(f.values()) and len(g["cries"]) >= 3 else None
    check("748 draws at (21, 1) and holds 7 frames; 749 frees at once", timing == ((21, 1), 0, 7, 0, 0), timing)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
