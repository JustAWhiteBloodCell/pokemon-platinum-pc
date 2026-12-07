#!/usr/bin/env python3
"""Runs the field's bag screen (docs/design/pocket-screen.md) and prints what it keeps and plays. From a save state on
Route 201, twelve slots of the Items pocket (block 0 + 0x630, RAM 0x0227E7E0) get items 17-28 with counts 1, 10, ...
100; X, Down and A open the bag. The caller's block P starts 4 bytes before the word that points to that pocket (the
Medicine pocket's pointer 12 bytes after it); the list object is the one with length 15 at +0x10 (the twelve items,
CLOSE BAG and a blank row at each end) and 9 rows shown at +0x12: +0x2C the first list index shown, +0x2E the cursor's
row. For Up at the top, 13 Downs, 13 Ups, 12 Downs, Left, Right, Right, L, R, Left and B, it prints P+0x64 (the
pocket), the list object and the sequences started (calls to 0x02005748, r0). Then the kept cursor ([P+0x6C]: byte
kind = scroll, byte 8 + kind = row, u16 +0x10 = pocket kind), and the place after scroll 2 and row 4 are written there
and the bag opened again.

About 40 s, without the JIT.
usage: run.sh tools/harness/pockets_list.py ROM STATE.dst
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402

ITEMS, MEDICINE = 0x0227E7E0, 0x0227E7E0 + 0x51C
PLAY = 0x02005748


def finds(ram: bytes, word: int, then: tuple[int, int] | None = None) -> list[int]:
    out, at = [], 0
    key = struct.pack("<I", word)
    while (at := ram.find(key, at)) >= 0:
        if at % 4 == 0 and (then is None or struct.unpack_from("<I", ram, at + then[0])[0] == then[1]):
            out.append(0x02000000 + at)
        at += 1
    return out


def screen(nds: Nds, length: int) -> tuple[int, int]:
    """P, and the list object: the one whose length (+0x10) is `length` and rows shown (+0x12) 9."""
    ram = nds.read(0x02000000, 0x400000)
    ps = finds(ram, ITEMS, (12, MEDICINE))
    lists = [a - 0x10 for a in finds(ram, length | 9 << 16)]
    if not ps or len(lists) != 1:
        raise RuntimeError(f"bag screen not found: P {ps}, lists {lists}")
    return ps[0] - 4, lists[0]


def main() -> int:
    rom, state = sys.argv[1], sys.argv[2]
    nds = Nds(rom, jit=False)
    nds.load(state)
    nds.write(ITEMS, b"".join(struct.pack("<HH", 17 + i, 1 + 9 * i) for i in range(12)))
    played: list[int] = []
    nds.hook("exec", PLAY, lambda a, n: played.append(nds.register("r0")))
    nds.run(10)

    def tap(key: str, wait: int = 12) -> None:
        nds.hold(key)
        nds.run(2)
        nds.hold()
        nds.run(wait)

    tap("x", 30)
    tap("down")
    played.clear()
    tap("a", 90)
    print(f"open: played {[hex(p) for p in played]}")
    p, lst = screen(nds, 15)
    print(f"P at {p:08X}, list object at {lst:08X}, remembered cursor at {nds.u32(p + 0x6C):08X}")

    def show(what: str) -> None:
        print(f"{what}: pocket {nds.u8(p + 0x64)}, scroll {nds.u16(lst + 0x2C)}, row {nds.u16(lst + 0x2E)}, "
              f"played {[hex(x) for x in played]}")
        played.clear()

    show("opened")
    tap("up")
    show("up")
    for i in range(12):
        tap("down")
        show(f"down {i + 1}")
    tap("down")
    show("down at the end")
    for i in range(13):
        tap("up")
        show(f"up {i + 1}")
    for i in range(12):
        tap("down")
    for key in ("left", "right", "right", "l", "r", "left"):
        tap(key, 30)
        show(key)
    tap("b", 60)
    show("b")
    mem = nds.u32(p + 0x6C)
    print("remembered:", nds.read(mem, 0x24).hex(" "))
    nds.write(mem + 0, bytes([2]))
    nds.write(mem + 8, bytes([4]))
    tap("x", 30)
    tap("down")
    tap("a", 90)
    p, lst = screen(nds, 15)
    show("opened with scroll 2 and row 4 written")
    nds.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
