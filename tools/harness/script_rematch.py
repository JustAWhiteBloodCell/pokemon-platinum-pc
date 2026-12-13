"""Command 155 (script-commands/100-199.md, Command 155), from the house state of script_commands.py: as the
test-bed script's 73 starts, the talked-to person's record + 0x14 (her movement code) and event flags are set, and
the script after 73 is rewritten to `155 T 0x800C`, a cry of 0x800C and 2; the cry's species is the value.
Overlay 5's rematch table (0x021F8E48, 240 rows of six u16) is read from RAM. Checked, each from a fresh load:
- a movement code other than 0x31 gives 0;
- with 0x31, trainer 0x15 (row 0x15, 0x273, 0x274, 0xFFFF, 0x275, 0) gives: the trainer with no flags set (level 1's
  gate 0x97F unset steps back to word 0); 0x273 with gate 0x97F; 0x274 with 0x273 beaten (flag 1360 + 0x273) and
  gates 0x97F and 0x980; 0x273 with 0x273 beaten and gate 0x980 unset (the step back); 0x275 with 0x273 and 0x274
  beaten and gates 1-4 (word 3, 0xFFFF, passed over);
- a trainer with no row gives 0, all in the command's frame.
The explainer named the routine, the table and the flags. About 1 min. usage: run.sh script_rematch.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FLAGS = sc.BLOCK + 0x240  # flag n at bit n % 8 of FLAGS + n / 8
TABLE, ROWS = 0x021F8E48, 240
REMATCH_CODE = 0x31
BEATEN = 1360  # flag BEATEN + trainer: the trainer was beaten
GATES = [0x97F, 0x980, 0x981, 0x982, 0x983]


def ran(nds: Nds, trainer: int, code: int, flags=()) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(a, n):
        nds.w32(sc.HER_RECORD + 0x14, code)
        for f in flags:
            at = FLAGS + f // 8
            nds.write(at, bytes([nds.read(at, 1)[0] | 1 << f % 8]))
        got["table"] = nds.read(TABLE, ROWS * 12)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(155, trainer, 0x800C, 76, 0x800C, 0, 2))

    def on155(a, n):
        got.setdefault("at", frame[0])

    def oncry(a, n):
        if "cry" not in got:
            got["cry"] = frame[0]
            got["value"] = nds.register("r0")

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 155): on155, sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(20):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    first = ran(nds, 0x15, 0)
    rows = [struct.unpack_from("<6H", first["table"], 12 * i) for i in range(ROWS)]
    row = next((r for r in rows if r[0] == 0x15), None)
    check("the table's row for 0x15", row, (0x15, 0x273, 0x274, 0xFFFF, 0x275, 0))
    check("not 0x31", (first.get("value"), first.get("cry", 0) - first.get("at", 0)), (0, 0))
    cases = [
        ("0x31, no flags", (), 0x15),
        ("gate 1", (GATES[0],), 0x273),
        ("0x273 beaten, gates 1-2", (BEATEN + 0x273, GATES[0], GATES[1]), 0x274),
        ("0x273 beaten, gate 1 only", (BEATEN + 0x273, GATES[0]), 0x273),
        ("0x273, 0x274 beaten, gates 1-4", (BEATEN + 0x273, BEATEN + 0x274) + tuple(GATES[:4]), 0x275),
        ("0x273, 0x274 beaten, gates 1-3", (BEATEN + 0x273, BEATEN + 0x274) + tuple(GATES[:3]), 0x274),
    ]
    for name, flags, want in cases:
        g = ran(nds, 0x15, REMATCH_CODE, flags)
        check(name, (g.get("value"), g.get("cry", 0) - g.get("at", 0)), (want, 0))
    keys = {r[0] for r in rows}
    none = next(t for t in range(1, 900) if t not in keys)
    g = ran(nds, none, REMATCH_CODE)
    check(f"trainer {none}, no row", g.get("value"), 0)
    print("     rows:", sum(1 for r in rows if r[0]), "last", rows[-1])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
