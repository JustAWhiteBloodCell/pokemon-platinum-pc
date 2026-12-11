"""Checks the engine's script menus (docs/design/field-menus.md, Script menus) against the game's. From the house
state of script_commands.py, as the test-bed script's 73 starts, the script after it is rewritten to the case's menu:
`64 X Y CURSOR 1 0x8004` (68 for a list), any 826 or 827, the options (66 ENTRY VALUE, or 70 ENTRY 0xFF VALUE), then 67
(71 for a list, `72 N` for N columns). The top screen is taken 30 frames in, or 20 frames after the case's keys (each
held 2 frames, one every 8, from frame 30). Every pixel of the engine's picture
(pt_menu --script-menu, magenta where clear, the whole screen) must equal the game's at 5 bits a colour.

The engine's pictures come first: `menu_script.py --commands DIR` prints the pt_menu command for each case, writing
DIR/CASE.ppm. Prints one line a case and exits 1 if any differs. About 4 min.
usage: run.sh menu_script.py ROM DIR
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402
import script_commands as sc  # noqa: E402

W, H = 256, 192
SHOT = 30  # frames from the patch to the shot, or to the first key
KEY_FRAMES, KEY_GAP = 2, 8  # each key held 2 frames, one every 8

# name: (x, y, cursor, columns, list, 826, 827, the options' entries of bank 361), and the keys pressed from frame 30
CASES = {
    "two": (1, 1, 0, 1, False, 0, 0, (0, 1)),
    "three": (1, 1, 0, 1, False, 0, 0, (0, 1, 2)),
    "cursor": (1, 1, 2, 1, False, 0, 0, (0, 1, 2)),
    "list": (1, 1, 0, 1, True, 0, 0, (0, 1, 2)),
    "list-cursor": (1, 1, 1, 1, True, 0, 0, (0, 1, 2)),
    "long-list": (1, 1, 0, 1, True, 0, 0, tuple(range(10))),
    "long-list-down": (1, 1, 0, 1, True, 0, 0, tuple(range(10)), ("down",) * 9),
    "long-list-back": (1, 1, 0, 1, True, 0, 0, tuple(range(10)), ("down",) * 9 + ("up",) * 3),
    "columns-2": (1, 1, 0, 2, False, 0, 0, (0, 1, 2, 3, 4, 5)),
    "columns-3": (1, 1, 4, 3, False, 0, 0, (0, 1, 2, 3, 4, 5)),
    "narrow-columns": (1, 1, 0, 2, False, 0, 0, (2, 5, 3, 5)),
    "narrowest-columns": (1, 1, 0, 2, False, 0, 0, (5, 5, 5, 5)),
    "from-right": (20, 12, 0, 1, False, 1, 0, (0, 1)),
    "from-corner": (20, 12, 1, 1, False, 1, 1, (0, 1, 2)),
}


def patch(x, y, cursor, columns, listed, right, bottom, entries) -> bytes:
    head = struct.pack("<HBBBBH", 68 if listed else 64, x, y, cursor, 1, 0x8004)
    edges = (struct.pack("<HB", 826, 1) if right else b"") + (struct.pack("<HB", 827, 1) if bottom else b"")
    if listed:
        options = b"".join(struct.pack("<HHHH", 70, e, 0xFF, k) for k, e in enumerate(entries))
        show = words(71)
    else:
        options = b"".join(struct.pack("<HBB", 66, e, k) for k, e in enumerate(entries))
        show = struct.pack("<HB", 72, columns) if columns > 1 else words(67)
    return head + edges + options + show + words(76, 25, 0, 2)


def screen(nds: Nds, patch: bytes, keys: tuple) -> bytes:
    """The top screen SHOT frames after the patch, or 20 frames after the last of `keys`."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(SHOT - 4)
    nds.hook("exec", sc.handler(nds, 73), None)
    for key in keys:
        nds.hold(key)
        nds.run(KEY_FRAMES)
        nds.hold()
        nds.run(KEY_GAP - KEY_FRAMES)
    nds.run(20 if keys else 1, render=2)
    return nds.screens()[:W * H * 3]


def cursor_of(case) -> tuple[int, int]:
    """Where the case's keys leave the cursor, a list stopping at its ends, and the list's top row, which moves only to
    keep the cursor in its 8 rows."""
    cursor, entries, top = case[2], case[7], 0
    for key in case[8] if len(case) > 8 else ():
        cursor = min(len(entries) - 1, cursor + 1) if key == "down" else max(0, cursor - 1)
        top = min(top, cursor) if cursor < top else max(top, cursor - 7)
    return cursor, top


def commands(out: str) -> None:
    for name, case in CASES.items():
        x, y, _, columns, listed, right, bottom, entries = case[:8]
        cursor, top = cursor_of(case)
        print(f"pt_menu --picture {out}/{name}.ppm --script-menu {x},{y},{cursor},{columns},{int(listed)},{right},"
              f"{bottom},{top} --entries {','.join(map(str, entries))}")


def main() -> int:
    if sys.argv[1] == "--commands":
        commands(sys.argv[2])
        return 0
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = False
    for name, case in CASES.items():
        ours = Path(sys.argv[2], f"{name}.ppm").read_bytes().split(b"\n", 3)[3]
        top = screen(nds, patch(*case[:8]), case[8] if len(case) > 8 else ())
        shown = differ = 0
        for i in range(0, len(ours), 3):
            if ours[i:i + 3] == b"\xff\x00\xff":
                continue
            shown += 1
            differ += any(a >> 3 != b >> 3 for a, b in zip(ours[i:i + 3], top[i:i + 3]))
        print(f"{'ok  ' if differ == 0 and shown else 'FAIL'} {name}: {differ} of {shown} pixels differ", flush=True)
        failed |= differ != 0 or shown == 0
        if differ:
            Path(sys.argv[2], f"{name}.game.ppm").write_bytes(b"P6\n256 192\n255\n" + top)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
