"""Command 602's balls on the Hall of Fame machine (script-commands/600-699.md, Command 602), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to a warp (190) to zone 187 at
(8, 6), where the machine is in view, a wait of 60 frames, `602 V` and a wait of 30. Logged each frame from 602 (S):
whether the upper screen's pixels over the machine's tray (x 112-143, y 34-57) change. Checked for V 1, 3 and 6, each
from a fresh load: the tray changes at S + 7 + 34 n for each ball n below V, then from G = S + 5 + 34 V (the balls'
animation, bm_anime member 31: 68 frames, four a picture, a frame every 2) at G + 8 k for k 1 to 16, and at G + 136,
when the balls are gone; nothing else changes from S + 3. Overlay 6's table of the balls' places (0x022498E4, which
the explainer named) is read 10 frames after 602 and checked. About 2 min. usage: run.sh script_league_balls.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ZONE, AT_X, AT_Z, LEAGUE_PROP, WAIT = 187, 8, 6, 602, 3
FIRST_BALL, BALL_EVERY, GLOW_FROM, PICTURE_FRAMES, PICTURES, GLOW_FRAMES = 7, 34, 5, 8, 16, 136
TRAY_X, TRAY_Y, WATCH_FROM = (112, 144), (34, 58), 3
TABLE, ACROSS, UP, DEEP = 0x022498E4, 0x4800, 0xC000, 0x4800
PLACES = [(x, UP, z) for z in (-DEEP, 0, DEEP) for x in (-ACROSS, ACROSS)]


def changes(nds: Nds, value: int) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(a, n):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, ZONE, 0, AT_X, AT_Z, 0) + words(WAIT, 60, 0x8000) +
                  words(LEAGUE_PROP, value) + words(WAIT, 30, 0x8000) + words(2))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", sc.handler(nds, LEAGUE_PROP), lambda a, n: got.setdefault("start", frame[0]))
    nds.hold("a")
    last, seen, table = None, [], None
    end = GLOW_FROM + BALL_EVERY * value + GLOW_FRAMES + 20
    for f in range(2000):
        frame[0] = f
        if f == 4:
            nds.hold()
        t = f - got["start"] if "start" in got else None
        if t == 10:
            table = struct.unpack("<18i", bytes(nds.read(TABLE, 72)))
        nds.run(1, render=2 if t is not None and t >= WATCH_FROM - 1 else 0)
        if t is not None and t >= WATCH_FROM:
            s = bytes(nds.screens())
            tray = b"".join(s[(y * 256 + TRAY_X[0]) * 3:(y * 256 + TRAY_X[1]) * 3] for y in range(*TRAY_Y))
            if last is not None and tray != last:
                seen.append(t)
            last = tray
            if t >= end:
                break
    nds.hook("exec", sc.handler(nds, 73), None)
    nds.hook("exec", sc.handler(nds, LEAGUE_PROP), None)
    return seen, table


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for value in (1, 3, 6):
        seen, table = changes(nds, value)
        glow = GLOW_FROM + BALL_EVERY * value
        want = ([FIRST_BALL + BALL_EVERY * n for n in range(value)] +
                [glow + PICTURE_FRAMES * k for k in range(1, PICTURES + 1)] + [glow + GLOW_FRAMES])
        ok = seen == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} V {value}: the tray changes at S + {seen}" + ("" if ok else f", not {want}"),
              flush=True)
        places = [tuple(table[3 * n:3 * n + 3]) for n in range(len(PLACES))] if table else None
        ok = places == PLACES
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} V {value}: the balls' places {places}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
