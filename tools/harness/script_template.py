"""Command 390, moving a person's event template (script-commands/300-399.md, Command 390), from the house state of
script_commands.py: as the test-bed script's 73 starts, the zone's person templates are found through the script context
(+0x80, the field system; its +0x14, the event data: +4 the person count, +0x14 the templates, 0x20 bytes each) and her
script after 73 rewritten to `390 id x z` and a cry. Checked, each from a fresh load, as the cry comes:
- on the test-bed person's id (0) with the test-bed person's tile x + 2 and z + 1: the test-bed person's template's +0x18 and +0x1A become those, nothing else of the event
  data's templates changes, and her live record (+0x64, +0x6C, +0x70, +0x78) does not move;
- the operands may be variables (0x8004 holding the new x);
- an id with no template changes no template;
- the cry comes in 390's frame.
About 1 min. usage: run.sh script_template.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FIELD = 0x80


def moved(nds: Nds, who: int, through_variable=False) -> tuple:
    """Before and after `390 who x+2 z+1`: the templates' bytes, her live (+0x64, +0x6C, +0x70, +0x78), her tile x and
    z from her record, and the frames from 390 to the cry (None: no cry)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen, where = [0], [], [], []

    def read():
        events = where[0]
        count, first = nds.u32(events + 4), nds.u32(events + 0x14)
        return (nds.read(first, 0x20 * count), tuple(nds.u32(sc.HER_RECORD + o) for o in (0x64, 0x6C, 0x70, 0x78)))

    def on73(addr, size):
        where.append(nds.u32(nds.u32(nds.register("r0") + FIELD) + 0x14))
        seen.append(read())
        _, (x, z, _, _) = seen[0]
        if through_variable:
            patch = words(40, 0x8004, x + 2) + words(390, who, 0x8004, z + 1)
        else:
            patch = words(390, who, x + 2, z + 1)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if len(seen) == 1:
            seen.append(read())

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 390): lambda a, n: log.append(("390", frame[0])),
             sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(60):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if len(seen) == 2:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((f for k, f in log if k == "390"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return (*seen, None if None in (start, cry) else cry - start)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for who, through in ((0, False), (0, True), (0x7E, False)):
        name = f"390 on {who:#x}{' through a variable' if through else ''}"
        got = moved(nds, who, through)
        if len(got) < 3:
            check(name, False, [g if not isinstance(g, tuple) else (g[0].hex(), g[1]) for g in got])
            continue
        (templates, live), (after, live_after), frames = got
        x, z = live[0], live[1]
        mine = next((i for i in range(len(templates) // 0x20)
                     if int.from_bytes(templates[0x20 * i:0x20 * i + 2], "little") == who), None)
        expected = bytearray(templates)
        if mine is not None:
            expected[0x20 * mine + 0x18:0x20 * mine + 0x1C] = (x + 2).to_bytes(2, "little") + (z + 1).to_bytes(2, "little")
        ok = bytes(expected) == after and live == live_after and frames == 0 and (mine is not None) == (who == 0)
        check(name, ok, (f"template {mine}", templates.hex(), after.hex(), live, live_after, f"{frames} frames"))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
