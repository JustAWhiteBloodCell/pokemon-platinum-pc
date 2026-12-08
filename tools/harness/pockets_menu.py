#!/usr/bin/env python3
"""Runs the field bag's item menu (docs/design/pocket-screen.md, The item menu) and checks its entries, window and
sounds against what the item data predicts. From a save state on Route 201, for each (pocket, item) below, one slot of
that pocket is written with the item and a count of 5, the bag opened from the field menu, the pocket chosen with Right
and A pressed. A hook where the menu's builder has its list of entry codes (ov84 0x0223D716: r2 entries, bytes at sp)
logs them; a hook on the window maker (0x0201A7E8) logs the windows made after A; a hook on 0x02005748 the sounds.

The prediction, from pl_item_data.narc (the member named by the ARM9 table at 0x020F0CC4, 8 bytes an item):
- CHECK TAG first in the Berries pocket;
- then, if byte +0xA (the item's field use) is not 0, a use entry: CHECK for Mail, OPEN for item 449, USE otherwise;
- then, unless bit 5 of halfword +8 is set, GIVE, and TRASH unless in the TMs & HMs pocket;
- then, if bit 6 of +8 is set, REGISTER, or DESELECT when the item is the registered one (bag + 0x770);
- CANCEL last.
Up on the first entry then goes round (and plays 0x5DC) only in a menu of 4 entries or more. The last case registers
the Bicycle first. The window: x 24 and width 7 tiles (Berries: 23 and 8), height 2 tiles an
entry, its bottom at tile 23.

With PICTURES, a folder of the engine's pictures ITEM.ppm (pt_menu --bag POCKET,0,1 --item ITEM --menu 0), each case
with one also compares the game's upper screen with it, as pockets_picture.py does (5 bits a colour, magenta not
compared, nor the boxes of the arrows, which move: pocket-screen.md); with DIFFS, a folder, it writes the game's screen there with the differing pixels in magenta.

About 2 min, without the JIT.
usage: run.sh tools/harness/pockets_menu.py ROM STATE.dst [PICTURES [DIFFS]]
"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "re"))
from nds import Nds  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

BAG = 0x0227E1B0 + 0x630
REGISTERED = BAG + 0x770
POCKET_OFFSETS = [0x000, 0x51C, 0x6BC, 0x35C, 0x5BC, 0x4EC, 0x6F8, 0x294]
ITEM_TABLE = 0x020F0CC4
BUILT, WINDOW, PLAY = 0x0223D716, 0x0201A7E8, 0x02005748
CHOICE_SOUND, WRAPS_FROM = 0x5DC, 4
TMS, BERRIES, MAIL = 3, 4, 5
POFFIN_CASE, BICYCLE = 449, 450
NO_GIVE, REGISTERABLE = 1 << 5, 1 << 6
ARROWS = [(0, 88, 10, 104), (94, 88, 108, 104)]  # x0, y0, x1, y1
# The builder's codes, found by matching its lists to the entries the screen showed for Repel, Cheri Berry, Grass
# Mail, the Bicycle (registered or not) and the Poffin Case.
NAMES = {"USE": 0, "CHECK": 2, "OPEN": 4, "TRASH": 5, "REGISTER": 6, "DESELECT": 7, "GIVE": 8, "CHECK TAG": 9,
         "CANCEL": 11}
CASES = [(0, 79), (0, 92), (1, 17), (2, 4), (3, 328), (3, 420), (4, 149), (5, 137), (6, 57),
         (7, BICYCLE), (7, POFFIN_CASE), (7, 443), (7, 444), (7, 442), (7, 445)]


def predicted(record: bytes, pocket: int, item: int, registered: int) -> list[str]:
    flags, use = struct.unpack_from("<H", record, 8)[0], record[0xA]
    out = ["CHECK TAG"] if pocket == BERRIES else []
    if use:
        out.append("CHECK" if pocket == MAIL else "OPEN" if item == POFFIN_CASE else "USE")
    if not flags & NO_GIVE:
        out += ["GIVE"] if pocket == TMS else ["GIVE", "TRASH"]
    if flags & REGISTERABLE:
        out.append("DESELECT" if item == registered else "REGISTER")
    return out + ["CANCEL"]


def differing(ours: tuple[int, int, bytes], top: bytearray) -> tuple[int, int]:
    """How many of the engine's pixels (not magenta) differ from the game's at 5 bits a colour, and how many there
    are; the differing ones of `top` turn magenta."""
    w, h, rgb = ours
    shown = differ = 0
    for i in range(w * h):
        px = rgb[3 * i:3 * i + 3]
        x, y = i % w, i // w
        if px == b"\xff\x00\xff" or any(x0 <= x < x1 and y0 <= y < y1 for x0, y0, x1, y1 in ARROWS):
            continue
        shown += 1
        if any(a >> 3 != b >> 3 for a, b in zip(px, top[3 * i:3 * i + 3])):
            differ += 1
            top[3 * i:3 * i + 3] = b"\xff\x00\xff"
    return differ, shown


def main() -> int:
    rom_path, state = sys.argv[1], sys.argv[2]
    pictures = Path(sys.argv[3]) if len(sys.argv) > 3 else None
    diffs = Path(sys.argv[4]) if len(sys.argv) > 4 else None
    rom = Rom(Path(rom_path).read_bytes())
    names = {p: i for i, p in rom.names.items()}
    records = Narc(rom.file(names["itemtool/itemdata/pl_item_data.narc"]))
    nds = Nds(rom_path, jit=False)
    built: list[bytes] = []
    windows: list[tuple[int, ...]] = []
    played: list[int] = []
    watching = [False]

    def on_built(a: int, n: int) -> None:
        built.append(nds.read(nds.register("r13"), nds.register("r2")))

    def on_window(a: int, n: int) -> None:
        if watching[0]:
            sp = nds.register("r13")
            windows.append((nds.register("r2"), nds.register("r3"), *struct.unpack("<5I", nds.read(sp, 20))))

    def tap(key: str, wait: int) -> None:
        nds.hold(key)
        nds.run(2)
        nds.hold()
        nds.run(wait)

    failed = 0
    cases = [(p, i, 0) for p, i in CASES] + [(7, BICYCLE, BICYCLE)]
    for pocket, item, registered in cases:
        nds.load(state)
        nds.hook("exec", BUILT, on_built)
        nds.hook("exec", WINDOW, on_window)
        nds.hook("exec", PLAY, lambda a, n: played.append(nds.register("r0")))
        nds.write(BAG + POCKET_OFFSETS[pocket], struct.pack("<HH", item, 5))
        nds.w32(REGISTERED, registered)
        nds.run(10)
        tap("x", 30)
        tap("down", 12)
        tap("a", 90)
        for _ in range(pocket):
            tap("right", 40)
        nds.run(30)
        built.clear(), windows.clear(), played.clear()
        watching[0] = True
        tap("a", 39)
        nds.run(1, render=1)
        watching[0] = False
        picture = pictures / f"{item}.ppm" if pictures and not registered else None
        drawn = ""
        if picture and picture.exists():
            top = bytearray(nds.screens()[:256 * 192 * 3])
            differ, shown = differing(read_ppm(str(picture)), top)
            drawn = f", picture: {differ} of {shown} pixels differ"
            failed += differ > 0 or shown == 0
            if diffs:
                (diffs / f"{item}.ppm").write_bytes(b"P6\n256 192\n255\n" + bytes(top))
        opened = list(played)
        played.clear()
        tap("up", 12)
        wraps = played == [CHOICE_SOUND]
        record = records.member(nds.u16(ITEM_TABLE + 8 * item))
        want = predicted(record, pocket, item, registered)
        got = list(built[-1]) if built else []
        names_got = [next((k for k, v in NAMES.items() if v == c), f"?{c}") for c in got]
        menu = [w for w in windows if w[4] == 2 * len(got)] if got else []
        ok = names_got == want and len(menu) == 1 and opened == [CHOICE_SOUND] and wraps == (len(got) >= WRAPS_FROM)
        if ok:
            bg, x, y, w, h = menu[0][:5]
            ok = (x, w) == ((23, 8) if pocket == BERRIES else (24, 7)) and y + h == 23
        failed += not ok
        print(f"{'ok' if ok else 'DIFFERS'} pocket {pocket} item {item} registered {registered}: "
              f"codes {got} {names_got}, predicted {want}, windows {windows}, sounds {[hex(s) for s in opened]}, Up wraps {wraps}{drawn}",
              flush=True)
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
