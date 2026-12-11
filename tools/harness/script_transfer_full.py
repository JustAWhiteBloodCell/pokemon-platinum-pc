"""Command 596, whether all 6 entries of save section 32 hold a Pokémon (script-commands/500-599.md, Command 596), from the house
state of script_commands.py: as the test-bed script's 73 starts, the first N of section 32's 6 entries of 0xEC bytes
are overwritten with party member 0 of the white-out state (whiteout-center.dst, block 0 + 0xA0), and the script after
73 is rewritten to `40 0x800C 7`, `596 0x800C` and a cry of 0x800C. Section n lies at the save (block 0 - 0x14) + 0x14 +
the word at save + 0x2002C + 16 x n. Checked, each from a fresh load:
- with 0 and 5 entries written the variable gets 0, with 6 it gets 1;
- the cry comes in 73's frame.
The explainer named the routine and the section. About 1 min. usage: run.sh script_transfer_full.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
SAVE, PARTY = BLOCK0 - 0x14, BLOCK0 + 0xA0
SECTION, ENTRY, ENTRIES = 32, 0xEC, 6
FULL, SET_NUMBER, CRY, ANSWER = 596, 40, 76, 0x800C
WITH_PARTY = ROOT / ".harness/states/whiteout-center.dst"


def ran(nds: Nds, member: bytes, filled: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            base = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION)
            for k in range(filled):
                nds.write(base + k * ENTRY, member)
            got["at"] = frame[0]
            run = words(SET_NUMBER, ANSWER, 7, FULL, ANSWER, CRY, ANSWER, 0, 2)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        if "cry" in got:
            break
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    if not WITH_PARTY.exists():
        print(f"{WITH_PARTY} is missing: it is made by the white-out runs (battle.md, Losing)")
        return 1
    nds.load(str(WITH_PARTY))
    member = nds.read(PARTY, ENTRY)
    failed = 0
    for filled, answer in ((0, 0), (5, 0), (6, 1)):
        got = ran(nds, member, filled)
        ok = got.get("cry") == (got.get("at"), answer)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {filled} entries written: {answer} in 73's frame" + ("" if ok else f": {got}"),
              flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
