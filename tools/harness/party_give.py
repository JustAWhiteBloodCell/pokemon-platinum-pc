#!/usr/bin/env python3
"""Runs GIVE from the field bag (docs/design/field-menus.md, Giving an item) from a save state on Route 201 with one
Turtwig holding nothing: 15 Repels (item 79) and 5 Super Repels (76) in the Items pocket's first two slots (RAM
0x0227E7E0), the bag opened from the field menu, A on the Repel, Down and A on GIVE.

It prints and checks:
- B on the party screen: 0x5DC, and the bag again;
- GIVE again, A on Turtwig: 0x5DC, the Repels 14 from the A's frame or the next, the answer (bank 453's 118) from
  frame 3, then A: the bag, without a sound;
- GIVE on the Super Repel, A on Turtwig: the question (78) to the end of its first page; A: 0x5DC, its second page,
  then YES/NO opens 3 frames after the page is done (L after its last letter, L the frames a letter: within a
  frame at MID and FAST, where the check allows one); YES: 0x5DC,
  the Super Repels 4 and the Repels 15, and the answer (84);
- with PICTURES at MID, the engine's pictures (pt_menu --party 1 --give ITEM,STAGE,OLD --icon-frame F as
  give-STAGE-F.ppm, STAGE 0 to 4), compared with the game's upper screen once each message is printed, against the
  icons' frame that differs least; with DIFFS, a folder, the game's screens with the differing pixels in magenta.

SPEED (0 SLOW, 1 MID, 2 FAST) is written into the options word (RAM 0x0227E214, bits 0-3) first.
About 2 min, without the JIT.
usage: run.sh tools/harness/party_give.py ROM STATE.dst SPEED [PICTURES [DIFFS]]
"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from nds import Nds  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402

SLOT = 0x0227E7E0
REPEL, SUPER_REPEL, STACK, SUPERS = 79, 76, 15, 5
PLAY = 0x02005748
CHOICE = 0x5DC
OPTIONS = 0x0227E214
LETTER_FRAMES = (8, 4, 1)
YES_NO_AFTER = 3  # frames after the question is done (L after its last letter)
BOX = (8, 152, 248, 184)  # x0, y0, x1, y1: the full box's text
YES_NO = (176, 96, 240, 136)


def region(top: bytes, box: tuple[int, int, int, int]) -> bytes:
    x0, y0, x1, y1 = box
    return b"".join(top[3 * (y * 256 + x0):3 * (y * 256 + x1)] for y in range(y0, y1))


def differing(ours: tuple[int, int, bytes], top: bytearray) -> tuple[int, int]:
    """How many of the engine's pixels (not magenta) differ from the game's at 5 bits a colour, and how many there
    are; the differing ones of `top` turn magenta."""
    w, h, rgb = ours
    shown = differ = 0
    for i in range(w * h):
        px = rgb[3 * i:3 * i + 3]
        if px == b"\xff\x00\xff":
            continue
        shown += 1
        if any(a >> 3 != b >> 3 for a, b in zip(px, top[3 * i:3 * i + 3])):
            differ += 1
            top[3 * i:3 * i + 3] = b"\xff\x00\xff"
    return differ, shown


def main() -> int:
    rom_path, state = sys.argv[1], sys.argv[2]
    speed = int(sys.argv[3])
    pictures = Path(sys.argv[4]) if len(sys.argv) > 4 else None
    diffs = Path(sys.argv[5]) if len(sys.argv) > 5 else None
    each = LETTER_FRAMES[speed]
    nds = Nds(rom_path, jit=False)
    nds.load(state)
    nds.write(SLOT, struct.pack("<HHHH", REPEL, STACK, SUPER_REPEL, SUPERS))
    nds.w16(OPTIONS, nds.u16(OPTIONS) & ~0xF | speed)
    played: list[int] = []
    nds.hook("exec", PLAY, lambda a, n: played.append(nds.register("r0")))
    nds.run(10)
    failed = 0

    def report(ok: bool, text: str) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok' if ok else 'DIFFERS'} {text}", flush=True)

    def tap(key: str, wait: int) -> None:
        nds.hold(key)
        nds.run(2)
        nds.hold()
        nds.run(wait)

    def top() -> bytes:
        nds.run(1, render=1)
        return bytes(nds.screens()[:256 * 192 * 3])

    def counts() -> tuple[int, int]:
        return nds.u16(SLOT + 2), nds.u16(SLOT + 6)

    def compare(stage: int) -> None:
        if not pictures or speed != 1:
            return
        shown = top()
        best = None
        for frame in (0, 1):
            picture = pictures / f"give-{stage}-{frame}.ppm"
            if picture.exists():
                marked = bytearray(shown)
                differ, count = differing(read_ppm(str(picture)), marked)
                best = min(best, (differ, count, marked)) if best else (differ, count, marked)
        if best is None:
            return
        report(best[0] == 0 and best[1] > 0, f"give-{stage}: {best[0]} of {best[1]} pixels differ")
        if diffs:
            (diffs / f"give-{stage}.ppm").write_bytes(b"P6\n256 192\n255\n" + bytes(best[2]))

    def press(key: str, frames: int, until=None) -> tuple[list[int], list[tuple[int, tuple[int, int]]], int | None]:
        """Presses `key` (frame 1, held 2 frames) and runs up to `frames` frames: the frames the box's text changed,
        the frames the counts changed, and the first frame `until(screen)` held."""
        played.clear()
        nds.hold(key)
        changes, moved, met = [], [], None
        text, before = None, counts()
        for frame in range(1, frames + 1):
            if frame == 3:
                nds.hold()
            shown = top()
            if text is not None and region(shown, BOX) != text:
                changes.append(frame)
            text = region(shown, BOX)
            if counts() != before:
                moved.append((frame, counts()))
                before = counts()
            if met is None and until and until(shown):
                met = frame
                break
        return changes, moved, met

    def to_give(down: int) -> None:
        tap("a", 40)  # the item menu
        for _ in range(down):
            tap("down", 12)

    tap("x", 30)
    tap("down", 12)
    tap("a", 90)
    nds.run(30)
    to_give(1)
    press("a", 80)
    compare(0)
    press("b", 100)
    report(played == [CHOICE], f"B: sounds {[hex(s) for s in played]}")
    to_give(1)
    press("a", 80)
    wait = 50 * each + 60  # past a message's end
    changes, moved, _ = press("a", wait)
    report(played == [CHOICE] and [c for _, c in moved] == [(STACK - 1, SUPERS)] and moved[0][0] <= 2 and changes[:1] == [3],
           f"given: sounds {[hex(s) for s in played]}, counts {moved}, letters from {changes[:1]} to {changes[-1:]}")
    compare(1)
    press("a", 90)
    report(played == [], f"closing A: sounds {[hex(s) for s in played]}")
    tap("down", 12)  # the Super Repel
    to_give(1)
    press("a", 80)
    changes, _, _ = press("a", wait)
    compare(2)
    report(played == [CHOICE] and changes[:1] == [3],
           f"question: sounds {[hex(s) for s in played]}, letters from {changes[:1]} to {changes[-1:]}")
    blank = region(top(), YES_NO)
    changes, _, opened = press("a", 2 * wait, lambda shown: region(shown, YES_NO) != blank)
    last = changes[-1] if changes else None
    report(played == [CHOICE] and last is not None and opened is not None and
           abs(opened - (last + each + YES_NO_AFTER)) <= (0 if speed == 0 else 1),
           f"second page: sounds {[hex(s) for s in played]}, letters from {changes[:1]} to {last}, YES/NO "
           f"{opened} (predicted {last + each + YES_NO_AFTER if last else None})")
    nds.run(20)
    compare(3)
    changes, moved, _ = press("a", wait)
    report(played == [CHOICE] and [c for _, c in moved][-1:] == [(STACK, SUPERS - 1)],
           f"YES: sounds {[hex(s) for s in played]}, counts {moved}, letters from {changes[:1]} to {changes[-1:]}")
    compare(4)
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
