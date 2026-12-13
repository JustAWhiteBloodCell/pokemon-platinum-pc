"""Commands 699, 733 and 533 (script-commands/600-699.md, Command 699; 700-799.md, Command 733; 500-599.md, Command
533), from the house state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is
rewritten to gifts (150) of the case's species at level 5, the case's command, a cry of 0x800C and 2. As the command
starts, bytes of a member's sections may be set (script_ribbons.py's setbytes) and saved variable 0x403A written.
Checked, each from a fresh load:
- `733 0x800C S` gives the first slot whose member is S and not an egg (B + 0x13 bit 6): Turtwig, Chimchar,
  Turtwig give 0 for 387 and 1 for 390, 2 for 387 with slot 0 an egg, and 0xFF for 1;
- `533` sets variable 0x403A to 0 from 0x1234;
- `699`, with no link, goes on three frames later, as 309;
- the others in their own frame.
The explainer named the routines. About 1 min. usage: run.sh script_small_a02.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_ribbons as sr  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TURTWIG, CHIMCHAR = 387, 390
VARIABLE_403A = sc.BLOCK + 2 * 0x3A


def ran(nds: Nds, command: int, asked: bytes, species=(), member=None, sets=()) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(a, n):
        gifts = b"".join(words(150, s, 5, 0, 0x800D) for s in species)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, gifts + asked + words(76, 0x800C, 0, 2))

    def oncommand(a, n):
        if "at" not in got:
            got["at"] = frame[0]
            if member is not None:
                sr.setbytes(nds, member, list(sets))
            nds.write(VARIABLE_403A, (0x1234).to_bytes(2, "little"))

    def oncry(a, n):
        if "cry" not in got:
            got["cry"] = frame[0]
            got["value"] = nds.register("r0")
            got["403A"] = nds.u16(VARIABLE_403A)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): oncommand, sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["frames"] = got.get("cry", -99) - got.get("at", 0)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    party = (TURTWIG, CHIMCHAR, TURTWIG)
    for s, egg, want in ((TURTWIG, False, 0), (CHIMCHAR, False, 1), (TURTWIG, True, 2), (1, False, 0xFF)):
        g = ran(nds, 733, words(733, 0x800C, s), party, 0 if egg else None, [("B", 0x13, 0x40)] if egg else [])
        check(f"733 {s}{', slot 0 an egg' if egg else ''}", (g.get("value"), g["frames"]), (want, 0))
    g = ran(nds, 533, words(533))
    check("533: 0x403A", (g.get("403A"), g["frames"]), (0, 0))
    g = ran(nds, 699, words(699))
    check("699: frames to the cry", g["frames"], 3)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
