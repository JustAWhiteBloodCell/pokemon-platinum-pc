"""Commands 98 and 99, a person's own movement paused (script-commands/000-099.md, Commands 98 and 99), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's commands, a cry and 2.
The test-bed person's record's first word (script_commands.HER_RECORD) is read as the cry comes. Checked, each from a fresh load:
- as found bit 0x40 is clear; `98 0` sets it and changes no other bit of the word; `98 0` then `99 0` clears it
  again; each goes on in its frame;
- `98 77` (no one has id 77): the cry still comes in the script's frame and her word is as found.
About 30 s. usage: run.sh script_pause.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

HER, PAUSED = sc.HER_RECORD, 0x40


def ran(nds: Nds, patch: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        got["before"] = nds.u32(HER)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def oncry(addr, size):
        got.setdefault("cry", frame[0])
        got["word"] = nds.u32(HER)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry}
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

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: { {k: hex(v) if k != 'cry' else v for k, v in got.items()} }",
              flush=True)

    g = ran(nds, words(98, 0))
    check("98 sets 0x40", not g["before"] & PAUSED and g["word"] == g["before"] | PAUSED and g["cry"] == 1, g)
    g = ran(nds, words(98, 0, 99, 0))
    check("99 clears it", g["word"] == g["before"] and g["cry"] == 1, g)
    g = ran(nds, words(98, 77))
    check("98 on no one", g["word"] == g["before"] and g.get("cry") == 1, g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
