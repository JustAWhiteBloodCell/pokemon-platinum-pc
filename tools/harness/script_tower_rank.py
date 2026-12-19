"""Command 477 cases 3, 4, 9, 10, 11, 12, 15 and 54 (script-commands/400-499.md, Command 477), from the house state
of script_commands.py. As 73 starts, save section 23's records get set (the challenge record at + 0x8E0, the points
record at + 0x954: + 2 the counter, + 3 the rank, + 8 the flags; the byte at + 0xBDA), and the test-bed script is
replaced by the cases. Predicted (the explainer's reading, tower-cases-2.txt):
- 4 gives bit 1 of + 0x8E0's first byte; 3 clears + 0x8E0's 0x3C bytes;
- 10 gives the rank; 9: with flag bit 4 the counter + 1, else the counter 1 and bit 4 set; then at rank 1 R = 0; else
  a counter at least the ARM9's byte 0x020EBD38 + rank - 1 takes the rank down 1, clears the counter and bit 4, R = 1;
  else R = 0;
- 11 V: flag bit 5 cleared for V = 0, else set; 12 gives it;
- 15 gives the byte at + 0xBDA;
- 54 (after 475 0 0): flag bit 4 cleared; rank 10 stays, W + 0x10 gets bit 4 and R = 0; else the rank + 1, W + 0x10
  bit 4 when the new rank is 5 or more, R = 1.
About 2 min. usage: run.sh script_tower_rank.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_tower_work as tw  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

CHALLENGE, POINTS, STORED = 0x8E0, 0x954, 0xBDA
DEMOTE = 0xEBD38  # ARM9 file offset of the rank table
OUT = [0x4050, 0x4052, 0x4054]


def ran(nds: Nds, patch: bytes, counter: int, rank: int, flags: int, challenge: int, stored: int) -> dict:
    got = {}

    def on73(addr, size):
        if "s23" in got:
            return
        got["fs"] = nds.u32(nds.register("r0") + tw.FIELD_SYSTEM)
        s23 = tw.section(nds, 23)
        got["s23"] = s23
        nds.write(s23 + CHALLENGE, bytes([challenge]) + b"\xff" * 0x3B)
        nds.write(s23 + POINTS + 2, bytes([counter, rank]))
        nds.write(s23 + POINTS + 8, struct.pack("<H", flags))
        nds.write(s23 + STORED, bytes([stored]))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(2))

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    at = sc.handler(nds, 73)
    nds.hook("exec", at, on73)
    for v in OUT:
        nds.write(sc.variable(v), b"\x77\x00")
    nds.hold("a")
    for f in range(80):
        if f == 4:
            nds.hold()
        nds.run(1)
    nds.hook("exec", at, None)
    s23 = got["s23"]
    w = nds.u32(got["fs"] + tw.WORK)
    return {"r": [nds.u16(sc.variable(v)) for v in OUT], "challenge": nds.read(s23 + CHALLENGE, 0x3C),
            "counter": nds.u8(s23 + POINTS + 2), "rank": nds.u8(s23 + POINTS + 3),
            "flags": nds.u16(s23 + POINTS + 8), "w_flags": nds.u8(w + 0x10) if w else None}


def main() -> int:
    rom = Path(sys.argv[1]).read_bytes()
    off = struct.unpack_from("<I", rom, 0x20)[0]
    demote = rom[off + DEMOTE: off + DEMOTE + 10]
    print("the rank table", list(demote))
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}" + ("" if ok else f" (predicted {want})"), flush=True)

    t = tw.TOWER
    got = ran(nds, words(t, 4, 0, OUT[0], t, 3, 0, 0, t, 4, 0, OUT[1]), 0, 1, 0, 0x02, 0)
    check("4, 3, 4: R", got["r"][:2], [1, 0])
    check("3: the challenge record", got["challenge"], bytes(0x3C))
    got = ran(nds, words(t, 4, 0, OUT[0]), 0, 1, 0, 0xFD, 0)
    check("4 with bit 1 clear", got["r"][0], 0)

    for name, counter, rank, flags in (("demoted", demote[2] - 1, 3, 0x10), ("not yet", demote[2] - 2, 3, 0x10),
                                       ("first loss", 9, 3, 0), ("rank 1", 30, 1, 0x10), ("rank 10", demote[9] - 1, 10,
                                                                                           0x10)):
        got = ran(nds, words(t, 10, 0, OUT[0], t, 9, 0, OUT[1], t, 10, 0, OUT[2]), counter, rank, flags | 0x0100, 0,
                  0)
        c = counter + 1 if flags & 0x10 else 1
        down = rank > 1 and c >= demote[rank - 1]
        check(f"9 {name}: 10, 9, 10", got["r"], [rank, int(down), rank - 1 if down else rank])
        check(f"9 {name}: the counter and flags", (got["counter"], got["flags"]),
              (0 if down else c, 0x0100 if down else 0x0110))

    got = ran(nds, words(t, 11, 1, 0, t, 12, 0, OUT[0], t, 11, 0, 0, t, 12, 0, OUT[1]), 0, 1, 0x0101, 0, 0)
    check("11 1, 12, 11 0, 12", got["r"][:2], [1, 0])
    check("11 0: the flags", got["flags"], 0x0101)
    for stored in (1, 0):
        got = ran(nds, words(t, 15, 0, OUT[0]), 0, 1, 0, 0, stored)
        check(f"15 with + 0xBDA {stored}", got["r"][0], stored)

    for rank in (4, 10, 2):
        got = ran(nds, words(tw.MAKE, 0, 0, t, 54, 0, OUT[0]), 7, rank, 0x0110, 0, 0)
        after = rank if rank == 10 else rank + 1
        check(f"54 at rank {rank}: R, rank, counter, flags", (got["r"][0], got["rank"], got["counter"], got["flags"]),
              (int(rank < 10), after, 7, 0x0100))
        check(f"54 at rank {rank}: W + 0x10 bit 4", got["w_flags"] >> 4 & 1, int(after >= 5))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
