"""Command 337, both screens blank (script-commands/300-399.md, Command 337), from the house state of script_commands.py: as the
test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's commands, a cry (76 25 0) and 2. The display
registers are read each frame: DISPCNT of both engines (bit 13, window 0 on), WININ and WINOUT of the main engine,
WIN0H, and the backdrop (palette entry 0) of both. Checked, each from a fresh load:
- with `1` (no 337) nothing changes;
- `337`: the cry comes in its frame; the next frame both engines have window 0 on, WININ is 0x3F, WINOUT 0x20,
  WIN0H 0 and both backdrops black, and it stays so for the 300 frames run;
- `337` then a fade out and in (188 6 1 0 0, 189, 188 6 1 1 0, 189): window 0 is off on both engines and WININ and
  WINOUT are 0 the next frame, and stay so.
About 1 min. usage: run.sh script_blank.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

WINDOW0 = 1 << 13


def registers(nds: Nds) -> tuple:
    return (bool(nds.u32(0x04000000) & WINDOW0), bool(nds.u32(0x04001000) & WINDOW0), nds.u16(0x04000048),
            nds.u16(0x0400004A), nds.u16(0x04000040), nds.u16(0x05000000), nds.u16(0x05000400))


def ran(nds: Nds, patch: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"seen": set()}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(300):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if f == 1:
            got["first"] = registers(nds)
        if f >= 2:
            got["seen"].add(registers(nds))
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

    shown = (False, False, 0x20, 0x3F, 0, 0, 0)
    g = ran(nds, words(1))
    check("no 337", g["seen"] == {shown}, g)
    g = ran(nds, words(337))
    check("337 blanks", g["cry"] == 1 and g["first"] == shown and g["seen"] == {(True, True, 0x3F, 0x20, 0, 0, 0)}, g)
    g = ran(nds, words(337, 188, 6, 1, 0, 0, 189, 188, 6, 1, 1, 0, 189))
    check("337 then fades", g["seen"] == {(False, False, 0, 0, 0, 0, 0)}, g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
