#!/usr/bin/env python3
"""What a member's menu and SWITCH do on the game's party screen (docs/design/field-menus.md, A member's menu, Switching
two members), and the engine's pictures of them beside the game's.
From grass-jit.dst with a party of three (Turtwig, Starly with a berry, Bidoof fainted, all with the first one's
name), X and A open the party screen; then the menu, SWITCH onto the second member, frame by frame, and the three ways
to give up. Prints each key's sounds, texts and party changes by frame, and writes the pictures to OUT (never in the
repository). CASE: column, SWITCH onto the third member, in the first's column; egg, the menu with the second member
an egg.

With OURS, the folder field_menu_test wrote under PT_SWITCH_PICTURES, each picture of both is compared at 5 bits a
colour, without the members' icons, which move on their own clock, and any difference exits 1. No emulator runs then.
About 40 s without the JIT.
usage: run.sh tools/harness/menu_switch.py ROM OUT [CASE] | menu_switch.py --compare OUT OURS
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

WIDTH, HEIGHT = 256, 192
ICONS = ((30, 16), (158, 24), (30, 64), (158, 72), (30, 112), (158, 120))  # the icons' centres (Party screen)
ICON_HALF = 20                                                             # with the hop and the chosen one's 2 pixels
SLIDE_OUT, SLIDE_IN, SLIDE_STEPS = 8, 42, 16                               # pictures of the swap, two frames a step
PRINT_LINE, PLAY_SOUND = (0x0200B1EC, 0x0200B1B8), 0x02005748              # a bank's entry in r1, a sound in r0
EGG_BIT = 1 << 30                                                          # of the IV word (saves.md, Party entry)


def ppm(path: Path) -> bytes:
    data = path.read_bytes()
    head = re.match(rb"P6\s+(\d+)\s+(\d+)\s+255\s", data)
    if not head or (int(head[1]), int(head[2])) != (WIDTH, HEIGHT):
        raise ValueError(f"{path}: not a {WIDTH} x {HEIGHT} picture")
    return data[head.end():]


def slide(name: str) -> int:
    """How far the first two panels are out in this picture."""
    if not name.startswith("swap-"):
        return 0
    k = int(name[5:])
    if k < SLIDE_IN:
        return 8 * max(0, min(SLIDE_STEPS, (k - SLIDE_OUT) // 2 + 1))
    return 8 * max(0, SLIDE_STEPS - 1 - (k - SLIDE_IN) // 2)


def compare(theirs: Path, ours: Path) -> int:
    failed = compared = 0
    for path in sorted(ours.glob("*.ppm")):
        if not (theirs / path.name).exists():
            continue
        a, b, out = ppm(theirs / path.name), ppm(path), slide(path.stem)
        icons = [(x + (-out if n == 0 else out if n == 1 else 0), y) for n, (x, y) in enumerate(ICONS)]
        apart = [(x, y) for y in range(HEIGHT) for x in range(WIDTH)
                 if any(p >> 3 != q >> 3 for p, q in zip(a[3 * (y * WIDTH + x):][:3], b[3 * (y * WIDTH + x):][:3]))
                 and not any(abs(x - i) <= ICON_HALF and abs(y - j) <= ICON_HALF for i, j in icons)]
        compared += 1
        failed += bool(apart)
        if apart:
            xs, ys = [p[0] for p in apart], [p[1] for p in apart]
            print(f"{path.stem}: {len(apart)} pixels differ, x {min(xs)}-{max(xs)}, y {min(ys)}-{max(ys)}")
    print(f"menu_switch: {compared} pictures compared, {failed} with a difference")
    return 1 if failed or not compared else 0


def play(rom_path: str, out: Path, case: str) -> None:
    import battle_turns as bt
    import evolution_battle as eb
    from nds import Nds
    from ndsfs import Rom

    out.mkdir(parents=True, exist_ok=True)
    rom = Rom(Path(rom_path).read_bytes())
    n = Nds(rom_path, rtc=(2026, 1, 1, 12, 5, 0), jit=False)
    n.load(bt.STATES / "grass-jit.dst")
    party, entry = eb.PARTY, eb.ENTRY
    for i in (1, 2):
        n.write(party + entry * i, n.read(party, entry))
    n.write(party - 4, bytes([3]))
    eb.member(n, party, eb.Case(387, 13, 387, moves=(33, 15, 148, 45)), rom, 387, (30, 36))
    eb.member(n, party + entry, eb.Case(396, 9, 396, personality=0x10055, moves=(33, 45), item=155), rom, 396, (9, 25))
    eb.member(n, party + 2 * entry, eb.Case(399, 21, 399, personality=0x200AA), rom, 399, (0, 50))
    if case == "egg":
        pid, flags, sections, values = eb.decoded(n, party + entry)
        word = int.from_bytes(sections["B"][0x10:0x14], "little") | EGG_BIT
        sections["B"][0x10:0x14] = word.to_bytes(4, "little")
        eb.encode(n, party + entry, pid, flags, sections, values)
    n.run(10)
    frame, log = [0], []
    for at in PRINT_LINE:
        n.hook("exec", at, lambda a, s: log.append((frame[0], "text", n.register("r1"))))
    n.hook("exec", PLAY_SOUND, lambda a, s: log.append((frame[0], "sound", hex(n.register("r0")))))

    def members() -> tuple:
        return tuple(n.u32(party + entry * i) for i in range(3))

    def shot(name: str) -> None:
        picture = bytes(n.screens()[:WIDTH * HEIGHT * 3])
        (out / f"{name}.ppm").write_bytes(b"P6 %d %d 255\n" % (WIDTH, HEIGHT) + picture)

    def go(key: str, wait: int, name: str = "", every: bool = False) -> None:
        log.append((frame[0], "key", key))
        before = members()
        n.hold(key)
        for f in range(wait):
            if f == 2:
                n.hold()
            n.run(1, render=1 if every or (name and f + 1 == wait) else 0)
            frame[0] += 1
            if every:
                shot(f"{name}-{f:03}")
            now = members()
            if now != before:
                log.append((frame[0], "party", " ".join(hex(p) for p in now)))
                before = now
        if name and not every:
            shot(name)
        for line in log:
            print(*line)
        log.clear()

    def to_switch() -> None:  # from the member's menu open: CANCEL, ITEM, SWITCH
        for _ in range(3):
            go("up", 10)

    go("x", 30)
    go("a", 90, "party")
    if case == "egg":
        go("right", 20)
        go("a", 40, "egg-menu")
        for _ in range(2):
            go("down", 10)
        go("a", 40, "egg-third")
        n.close()
        return
    go("a", 40, "menu")
    to_switch()
    go("a", 40, "switch")
    if case == "column":
        go("down", 20, "column-second")
        go("a", 80, "column", every=True)
        n.close()
        return
    go("right", 20, "second")
    go("a", 80, "swap", every=True)
    for give_up in (("b",), ("a",), ("down", "down", "down", "a")):
        go("a", 40)
        to_switch()
        go("a", 40)
        for key in give_up[:-1]:
            go(key, 20)
        go(give_up[-1], 40, f"gave-up-{len(give_up)}{give_up[-1]}")
    n.close()


def main() -> int:
    if len(sys.argv) == 4 and sys.argv[1] == "--compare":
        return compare(Path(sys.argv[2]), Path(sys.argv[3]))
    if len(sys.argv) not in (3, 4) or (len(sys.argv) == 4 and sys.argv[3] not in ("column", "egg")):
        print(__doc__)
        return 2
    play(sys.argv[1], Path(sys.argv[2]), sys.argv[3] if len(sys.argv) == 4 else "")
    return 0


if __name__ == "__main__":
    sys.exit(main())
