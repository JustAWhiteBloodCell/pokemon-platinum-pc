"""Commands 466 and 469, the Fashion Case's accessories and backdrops (script-commands/400-499.md, Commands 466 and
469), from the
test-bed script (script_commands.patched). The script after 73 is rewritten to 466 (4, 1), 466 (4, 9), 466 (70, 1),
466 (0x8004, 3) with 0x8004 set to 60 by a 40 first, 469 (0), 469 (5), 469 (0) and an end. The routines that write the
block (ACCESSORY and BACKDROP, their first argument the case's address) are watched, and the case read as each starts
and at the end. Checked:
- a new game's case: every accessory count 0, every backdrop byte 0x12 (not owned);
- id 4's count, the nibble at bits 16-19 of word 0, goes 0, 1, then 9 (1 + 9 capped); id 70 changes nothing; id 60
  (bits 16-19 of word 7), read from the variable, becomes 3;
- backdrop 0's byte becomes 0, backdrop 5's 1, and the second 469 (0) changes nothing;
- 609 (1, 0x8004) with 0x8004 set to 95, then 609 (2, 7): NAME, which copies an entry of the accessory names' bank
  into a buffer, is given buffer 1 and entry 95, then buffer 2 and entry 7 (r1 and r2).
About 40 s. usage: run.sh script_fashion.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

ACCESSORY, BACKDROP, NAME = 0x02029E2C, 0x02029EFC, 0x0200BFAC
WORDS, BACKDROPS_AT, BACKDROP_COUNT, NOT_OWNED = 8, 0x28, 18, 0x12


def nibble(case: bytes, i: int) -> int:
    return struct.unpack_from("<I", case, 4 * (i // 8))[0] >> (i % 8 * 4) & 0xF


def main() -> int:
    n = Nds(sys.argv[1], jit=False)
    seen, at = [], [None]

    def read():
        return n.read(at[0], 4 * WORDS), n.read(at[0] + BACKDROPS_AT, BACKDROP_COUNT)

    def on(kind):
        def hit(addr, size):
            at[0] = n.register("r0")
            seen.append((kind, n.register("r1"), *read()))
        return hit

    for a, k in ((ACCESSORY, 466), (BACKDROP, 469)):
        n.hook("exec", a, on(k))
    sc.patched(n, sc.words(40, 0x8004, 60, 466, 4, 1, 466, 4, 9, 466, 70, 1, 466, 0x8004, 3, 469, 0, 469, 5, 469, 0, 2))
    for a in (ACCESSORY, BACKDROP):
        n.hook("exec", a, None)
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    if len(seen) != 7 or at[0] is None:
        check("both routines ran seven times", False, seen)
        return 1
    states = [s[2:] for s in seen] + [read()]
    first = states[0]
    check("a new game's case is empty", first[0] == bytes(4 * WORDS) and set(first[1]) == {NOT_OWNED}, first)
    check("ids as given", [s[1] for s in seen] == [4, 4, 70, 60, 0, 5, 0], [s[1] for s in seen])
    fours = [nibble(s[0], 4) for s in states[:4]]
    check("id 4: 0, 1, 9; id 70 changes nothing", fours == [0, 1, 9, 9] and states[3] == states[2], fours)
    check("id 60 from the variable: 3", nibble(states[4][0], 60) == 3, states[4][0].hex())
    bd = [s[1] for s in states[4:]]
    check("backdrops: 0 gets 0, 5 gets 1, 0 again nothing",
          bd[1][0] == 0 and bd[2][5] == 1 and bd[3] == bd[2]
          and sum(b != NOT_OWNED for b in bd[3]) == 2, [b.hex() for b in bd])
    names = []
    n.hook("exec", NAME, lambda a, s: names.append((n.register("r1"), n.register("r2"))))
    sc.patched(n, sc.words(40, 0x8004, 95, 609) + bytes([1]) + sc.words(0x8004, 609) + bytes([2]) + sc.words(7, 2))
    n.hook("exec", NAME, None)
    check("609: buffer 1 entry 95, buffer 2 entry 7", names == [(1, 95), (2, 7)], names)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
