"""Commands 709, 721, 725 and 732 (script-commands/700-799.md, Commands 709 and 721, Commands 725 and 732), from the
house state of script_commands.py: as the
test-bed script's 73 starts, every byte of save section 23 is set to 0xFF, the save's blocks are read, and the script
after 73 is rewritten to `40 0x8004 0x77`, the command and a cry; at the cry the blocks are read again. A run with no
command between changes nothing in the blocks. Checked, each from a fresh load:
- 709 A B (A 0-2, B 0 or 1) zeroes Battle Frontier records 0x0B + 8A + 4B and 0x0D + 8A + 4B (the Factory's last
  streak and trades for A and B) and clears bit A + 4B of section 23 + 0x1618, and changes no other byte;
- 721 A (A 0-2) zeroes record 0x23 + 12A (the Hall's last streak) and clears bit A of section 23 + 0x161C, and
  changes no other byte;
- 725 A (A 0-2) zeroes records 0x47 + 8A and 0x48 + 8A (the Castle's last streak and points), sets records
  0x4B + 8A, 0x4C + 8A and 0x4D + 8A to 1, and clears bit A of section 23 + 0x1620;
- 732 A (A 0-2) zeroes record 0x5F + 2A (the Arcade's last streak) and clears bit A of section 23 + 0x1624;
- each goes on in its own frame (the cry comes in the command's frame);
- with A 3 none reaches the cry in 60 frames (709 and 721 with the section at 0xFF, 0 or 1).
Record id n is the u16 at section 23 + 2n (saves.md). The explainer named the routines. About 6 min.
usage: run.sh script_frontier_clear.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
BLOCKS = SAVE + 0x14
SECTION = 23
SPAN = 0x20000  # both blocks
FACTORY_BITS, HALL_BITS, CASTLE_BITS, ARCADE_BITS = 0x1618, 0x161C, 0x1620, 0x1624
FRAMES = 60


def run(nds: Nds, patch: bytes, fill=0xFF):
    """The bytes of the blocks that changed from 73 to the cry, as offsets from section 23, and the frames from the
    command to the cry; None if the cry did not come."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, snap = [0], [], {}
    section = BLOCKS + nds.u32(SAVE + 0x2002C + 16 * SECTION)
    size = nds.u32(SAVE + 0x20028 + 16 * SECTION)
    command = int.from_bytes(patch[:2], "little")

    def on73(addr, n):
        nds.write(section, bytes([fill]) * size)
        prefix = words(40, 0x8004, 0x77)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, prefix + patch + words(76, 0x8004, 0, 2))
        snap["before"] = nds.read(BLOCKS, SPAN)

    def oncry(addr, n):
        if "after" not in snap:
            snap["after"] = nds.read(BLOCKS, SPAN)
            log.append(("cry", frame[0]))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry}
    if command != 40:
        hooks[sc.handler(nds, command)] = lambda a, n: log.append(("command", frame[0]))
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "after" in snap:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    if "after" not in snap:
        return None
    base = section - BLOCKS
    before, after = snap["before"], snap["after"]
    changed = {i - base: after[i] for i in range(SPAN) if before[i] != after[i]}
    start = next((e[1] for e in log if e[0] == "command"), None)
    cry = next(e[1] for e in log if e[0] == "cry")
    return changed, (cry - start if start is not None else None)


def record(n: int, value=0) -> dict:
    return {2 * n: value & 0xFF, 2 * n + 1: value >> 8}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}")
        failed += not ok

    control = run(nds, words(40, 0x8004, 0x77))
    check("nothing between: no change", control is not None and control[0] == {}, control and control[0])
    for a in range(3):
        for b in (0, 1):
            want = record(0x0B + 8 * a + 4 * b) | record(0x0D + 8 * a + 4 * b)
            want[FACTORY_BITS] = 0xFF & ~(1 << (a + 4 * b))
            got = run(nds, words(709, a, b))
            check(f"709 {a} {b}", got == (want, 0), got)
    for a in range(3):
        want = record(0x23 + 12 * a)
        want[HALL_BITS] = 0xFF & ~(1 << a)
        got = run(nds, words(721, a))
        check(f"721 {a}", got == (want, 0), got)
    for a in range(3):
        want = record(0x47 + 8 * a) | record(0x48 + 8 * a)
        for n in (0x4B, 0x4C, 0x4D):
            want |= record(n + 8 * a, 1)
        want[CASTLE_BITS] = 0xFF & ~(1 << a)
        got = run(nds, words(725, a))
        check(f"725 {a}", got == (want, 0), got)
        want = record(0x5F + 2 * a)
        want[ARCADE_BITS] = 0xFF & ~(1 << a)
        got = run(nds, words(732, a))
        check(f"732 {a}", got == (want, 0), got)
    check("725 3: no cry", run(nds, words(725, 3)) is None, "")
    check("732 3: no cry", run(nds, words(732, 3)) is None, "")
    for fill in (0xFF, 0, 1):
        check(f"709 3 0 with {fill:#x}: no cry", run(nds, words(709, 3, 0), fill) is None, "")
        check(f"721 3 with {fill:#x}: no cry", run(nds, words(721, 3), fill) is None, "")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
