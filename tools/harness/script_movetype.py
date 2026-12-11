"""Command 109, a person's movement code (script-commands/100-199.md, Command 109), from the house state of script_commands.py:
as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's commands, then a cry (76 25 0) and 2. Her
record (script_commands.HER_RECORD) is read at the cry and its +0x14 (the movement code) and +0x28 (the facing)
compared. Checked, each from a fresh load:
- `109 0 14` to `109 0 17`: +0x14 is the code and she faces up, down, left, right by the end of the 109's frame;
  the cry comes in the same frame (109 does not wait);
- `109 0 48`: +0x14 is 48 and her facing is as it was;
- `109 0x8004 0x8005` with 0 and 16 in them: the id is a value, the code is written as it stands (0x8005);
- `109 77 14` (no one has id 77): no cry in 40 frames.
About 1 min. usage: run.sh script_movetype.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

HER = sc.HER_RECORD


def ran(nds: Nds, patch: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        got["73"] = frame[0]
        got["facing"] = nds.u32(HER + 0x28)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def oncry(addr, size):
        got.setdefault("cry", frame[0])

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry,
             sc.handler(nds, 109): lambda a, n: got.setdefault("109", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if f == got.get("cry"):
            got["code"], got["faced"] = struct.unpack_from("<H", nds.read(HER + 0x14, 2))[0], nds.u32(HER + 0x28)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for code in range(14, 18):
        g = ran(nds, words(109, 0, code))
        check(f"109 0 {code}", (g.get("code"), g.get("faced")) == (code, code - 14) and g.get("cry") == g.get("109"), g)
    g = ran(nds, words(109, 0, 48))
    check("109 0 48", g.get("code") == 48 and g.get("faced") == g.get("facing"), g)
    g = ran(nds, words(40, 0x8004, 0, 40, 0x8005, 16, 109, 0x8004, 0x8005))
    check("109 on variables", (g.get("code"), g.get("faced")) == (0x8005, g.get("facing")), g)
    g = ran(nds, words(109, 77, 14))
    check("109 77 14: no cry", "109" in g and "cry" not in g, g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
