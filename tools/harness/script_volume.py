"""Command 643, a sound player's volume (script-commands/600-699.md, Command 643), from the house state of script_commands.py:
as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's 643 and a cry; the volume byte (+ 0x40) of
each sound player handle (the words at 0x021BDA90 + 4 × slot) is read as 73 starts and at the cry. Checked, each from
a fresh load:
- with no 643, slot 0 (the house's music, 1004) is at 125 at the cry;
- `643 1004 50`: slot 0 is at 50 at the cry, in 643's frame; `643 1004 200`: 127;
- `643 1030 50` (a sequence of the same player as the music): slot 0 at 50;
- `643 1500 50` (the talk sound, playing in slot 4): slot 4 at 50 and slot 0 at 125;
- `643 0x8004 50` with 0x8004 at 1004: slot 0 at 50.
About 1 min. usage: run.sh script_volume.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

HANDLES = 0x021BDA90


def volumes(nds: Nds) -> list:
    return [nds.u8(nds.u32(HANDLES + 4 * s) + 0x40) if nds.u32(HANDLES + 4 * s) else None for s in range(8)]


def ran(nds: Nds, patch: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"log": []}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x8004, 1004) + patch + words(76, 25, 0, 2))

    def oncry(addr, size):
        got["log"].append(("cry", frame[0]))
        got["after"] = volumes(nds)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry,
             sc.handler(nds, 643): lambda a, n: got["log"].append(("643", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(20):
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
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    g = ran(nds, b"")
    check("no 643: the music at 125", g["after"][0] == 125, g)
    for name, patch, slot, want in (("643 1004 50", words(643, 1004, 50), 0, 50),
                                    ("643 1004 200", words(643, 1004, 200), 0, 127),
                                    ("643 1030 50", words(643, 1030, 50), 0, 50),
                                    ("643 0x8004 50", words(643, 0x8004, 50), 0, 50)):
        g = ran(nds, patch)
        frames = {e[1] for e in g["log"]}
        check(name, g["after"][slot] == want and len(frames) == 1, g)
    g = ran(nds, words(643, 1500, 50))
    check("643 1500 50: the talk sound's player", g["after"][4] == 50 and g["after"][0] == 125, g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
