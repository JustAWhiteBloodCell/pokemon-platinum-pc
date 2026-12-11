"""Command 222, the starter's species back from 0x4030 (script-commands/200-299.md, Command 222), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `40 0x4030 v`, `40 0x8004 77`,
`222 0x8004`, a cry of 0x8004 (76 0x8004 0) and 2, so the cry shows what 222 left. Checked, each from a fresh load:
- v 390 gives a cry of 390, v 393 393 and v 5 5: 222 copies the saved variable 0x4030 into its variable, whatever
  the value, and goes on in its frame.
About 30 s. usage: run.sh script_starterread.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402


def ran(nds: Nds, v: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(40, 0x4030, v, 40, 0x8004, 77, 222, 0x8004, 76, 0x8004, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(10):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for v in (390, 393, 5):
        g = ran(nds, v)
        ok = g.get("cry") == (1, v)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 0x4030 = {v}: {g}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
