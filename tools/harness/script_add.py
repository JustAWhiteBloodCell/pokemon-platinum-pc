"""Command 100, placing one person from the zone's templates (script-commands/100-199.md, Command 100), from the
house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed person's template (the zone's only person template, found as in
script_template.py) and the test-bed person's record are changed as each case says and the test-bed script after 73 rewritten to the case's
commands and a cry. The object records are 0x128 bytes each from the player's. Checked, each from a fresh load, as the
cry comes:
- `100 0`: a record free before (status bit 0x1 clear) is taken: +8 the test-bed person's id, +0x4C, +0x58, +0x64 the test-bed person's template's tile
  x, +0x54, +0x60, +0x6C its z, +0x70 x << 16 + 0x8000, +0x78 z << 16 + 0x8000, the facing +0x28 the test-bed person's template's
  (+0xC), and status bits 0x1 and 0x4 set; her own record does not move;
- `390 0 6 7` then `100 0`: the same at tile (6, 7);
- `100 0` twice: two such records;
- the test-bed person's template's flag (+8) set to 0x100 with flag 0x100 set: no record taken; with the flag clear: one;
- the test-bed person's template's script (+0xA) at 0xFFFF: no record taken; id 0x7E: no record taken;
- the test-bed person's record's status bit 0x02000000 set with +0x1C the zone (0x19C) and +0xC another zone: no record taken; the bit
  is cleared, +0xC becomes the zone, +0x20 the test-bed person's template's script and +0x1C its flag, and she does not move;
- the same with +0x1C another zone (0x19D): a record taken;
- `392 0 0x0F` then `100 0`: the test-bed person's template's +4 becomes 0x0F, the test-bed person's record's +0x14 stays, and the record taken has
  +0x14 0x0F;
- `393 0 2` then `100 0`: the test-bed person's record's facing (+0x24) stays, and the record taken has +0x24 2;
- the cry comes in the frame of the last 100.
About 2 min. usage: run.sh script_add.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FIELD, RECORD, RECORDS = 0x80, 0x128, 16
FLAGS = sc.BLOCK + 0x240
HIDDEN = 0x02000000


def added(nds: Nds, patch: bytes, template=(), flag=None, her_status=0, her_words=()) -> tuple:
    """After `patch` and a cry: the records free before and in use after, each as (index, id, tiles x at +0x4C,
    +0x58, +0x64, z at +0x54, +0x60, +0x6C, +0x70, +0x78, facing, status & 0x5); her status and tile (x, z) before and
    after; her template's tile; and the frames from the last command to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen = [0], [], []

    def status(i):
        return nds.u32(sc.PLAYER_RECORD + RECORD * i)

    def record(i):
        at = sc.PLAYER_RECORD + RECORD * i
        return (i, nds.u32(at + 8), *(nds.u32(at + o) for o in (0x4C, 0x58, 0x64, 0x54, 0x60, 0x6C, 0x70, 0x78, 0x28)),
                nds.u32(at) & 0x5, nds.u32(at + 0x14), nds.u32(at + 0x24))

    def her():
        return tuple(nds.u32(sc.HER_RECORD + o) for o in (0, 0x64, 0x6C, 0xC, 0x14, 0x1C, 0x20, 0x24))

    def on73(addr, size):
        events = nds.u32(nds.u32(nds.u32(nds.register("r0") + FIELD) + 0x14) + 0x14)
        for offset, value in template:
            nds.w16(events + offset, value)
        if flag is not None:
            at = FLAGS + 0x100 // 8
            nds.write(at, bytes([(nds.read(at, 1)[0] & ~1) | flag]))
        if her_status:
            nds.w32(sc.HER_RECORD, nds.u32(sc.HER_RECORD) | her_status)
        for offset, value in her_words:
            nds.w32(sc.HER_RECORD + offset, value)
        seen.append(([i for i in range(RECORDS) if not status(i) & 1], her(),
                     (nds.u16(events + 0x18), nds.u16(events + 0x1A))))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if len(seen) == 1:
            free = seen[0][0]
            seen.append(([record(i) for i in free if status(i) & 1], her()))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 100): lambda a, n: log.append(("100", frame[0])),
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
    last = max((f for k, f in log if k == "100"), default=None)
    cry = next((f for k, f in log if k == "cry"), None)
    if len(seen) < 2:
        return None
    (_, her_before, tile), (taken, her_after) = seen
    return taken, her_before, her_after, tile, None if None in (last, cry) else cry - last


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def placed_at(record, x, z):
        _, who, *tiles, px, pz, _, bits, _, _ = record
        return who == 0 and tiles == [x, x, x, z, z, z] and px == (x << 16) + 0x8000 and pz == (z << 16) + 0x8000 \
            and bits == 0x5

    got = added(nds, words(100, 0))
    taken, before, after, (x, z), frames = got
    facing_ok = len(taken) == 1 and taken[0][10] == 1
    check("100 0", len(taken) == 1 and placed_at(taken[0], x, z) and facing_ok and before[:3] == after[:3] and frames == 0,
          got)
    got = added(nds, words(390, 0, 6, 7) + words(100, 0))
    taken, before, after, _, frames = got
    check("390 0 6 7, then 100 0", len(taken) == 1 and placed_at(taken[0], 6, 7) and before[:3] == after[:3] and frames == 0,
          got)
    got = added(nds, words(100, 0) + words(100, 0))
    check("100 0 twice", len(got[0]) == 2 and all(placed_at(r, x, z) for r in got[0]) and got[4] == 0, got)
    got = added(nds, words(100, 0), template=((8, 0x100),), flag=1)
    check("her flag set", got[0] == [] and got[4] == 0, got)
    got = added(nds, words(100, 0), template=((8, 0x100),), flag=0)
    check("her flag clear", len(got[0]) == 1, got)
    got = added(nds, words(100, 0), template=((0xA, 0xFFFF),))
    check("the test-bed script 0xFFFF", got[0] == [] and got[4] == 0, got)
    got = added(nds, words(100, 0x7E))
    check("id 0x7E", got[0] == [] and got[4] == 0, got)
    got = added(nds, words(100, 0), her_status=HIDDEN, her_words=((0x1C, 0x19C), (0xC, 0x19D)))
    taken, before, after, _, frames = got
    ok = (taken == [] and before[0] & HIDDEN and after[0] == before[0] & ~HIDDEN and after[1:3] == before[1:3]
          and after[3] == 0x19C and after[5] == 0 and after[6] == 1 and frames == 0)
    check("her record taken back", bool(ok), got)
    got = added(nds, words(100, 0), her_status=HIDDEN, her_words=((0x1C, 0x19D),))
    check("her record of another zone", len(got[0]) == 1, got)
    got = added(nds, words(392, 0, 0x0F) + words(100, 0))
    taken, before, after, _, frames = got
    check("392 0 0x0F, then 100 0", len(taken) == 1 and taken[0][-2] == 0x0F and after[4] == before[4] and frames == 0,
          got)
    got = added(nds, words(393, 0, 2) + words(100, 0))
    taken, before, after, _, frames = got
    check("393 0 2, then 100 0", len(taken) == 1 and taken[0][-1] == 2 and after[7] == before[7] and frames == 0, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
