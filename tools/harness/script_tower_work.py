"""The Battle Tower's work block (script-commands/400-499.md, Commands 474-478), from the house state of
script_commands.py, each case patched over the test-bed script as 73 starts:
- 475 0 B makes the block at field system + 0xAC: tag 0x12345678, mode B at + 0xF, party size by mode at + 0xE,
  battle 1 at + 0xC, the player's gender at + 0x11, party slots 0xFF at + 0x2A, trainer ids 0xFFFF at + 0x3E;
  section 23 + 0x8E0 holds mode B in bits 2-4 of its first byte, the rest cleared;
- 477 43 gives the mode, 477 100 then gives 0, 477 50 V then 51 gives V, 477 53 V gives party slot V (0xFF);
- 476 frees it: + 0xAC is 0 and 477 100 gives 1.
The explainer read the commands (tower-field-cmds.txt). About 1 min.
usage: run.sh script_tower_work.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
FIELD_SYSTEM, WORK = 0x80, 0xAC
TAG = 0x12345678
TOWER, MAKE, FREE, V = 477, 475, 476, 0x8004
MODE, NO_BLOCK, SET_PARTNER, PARTNER, SLOT = 43, 100, 50, 51, 53
PARTY_SIZE = {0: 3, 1: 4, 2: 2, 3: 2, 4: 3}


def section(nds: Nds, n: int) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n)


def ran(nds: Nds, patch: bytes) -> tuple[list, int]:
    """The cries' first arguments and the field system, after the patch."""
    got = {}

    def before(n: Nds):
        def on73(addr, size):
            got.setdefault("fs", n.u32(n.register("r0") + FIELD_SYSTEM))
        n.hook("exec", sc.handler(n, 73), on73)

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    at = sc.handler(nds, 73)
    nds.hook("exec", at, lambda a, n: (got.setdefault("fs", nds.u32(nds.register("r0") + FIELD_SYSTEM)),
                                       nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(2))))
    cry = []
    nds.hook("exec", sc.CRY, lambda a, n: cry.append(nds.register("r0")))
    nds.hold("a")
    for f in range(400):
        if f == 4:
            nds.hold()
        nds.run(1)
    nds.hook("exec", at, None)
    nds.hook("exec", sc.CRY, None)
    return cry, got["fs"]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}")
        failed += not ok

    for mode in (0, 1, 2):
        cries, fs = ran(nds, words(MAKE, 0, mode, TOWER, MODE, 0, V, 76, V, 0, TOWER, NO_BLOCK, 0, V, 76, V, 0,
                                   TOWER, SET_PARTNER, 3, V, TOWER, PARTNER, 0, V, 76, V, 0,
                                   TOWER, SLOT, 1, V, 76, V, 0))
        w = nds.u32(fs + WORK)
        got = {"tag": hex(nds.u32(w)), "battle": nds.u8(w + 0xC), "won": nds.u8(w + 0xD), "size": nds.u8(w + 0xE),
               "mode": nds.u8(w + 0xF), "flags": hex(nds.u8(w + 0x10)), "gender": nds.u8(w + 0x11),
               "streak": nds.u16(w + 0x1A), "slots": [nds.u8(w + 0x2A + i) for i in range(4)],
               "ids": {nds.u16(w + 0x3E + 2 * i) for i in range(14)}, "rng": hex(nds.u32(w + 8))}
        rec = section(nds, 23) + 0x8E0
        record = [nds.u8(rec + i) for i in range(0x3C)]
        print(f"mode {mode}: cries {cries}, W {got}, record {bytes(record).hex()}")
        check(f"475 0 {mode}: the block", got["tag"] == hex(TAG) and got["mode"] == mode and got["battle"] == 1 and
              got["size"] == PARTY_SIZE[mode] and got["slots"] == [0xFF] * 4 and got["ids"] == {0xFFFF}, got)
        check(f"475 0 {mode}: the record", record[0] == mode << 2 and not any(record[1:]), record[:4])
        check(f"477 43, 100, 51, 53 with mode {mode}", cries == [mode, 0, 3, 0xFF], cries)
    cries, fs = ran(nds, words(MAKE, 0, 0, FREE, TOWER, NO_BLOCK, 0, V, 76, V, 0))
    check("476 frees it", cries == [1] and nds.u32(fs + WORK) == 0, (cries, hex(nds.u32(fs + WORK))))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
