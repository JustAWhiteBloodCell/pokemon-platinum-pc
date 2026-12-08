#!/usr/bin/env python3
"""Runs the field bag's TRASH (docs/design/pocket-screen.md, Trash) on 15 Repels (item 79, the Items pocket's first
slot, RAM 0x0227E7E0) from a save state on Route 201: the bag opened from the field menu, A, Down, Down and A.

It prints and checks:
- the counter: the count (a halfword the run finds: 1 on opening, 2 after Up) and the sounds after Up, Up, Down,
  Left, Right, Right and Right: 2, 3, 2, 1, 11, 15, 15, a 0x638 for each change and none for the last;
- the question: frames from the A to the YES/NO window (a change in its box, tile (23, 13), 7 x 4), and from the
  question's first letter to its last (the full box's text stops changing);
- YES: the frame the slot's count drops to 13, against the frame the answer's last letter is drawn; the sounds of
  YES and of the A that closes the answer;
- with PICTURES at MID, the engine's pictures (pt_menu --bag 0,0,1 --item 79 --trash N,STAGE as trash-N-STAGE.ppm),
  compared with the game's upper screen as pockets_menu.py does: the counter at 1, the question with YES/NO, the
  answer; with DIFFS, a folder, the game's screens with the differing pixels in magenta.

SPEED (0 SLOW, 1 MID, 2 FAST) is written into the options word (RAM 0x0227E214, bits 0-3) first. Frames count from
the press (frame 1). A message is done L frames after its last letter shows (L 8, 4 or 1 frames a letter); YES/NO
opens 2 frames after the question is done, and the items go 1 frame after the answer is done. The run also prints
the frames tests/pocket_screen_test.cpp's trashTiming expects (YES/NO at 252, 128, 34; the items at 156, 80, 22).

About 1 min, without the JIT.
usage: run.sh tools/harness/pockets_trash.py ROM STATE.dst SPEED [PICTURES [DIFFS]]
"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from nds import Nds  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402
from pockets_menu import differing  # noqa: E402

SLOT = 0x0227E7E0
REPEL, STACK = 79, 15
PLAY = 0x02005748
CHOICE, COUNT = 0x5DC, 0x638
OPTIONS = 0x0227E214
LETTER_FRAMES = (8, 4, 1)
TRASHED = 2  # the count asked for
YES_NO_AFTER, THROW_AFTER = 2, 1  # frames after the message is done
YES_NO = (176, 96, 240, 136)  # x0, y0, x1, y1: the window and its frame
BOX = (8, 152, 248, 184)      # the full box's text


def region(top: bytes, box: tuple[int, int, int, int]) -> bytes:
    x0, y0, x1, y1 = box
    return b"".join(top[3 * (y * 256 + x0):3 * (y * 256 + x1)] for y in range(y0, y1))


def main() -> int:
    rom_path, state = sys.argv[1], sys.argv[2]
    speed = int(sys.argv[3])
    pictures = Path(sys.argv[4]) if len(sys.argv) > 4 else None
    diffs = Path(sys.argv[5]) if len(sys.argv) > 5 else None
    each = LETTER_FRAMES[speed]
    nds = Nds(rom_path, jit=False)
    nds.load(state)
    nds.write(SLOT, struct.pack("<HH", REPEL, STACK))
    nds.w16(OPTIONS, nds.u16(OPTIONS) & ~0xF | speed)
    played: list[int] = []
    nds.hook("exec", PLAY, lambda a, n: played.append(nds.register("r0")))
    nds.run(10)

    def tap(key: str, wait: int) -> None:
        nds.hold(key)
        nds.run(2)
        nds.hold()
        nds.run(wait)

    def top() -> bytes:
        nds.run(1, render=1)
        return bytes(nds.screens()[:256 * 192 * 3])

    failed = 0

    def compare(name: str, shown: bytes) -> None:
        nonlocal failed
        picture = pictures / f"{name}.ppm" if pictures else None
        if picture and picture.exists() and speed == 1:
            top = bytearray(shown)
            differ, count = differing(read_ppm(str(picture)), top)
            if diffs:
                (diffs / f"{name}.ppm").write_bytes(b"P6\n256 192\n255\n" + bytes(top))
            failed += differ > 0 or count == 0
            print(f"{name}: {differ} of {count} pixels differ")

    tap("x", 30)
    tap("down", 12)
    tap("a", 90)
    nds.run(30)
    tap("a", 40)
    tap("down", 12)
    tap("down", 12)
    played.clear()
    tap("a", 40)
    ram = nds.read(0x02000000, 0x400000)
    ones = {a for a in range(0, len(ram) - 1, 2) if ram[a] == 1 and ram[a + 1] == 0}
    compare("trash-1-0", top())
    tap("up", 20)
    ram = nds.read(0x02000000, 0x400000)
    found = sorted(a for a in ones if ram[a] == 2 and ram[a + 1] == 0)
    counts, sounds = [], []
    played.clear()
    for key in ("up", "down", "left", "right", "right", "right"):
        tap(key, 20)
        counts.append([nds.u16(0x02000000 + a) for a in found])
        sounds.append([hex(s) for s in played])
        played.clear()
    want = [3, 2, 1, 11, 15, 15]
    at = next((i for i in range(len(found)) if [c[i] for c in counts] == want), None)
    ok = at is not None and sounds == [[hex(COUNT)]] * 5 + [[]]
    failed += not ok
    shown = [c[at] for c in counts] if at is not None else counts[:3]
    print(f"{'ok' if ok else 'DIFFERS'} counter: {len(found)} candidates, counts {shown}, sounds {sounds}")
    for key in ("left", "down", "down", "down"):  # 15, 5, then down to TRASHED
        tap(key, 20)
    played.clear()
    nds.hold("a")
    nds.run(2)
    nds.hold()
    frames, first, last, before, opened = 2, None, None, top(), None
    text = region(before, BOX)
    while opened is None and frames < 600:
        shown = top()
        frames += 1
        if region(shown, BOX) != text:
            first = first or frames
            last = frames
            text = region(shown, BOX)
        if region(shown, YES_NO) != region(before, YES_NO):
            opened = frames
    ok = last is not None and opened == last + each + YES_NO_AFTER
    failed += not ok
    print(f"{'ok' if ok else 'DIFFERS'} question: letters from {first} to {last}, YES/NO {opened} frames after the A "
          f"(predicted {last + each + YES_NO_AFTER if last else None}), sounds {[hex(s) for s in played]}")
    compare("trash-2-1", top())
    played.clear()
    nds.hold("a")
    nds.run(2)
    nds.hold()
    frames, last, dropped = 2, None, None
    text = region(top(), BOX)
    yes_sounds = [hex(s) for s in played]
    while frames < 400:
        shown = top()
        frames += 1
        if region(shown, BOX) != text:
            last = frames
            text = region(shown, BOX)
        if dropped is None and nds.u16(SLOT + 2) != STACK:
            dropped = frames
    ok = last is not None and nds.u16(SLOT + 2) == STACK - TRASHED and dropped == last + each + THROW_AFTER
    failed += not ok
    print(f"{'ok' if ok else 'DIFFERS'} YES: sounds {yes_sounds}, last letter {last}, count {nds.u16(SLOT + 2)} from "
          f"{dropped} (predicted {last + each + THROW_AFTER if last else None})")
    compare("trash-2-2", top())
    played.clear()
    tap("a", 30)
    print(f"closing A: sounds {[hex(s) for s in played]}")
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
