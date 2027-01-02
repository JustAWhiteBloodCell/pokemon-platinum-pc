#!/usr/bin/env python3
"""What a mart leaves of the message box before it (script-commands/000-099.md, Command 53). From the house state of
script_commands.py, the test-bed script after 73 is rewritten as the marts' clerks speak: 44 with her message 11, 53,
`328 8`, 97 and 2. B is pressed every 20 frames from frame 60 until the shop closes, as in script_shop.py; then nothing,
then Down for WALK frames.
Counted: the box's tiles (script_commands.box_tiles) and the window flag as 53, 328 and 97 start and 400 frames after
97, the player's tile before and after that walk, and the box's tiles after it.
The same once more with a signboard opened and closed before it (54, 56, 57). The control is the script without the 328.
About 45 s. usage: run.sh tools/harness/mart_box.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LIMIT, AFTER, WALK = 900, 400, 40


def tile(nds: Nds) -> tuple[int, int]:
    return nds.u32(sc.PLAYER_RECORD + 0x64), nds.u32(sc.PLAYER_RECORD + 0x6C)


# 54 with her message 3, 56 open, 57, 56 close, 57: a signboard read before.
SIGN = words(54) + bytes([3, 0]) + words(0, 0x800C) + b"".join(words(56) + bytes([r]) + words(57) for r in (3, 2))


def left(nds: Nds, shop: bytes, before: bytes = b"") -> dict:
    """(window flag, box tiles) as each command starts, and AFTER frames after 97."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    seen: dict = {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, before + words(44) + bytes([11]) + words(53) + shop + words(97, 2))

    def mark(name):
        return lambda a, n: seen.setdefault(name, (nds.u8(sc.ENVIRONMENT + 8), sc.box_tiles(nds)))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 53): mark("53"), sc.handler(nds, 328): mark("328"),
             sc.handler(nds, 97): mark("97")}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(LIMIT):
        if f == 4:
            nds.hold()
        if f >= 60 and "97" not in seen:
            if f % 20 == 0:
                nds.hold("b")
            if f % 20 == 2:
                nds.hold()
        nds.run(1)
        if "97" in seen:
            break
    nds.hold()
    for a in hooks:
        nds.hook("exec", a, None)
    if "97" in seen:
        nds.run(AFTER)
        seen["after"] = (nds.u8(sc.ENVIRONMENT + 8), sc.box_tiles(nds))
        was = tile(nds)
        nds.hold("down")
        nds.run(WALK)
        nds.hold()
        seen["walked"] = (was, tile(nds), sc.box_tiles(nds))
    return seen


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    shop, plain = left(nds, words(328, 8)), left(nds, b"")
    signed = left(nds, words(328, 8), SIGN)
    print("with the mart:", shop)
    print("after a sign: ", signed)
    print("without:      ", plain)
    ok = (shop.get("53", (0, 0))[1] > 0 and shop.get("after", (1, 1))[1] == 0
          and signed.get("53", (0, 0))[1] > 0 and signed.get("after", (1, 1))[1] == 0
          and plain.get("after", (1, 0))[1] > 0
          and all(s["walked"][0] != s["walked"][1] for s in (shop, signed, plain)))
    print("ok   the mart's end leaves no box; 53 alone leaves its picture, and the player walks" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
