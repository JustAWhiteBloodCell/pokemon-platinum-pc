"""The Hall of Fame scene 176 opens (field-menus.md, The Hall of Fame), from script_fame_write.py's set-up: the house
state, the test-bed script rewritten to give Turtwig at level 5, an egg of Chimchar and Chimchar at level 7, then
`176` and 2. Frames are counted from 176's handler; A is held for 2 frames from frame +PRESS (1000 by default).
Logged each frame after 176: window 0 (WIN0H, WIN0V), the main engine's master brightness and the first sprites'
places (x and y of the top left, and the tile); cries, music and bank 351's entries as they are fetched (0x0200B1B8,
r1; other banks' fetches are logged too). Checked:
- music 0x493 at +15; the brightness from black (16) to 0 from +20 to +52, a 16th every 2 frames;
- member 0: the window's right edge 4 at +57, the window 24-120 x 32-160 at +84 with the sprite's top left at
  (32, 56); its cry at +126; entries 0, 1 and 4 at +127, +171 and +212; the window's top 25 at +280;
- member 1 (the egg is left out): the window 136-232 at +399, its cry at +441;
- the group: the window 88-168 x 0-6 at +629, 24-168 at +656, the screen's width at +710; entries 12 and 13 at
  +710 and +713; the first member's sprite x from -55 at +758 to 120 at +772, 25 a step of 2 frames;
- after A: the window closes from +PRESS+4 (27-165) to +PRESS+27 (96-96); the brightness 8 at +PRESS+31, 16 at
  +PRESS+33.
With PICTURES (a folder), the upper screen at the frames in SHOTS, as fame-FRAME.ppm. These are the game's pictures:
they stay in build/. About 1 min. usage: run.sh menu_fame.py ROM [PICTURES [PRESS]]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

MUSIC, FETCH = 0x02004550, 0x0200B1B8
WIN0H, WIN0V, BRIGHT_MAIN, OAM = 0x04000040, 0x04000044, 0x0400006C, 0x07000000
BLACK, HALF_BLACK, FAME_MUSIC = 0x8010, 0x8008, 0x493
SHOTS = (60, 100, 160, 260, 300, 400, 640, 700, 880)
HIDDEN, SPRITES, FIRST_SPRITE = 2, 8, 4  # OAM: the hide mode; the entries logged; the first the scene uses
PRESS_FOR = 2


def sprites(nds):
    """(x, y, tile) of the first OAM entries that are not hidden, x and y signed."""
    data = nds.read(OAM, 8 * SPRITES * 2)
    out = []
    for i in range(SPRITES * 2):
        a0, a1, a2 = struct.unpack_from("<3H", data, 8 * i)
        if (a0 >> 8) & 3 == HIDDEN:
            continue
        y, x = a0 & 0xFF, a1 & 0x1FF
        out.append((i, x - 512 if x >= 256 else x, y - 256 if y >= 192 else y, a2 & 0x3FF))
    return tuple(out)


def main():
    pictures = Path(sys.argv[2]) if len(sys.argv) > 2 and sys.argv[2] else None
    press = int(sys.argv[3]) if len(sys.argv) > 3 else 1000
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, start, events = [0], [None], []

    def now():
        return None if start[0] is None else frame[0] - start[0]

    def on_script(a, n):
        party = words(150, 387, 5, 0, 0x800C) + words(151, 390, 11) + words(150, 390, 7, 0, 0x800C)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, party + words(176) + words(2))

    def on_clear(a, n):
        if start[0] is None:
            start[0] = frame[0]

    def logged(kind, register):
        return lambda a, n: now() is not None and events.append((now(), kind, nds.register(register)))

    hooks = {sc.handler(nds, 73): on_script, sc.handler(nds, 176): on_clear, sc.CRY: logged("cry", "r0"),
             MUSIC: logged("music", "r1"), FETCH: logged("entry", "r1")}
    for address, call in hooks.items():
        nds.hook("exec", address, call)
    if pictures:
        pictures.mkdir(parents=True, exist_ok=True)
    regs, last = {}, None
    nds.hold("a")
    for f in range(press + 400 if press else 1200):
        frame[0] = f
        t = now()
        if f == 4 or (t is not None and t == press + PRESS_FOR):
            nds.hold()
        if t is not None and t == press:
            nds.hold("a")
        shoot = pictures is not None and t is not None and t + 1 in SHOTS
        nds.run(1, render=2 if shoot or (pictures is not None and t is not None and t in SHOTS) else 0)
        if pictures is not None and t in SHOTS:
            (pictures / f"fame-{t}.ppm").write_bytes(b"P6\n256 192\n255\n" + bytes(nds.screens())[:256 * 192 * 3])
        if t is not None:
            r = (nds.u16(WIN0H), nds.u16(WIN0V), nds.u16(BRIGHT_MAIN), sprites(nds))
            regs[t] = r
            if r != last:
                print(t, hex(r[0]), hex(r[1]), hex(r[2]), r[3][:2])
                last = r
    for e in events:
        print(*e)

    def check(what, ok):
        print(("ok   " if ok else "FAIL ") + what)
        return ok

    def window(t):
        h, v = regs[t][0], regs[t][1]
        return h >> 8, h & 0xFF, v >> 8, v & 0xFF

    def seen(kind, value):
        return [t for t, k, v in events if k == kind and v == value]

    fine = [
        check("music 0x493 at +15", seen("music", FAME_MUSIC) == [15]),
        check("black to 0 from +20 to +52, a 16th every 2 frames",
              all(regs[20 + 2 * k][2] == BLACK - k for k in range(16)) and regs[52][2] == 0),
        check("member 0's window right edge 4 at +57, 24-120 x 32-160 at +84",
              window(57)[1] == 4 and window(84) == (24, 120, 32, 160)),
        check("member 0's sprite at (32, 56) at +84", regs[84][3][0][1:3] == (32, 56)),
        check("cries at +126 and +441", [t for t, k, v in events if k == "cry"] == [126, 441]),
        check("entries 0, 1 and 4 at +127, +171, +212",
              seen("entry", 0)[:1] == [127] and seen("entry", 1)[:1] == [171] and seen("entry", 4)[:1] == [212]),
        check("member 0's window top 25 at +280", window(280)[2] == 25),
        check("member 1's window 136-232 at +399", window(399)[:2] == (136, 232)),
        check("the group's window 88-168 x 0-6 at +629, 24-168 at +656, 0-255 at +710",
              window(629) == (88, 168, 0, 6) and window(656) == (88, 168, 24, 168) and window(710)[:2] == (0, 255)),
        check("entries 12 and 13 at +710 and +713", seen("entry", 12)[:1] == [710] and seen("entry", 13)[:1] == [713]),
        check("the first member's sprite from x -55 at +758 to 120 at +772",
              any(s[1] == -55 for s in regs[758][3]) and any(s[1] == 120 for s in regs[772][3])),
    ]
    if press:
        fine += [
            check("the window closes from +PRESS+4 to 96-96 at +PRESS+27",
                  window(press + 3)[2:] == (24, 168) and window(press + 4)[2:] == (27, 165)
                  and window(press + 27)[2:] == (96, 96)),
            check("black 8 at +PRESS+31, 16 at +PRESS+33",
                  regs[press + 31][2] == HALF_BLACK and regs[press + 33][2] == BLACK),
        ]
    print("all ok" if all(fine) else "some checks failed")


main()
