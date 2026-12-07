"""The A press that starts a field move's script from the tile the player faces (field-movement.md, Facing a field
move's tile), from the house state of script_commands.py: as the test-bed script's 73 starts, a party of one is written
to save section 2 as in script_fit.py (species 387, HP 20, read unencrypted; its first move at slot +0x28), the badge
byte (block 0 + 0x82) is set, and the test-bed script after 73 rewritten to a warp (190) and 2, with 192 before the 2
in one case. A is pressed from frame 300 to 304; which script starts is told by its first message (44), of bank 381:
Surf's are 12-14, Rock Climb's 18-21, Waterfall's 22-24. Checked, each from a fresh load, within 300 frames:
- Twinleaf (zone 411) at (108, 890) facing down at water (behaviour 0x10): with badge bit 3 and move 57, message 12
  (script 10004); without bit 3 (badges 0xF7), or with move 33 in place of 57, no script; surfing already
  (192 run first, at (108, 891) facing water), no script; facing left at land, no script;
- climb walls: zone 132 at (691, 617) facing up at behaviour 0x4B, and zone 336 at (692, 781) facing left at 0x4C,
  message 20 (script 10003), with no badge and no move 431 in the party;
- the waterfall: zone 172 at (843, 570) on water, facing up at behaviour 0x13, message 24 (script 10006),
  with no badge and not surfing.
About 20 s. usage: run.sh field_facing.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SLOT = 0xEC
BADGES = 0x0227E232


def started(nds: Nds, warp: tuple, badges: int, move: int, surf=False) -> int | None:
    """The message of the first 44 after A is pressed, or None if no script shows one."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 2)
    looked, rewritten = [], []  # the second: the test-bed script's 73 is done

    def on73(addr, size):
        if rewritten:
            return
        rewritten.append(1)
        nds.w32(section, 6)
        nds.w32(section + 4, 1)
        nds.write(section + 8, bytes(SLOT))
        nds.w16(section + 8 + 4, 1)
        nds.w16(section + 8 + 8, 387)
        nds.w16(section + 8 + 0x28, move)
        nds.w16(section + 8 + 0x8E, 20)
        nds.write(BADGES, bytes([badges]))
        patch = words(190, *warp) + (words(192, 0) if surf else b"") + words(2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def on44(addr, size):
        looked.append(nds.read(nds.u32(nds.register("r0") + 8), 1)[0])

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 44): on44}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(296)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(100)
    for a in hooks:
        nds.hook("exec", a, None)
    return looked[0] if looked else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    pond = (411, 0, 108, 890, 1)
    cases = [
        ("water, badge 3, Surf", (pond, 0x08, 57), 12),
        ("water, no badge 3", (pond, 0xF7, 57), None),
        ("water, no Surf", (pond, 0x08, 33), None),
        ("water, surfing", (pond, 0x08, 57, True), None),
        ("land", ((411, 0, 108, 890, 2), 0x08, 57), None),
        ("climb wall 0x4B facing up", ((132, 0, 691, 617, 0), 0, 33), 20),
        ("climb wall 0x4C facing left", ((336, 0, 692, 781, 2), 0, 33), 20),
        ("waterfall", ((172, 0, 843, 570, 0), 0, 33), 24),
    ]
    results = []
    for name, args, want in cases:
        got = started(nds, *args)
        results.append(got == want)
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {got}", flush=True)
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
