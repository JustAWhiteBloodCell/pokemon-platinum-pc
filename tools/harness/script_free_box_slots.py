"""Command 594, the PC's free box slots (script-commands/500-599.md, Command 594), from the house state of script_commands.py:
the test-bed script after 73 is rewritten to `150 387 5 0 0x800D` (a Pokémon for the party), `594 0x800C` and a cry
of 0x800C; as 594 starts, the party's first entry (its first 0x88 bytes, the boxed form) is copied into box slots.
The boxes lie at save section 37 + 4, 18 boxes of 0xFF0 bytes, each 30 slots of 0x88 bytes; section n lies at the
save (block 0 - 0x14) + 0x14 + the word at save + 0x2002C + 16 x n. Checked, each from a fresh load:
- no slot filled gives 540; slot 0 gives 539; slots 0, 31 and 539 give 537; slots 0 to 29 give 510.
The explainer named the routine and the section. About 1 min. usage: run.sh script_free_box_slots.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
PARTY, BOXES = 2, 37  # save sections
PARTY_FIRST, BOX_FIRST = 8, 4  # each section's first entry
BOX_SIZE, BOX_SLOTS, BOXED_SIZE, SLOTS = 0xFF0, 30, 0x88, 540
GIVE, FREE_BOX_SLOTS, CRY = 150, 594, 76
GIFT_SPECIES, GIFT_LEVEL, GIFT_TAKEN, ANSWER = 387, 5, 0x800D, 0x800C


def section(nds: Nds, n: int) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n)


def ran(nds: Nds, slots: list) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(addr, size):
        script = words(GIVE, GIFT_SPECIES, GIFT_LEVEL, 0, GIFT_TAKEN, FREE_BOX_SLOTS, ANSWER, CRY, ANSWER, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    def on594(addr, size):
        if "cmd" in got:
            return
        got["cmd"] = frame[0]
        boxed = nds.read(section(nds, PARTY) + PARTY_FIRST, BOXED_SIZE)
        for s in slots:
            nds.write(section(nds, BOXES) + BOX_FIRST + s // BOX_SLOTS * BOX_SIZE + s % BOX_SLOTS * BOXED_SIZE, boxed)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, FREE_BOX_SLOTS): on594,
             sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(16):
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
    for slots in ([], [0], [0, 31, SLOTS - 1], list(range(BOX_SLOTS))):
        got = ran(nds, slots)
        want = SLOTS - len(slots)
        ok = got.get("cry", (None, None))[1] == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {len(slots)} slots filled: {got} (want {want})", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
