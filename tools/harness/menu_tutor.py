"""Checks the engine's pictures of 742's list and 748's window (script-commands/700-799.md, Commands 742, 748 and 749)
against the game's. From the house state of script_commands.py, as the test-bed script's 73 starts, the script after
it is rewritten to `40 0x8004 G`, `742 0xFF 0x8004 0x800C`, `41 0x8003 0x800C`, `748 21 1 0x8003 0x800C`, 49 (which
holds the window until a press) and 749. Keys are held 2 frames, one every 10, from 742's frame + 30. A list's top
screen is taken 12 frames after its last key; the window's 30 frames after 748 runs. Overlay 5's table (script_tutor_
list.py) gives the moves of each group. Every pixel of the engine's picture (pt_menu --script-menu with --moves, or
--tutor-costs; magenta where clear) must equal the game's at 5 bits a colour.

Prints one line a case, writes the game's picture beside a differing case's as CASE.game.ppm, and exits 1 if any
differs. About 1 min.
usage: run.sh menu_tutor.py ROM DIR [PT_MENU]   (PT_MENU: build/check-sdk/pt_menu by default)
"""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402
from script_tutor_list import CLOSE, LIST, ROW_BYTES, ROWS, TABLE, WINDOW  # noqa: E402

W, H = 256, 192
KEY_FROM, KEY_FRAMES, KEY_GAP = 30, 2, 10
LIST_SHOT, WINDOW_SHOT = 12, 30
LIST_AT, WINDOW_AT = (20, 1), (21, 1)
WAIT_PRESS = 49
QUIT_ENTRY = 5  # bank 361's entry, the list's last row
SHOWN, MARGIN = 8, 3  # the list's rows, and how near their ends the cursor comes before they scroll

# name: (group, keys, whether the shot is of 748's window)
CASES = {
    "list-0": (0, (), False),
    "list-1": (1, (), False),
    "list-2": (2, (), False),
    "list-1-down": (1, ("down",) * 9, False),
    "list-1-back": (1, ("down",) * 9 + ("up",) * 3, False),
    "list-1-end": (1, ("down",) * 20, False),
    "costs-0": (0, ("a",), True),
    "costs-1": (1, ("down", "down", "a"), True),
}


def script(group: int) -> bytes:
    return (words(40, 0x8004, group, LIST, 0xFF, 0x8004, 0x800C, 41, 0x8003, 0x800C, WINDOW) + bytes(WINDOW_AT) +
            words(0x8003, 0x800C, WAIT_PRESS, CLOSE, 2))


def screen(nds: Nds, group: int, keys: tuple, window: bool) -> tuple[bytes, list]:
    """The top screen of the case, and overlay 5's table as (move, costs, group) rows."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    seen, frame = {}, [0]
    hooks = {sc.handler(nds, 73): lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, script(group)),
             sc.handler(nds, LIST): lambda a, n: seen.setdefault(LIST, frame[0]),
             sc.handler(nds, WINDOW): lambda a, n: seen.setdefault(WINDOW, frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for frame[0] in range(400):
        if frame[0] == 4:
            nds.hold()
        if LIST in seen:
            k = frame[0] - seen[LIST] - KEY_FROM
            if 0 <= k < KEY_GAP * len(keys):
                nds.hold(keys[k // KEY_GAP]) if k % KEY_GAP < KEY_FRAMES else nds.hold()
        shot = (seen[WINDOW] + WINDOW_SHOT if WINDOW in seen else None) if window else \
            (seen[LIST] + KEY_FROM + KEY_GAP * len(keys) + LIST_SHOT if LIST in seen else None)
        if shot is not None and frame[0] >= shot - 2:
            nds.run(2, render=2)
            break
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    rows = [struct.unpack_from("<H4B2xI", nds.read(TABLE + ROW_BYTES * i, ROW_BYTES)) for i in range(ROWS)]
    return nds.screens()[:W * H * 3], [(r[0], r[1:5], r[5]) for r in rows]


def where(keys: tuple, count: int) -> tuple[int, int]:
    """The cursor and the list's top row after the keys: the cursor stops at the list's ends, and the 8 rows shown
    scroll to keep it MARGIN rows from their top and bottom, but at the ends."""
    cursor = top = 0
    for key in keys:
        cursor = min(count - 1, cursor + 1) if key == "down" else max(0, cursor - 1) if key == "up" else cursor
        if cursor < top + MARGIN:
            top = max(0, cursor - MARGIN)
        elif cursor + MARGIN + 1 > top + SHOWN:
            top = cursor + MARGIN + 1 - SHOWN
        top = min(top, max(0, count - SHOWN))
    return cursor, top


def ours(pt_menu: str, out: Path, group: int, keys: tuple, window: bool, table: list) -> bytes:
    moves = [m for m, _, g in table if g == group]
    cursor, top = where(keys, len(moves) + 1)
    if window:
        costs = next(c for m, c, _ in table if m == moves[cursor])
        args = ["--tutor-costs", ",".join(map(str, WINDOW_AT + costs))]
    else:
        args = ["--script-menu", f"{LIST_AT[0]},{LIST_AT[1]},{cursor},1,1,0,0,{top}",
                "--entries", ",".join(map(str, moves + [QUIT_ENTRY])), "--moves", "1"]
    subprocess.run([pt_menu, "--rom", sys.argv[1], "--picture", str(out)] + args, check=True,
                   env={"ASAN_OPTIONS": "detect_leaks=0"})
    return out.read_bytes().split(b"\n", 3)[3]


def main() -> int:
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    pt_menu = sys.argv[3] if len(sys.argv) > 3 else str(ROOT / "build/check-sdk/pt_menu")
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = False
    for name, (group, keys, window) in CASES.items():
        top, table = screen(nds, group, keys, window)
        mine = ours(pt_menu, out / f"{name}.ppm", group, keys, window, table)
        shown = differ = 0
        for i in range(0, len(mine), 3):
            if mine[i:i + 3] == b"\xff\x00\xff":
                continue
            shown += 1
            differ += any(a >> 3 != b >> 3 for a, b in zip(mine[i:i + 3], top[i:i + 3]))
        print(f"{'ok  ' if differ == 0 and shown else 'FAIL'} {name}: {differ} of {shown} pixels differ", flush=True)
        failed |= differ != 0 or shown == 0
        if differ:
            (out / f"{name}.game.ppm").write_bytes(b"P6\n256 192\n255\n" + top)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
