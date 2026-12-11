#!/usr/bin/env python3
"""Buying from the shops of goods that 329, 330 and 728 open (script-commands/300-399.md, Commands 329 and 330, and 728), from the
house state of script_commands.py: the script after 73 is rewritten to the command, its list 0, and a cry; then A is
pressed every 30 frames (BUY, the list's first entry, and whatever the shop asks) until what the kind buys changes, and
B every 20 frames after until the cry. Watched, by the explainer's reading: the money (block 0 + 0x7C); for 329,
section 12's 200 bytes at + 0x810 (goods ids, 0 for none) and the goods table at 0x020EC5A8 (0x1C bytes a goods, its
price the u32 at + 0); for 330, section 21's count bytes at + 0x120 + id - 1 and the seal records at 0x020F64D0 (10
bytes a seal, its price the u16 at + 6); for 728, the Battle Points (section 23's u16 at + 0x954, set to 100 first)
and the table at 0x0224F3F8 (41 pairs of item and points). Each case is also run with no room or too little: the
store full, the seal's count at 99, and 0 points.
Seen: 329 buys goods 7 at 500 into the store's first empty byte, and with the store full nothing changes; 330 buys seal
1 at 50 (its count 0 to 1), and at 99 nothing changes; 728 buys item 333 for 32 points (100 to 68, the money as it was),
and with 0 points nothing changes. In every case the shop closes on B and the cry comes.
About 2 min. usage: run.sh shop_goods_buy.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
SAVE, SECTION_TABLE, SECTION_ROW = BLOCK0 - 0x14, 0x2002C, 16
MONEY = BLOCK0 + 0x7C
GOODS_TABLE, GOODS_ROW, SEALS, SEAL_ROW, POINTS_TABLE = 0x020EC5A8, 0x1C, 0x020F64D0, 10, 0x0224F3F8
LISTS = {329: 0x02100AF8, 330: 0x02100B00, 728: 0x02100AF0}
FRAMES = 900


def section(nds: Nds, n: int) -> int:
    return BLOCK0 + nds.u32(SAVE + SECTION_TABLE + SECTION_ROW * n)


def first(nds: Nds, command: int) -> int:
    return nds.u16(nds.u32(LISTS[command]))


def watched(nds: Nds, command: int, item: int) -> bytes:
    if command == 329:
        return nds.read(section(nds, 12) + 0x810, 200)
    if command == 330:
        return nds.read(section(nds, 21) + 0x120 + item - 1, 1)
    return nds.read(section(nds, 23) + 0x954, 2)


def price(nds: Nds, command: int, item: int) -> int:
    if command == 329:
        return nds.u32(GOODS_TABLE + GOODS_ROW * item)
    if command == 330:
        return nds.u16(SEALS + SEAL_ROW * item + 6)
    pairs = [(nds.u16(POINTS_TABLE + 4 * i), nds.u16(POINTS_TABLE + 4 * i + 2)) for i in range(41)]
    return next((p for i, p in pairs if i == item), 0)


def bought(nds: Nds, command: int, short: bool) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    operand = bytes([0]) if command == 728 else words(0)
    got = {"cry": None, "changed": None}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(command) + operand + words(76, 25, 0, 2))
        if command == 728:
            nds.w16(section(nds, 23) + 0x954, 0 if short else 100)

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", sc.CRY, lambda a, n: got.update(cry=got["cry"] or frame[0]))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(20)
    item = first(nds, command)
    if short and command == 329:
        nds.write(section(nds, 12) + 0x810, bytes([1]) * 200)
    if short and command == 330:
        nds.write(section(nds, 21) + 0x120 + item - 1, bytes([99]))
    before, money = watched(nds, command, item), nds.u32(MONEY)
    frame = [0]
    for f in range(FRAMES):
        frame[0] = f
        done = got["changed"] is not None or (short and f >= 400)
        key = "b" if done else "a"
        nds.hold(key) if f % (20 if done else 30) < 2 else nds.hold()
        nds.run(1)
        now = watched(nds, command, item)
        if got["changed"] is None and (now != before or nds.u32(MONEY) != money):
            got["changed"] = f
            got["after"] = (now, nds.u32(MONEY))
        if got["cry"] is not None:
            break
    nds.hold()
    for a in (sc.handler(nds, 73), sc.CRY):
        nds.hook("exec", a, None)
    got.update(item=item, price=price(nds, command, item), before=(before, money))
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    for command in (329, 330, 728):
        for short in (False, True):
            g = bought(nds, command, short)
            before, after = g["before"], g.get("after")
            if command == 329 and after:
                slot = next((i for i in range(200) if before[0][i] != after[0][i]), None)
                what = f"slot {slot} {before[0][slot] if slot is not None else '-'} -> " \
                       f"{after[0][slot] if slot is not None else '-'}"
            elif after:
                what = f"{before[0].hex()} -> {after[0].hex()}"
            else:
                what = "no change"
            paid = before[1] - after[1] if after else 0
            print(f"{command}{' short' if short else ''}: item {g['item']} price {g['price']}, changed on "
                  f"{g['changed']}: {what}, money paid {paid}, cry {g['cry']}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
