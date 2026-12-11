"""The look chooser's commands 217, 340-342, 668, 836 and 838 (script-commands/200-299.md, Commands 217 and 340-342),
from the
test-bed script (script_commands.patched). The trainer record is block 0 +0x68: trainer id +0x10, gender +0x18, look
+0x1B. NAME is the routine that copies a class's name into a buffer (r1 the buffer, r2 the class). Checked:
- with the id's low byte 0 and 5 and gender 0 and 1, 341, 668 and 342 on each row 0-3, then 217 to buffer 0: the
  look written is the u32 at +0 of record gender × 8 + k (12-byte records at RAM 0x020ED7F0), k the row's u32 in
  row id & 7 of 0x020ED770, and 217 names that record's class (+4);
- as found (id & 7 = 5, gender 0, look 51): 217 to buffer 1 names class 14; 341 on row 2 gives class 49 and 668
  look 70; 341 on a variable holding 3 gives 60; 836 to buffer 2 with a variable holding 49 names 49; the look
  stays 51 with no 342.
About 2 min. usage: run.sh script_looks.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

RECORD = 0x0227E1B0 + 0x68
ID, GENDER, LOOK = RECORD + 0x10, RECORD + 0x18, RECORD + 0x1B
ROWS, RECORDS, RECORD_SIZE = 0x020ED770, 0x020ED7F0, 12
NAME = 0x0200B998


def u16s(*h: int) -> bytes:
    return struct.pack(f"<{len(h)}H", *h)


def main() -> int:
    n = Nds(sys.argv[1], jit=False)
    names = []
    n.hook("exec", NAME, lambda a, s: names.append((n.register("r1"), n.register("r2"))))
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for tid in (0, 5):
        for gender in (0, 1):
            got, want = [], []
            for row in range(4):
                names.clear()
                patch = u16s(340, 341, row, 0x4080, 668, row, 0x4081, 342, 0x4081, 217) + bytes([0]) + u16s(2)

                def before(m, tid=tid, gender=gender):
                    m.write(ID, bytes([tid]))
                    m.write(GENDER, bytes([gender]))

                sc.patched(n, patch, before=before)
                k = n.u32(ROWS + 16 * (tid & 7) + 4 * row)
                at = RECORDS + RECORD_SIZE * (8 * gender + k)
                want.append((n.u32(at + 4), n.u32(at), n.u32(at), [(0, n.u32(at + 4))]))
                got.append((n.u16(sc.variable(0x4080)), n.u16(sc.variable(0x4081)), n.u8(LOOK), list(names)))
            check(f"id & 7 = {tid & 7}, gender {gender}: rows' class, look, the look written, 217's name",
                  got == want, got)
    names.clear()
    patch = (u16s(217) + bytes([1]) + u16s(341, 2, 0x4080, 668, 2, 0x4081, 40, 0x8004, 3, 341, 0x8004, 0x4082)
             + u16s(836) + bytes([2]) + u16s(0x4080) + u16s(838) + bytes([2]) + u16s(2))
    found = []
    sc.patched(n, patch, before=lambda m: found.append((m.u8(ID) & 7, m.u8(GENDER), m.u8(LOOK))))
    got = (found, [n.u16(sc.variable(v)) for v in (0x4080, 0x4081, 0x4082)], n.u8(LOOK), names)
    check("as found", got == ([(5, 0, 51)], [49, 70, 60], 51, [(1, 14), (2, 49)]), got)
    n.hook("exec", NAME, None)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
