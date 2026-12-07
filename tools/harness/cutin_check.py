#!/usr/bin/env python3
"""Checks command 197's cut-in (docs/re/field-moves.md, Cut-in) and the engine's pictures of it
(docs/design/field-moves.md).

From the house state of script_commands.py, the test-bed script is rewritten as script_fieldmove.py does: Turtwig and
Piplup given, then `197 0`. The run hooks the cut-in's step routine (0x02244004, its work in r1) and logs, every
frame from 197, the work's state (+0), its window (+0x44 x1, +0x48 x2, +0x4C y1, +0x50 y2, fx32) and the Pokémon
sprite's x (the vector at the sprite the work points to at +0x1E8). Claims checked:

- the window and the Pokémon's x at the frames in tests/cut_in_test.cpp's table;
- each state's first frame: 3 at 5, 4 at 13, 5 at 25, 6 at 55, 7 at 61, 8 at 73, 9 at 89, 10 at 103, 11 at 113,
  12 at 115, 13 at 117 (frame 1 is the one after 197's; the cry comes at 73, as script_fieldmove.py has it).

With ENGINE_DIR, the pictures cut_in_test writes with PT_CUTIN_PICTURES (eNNN.ppm, magenta where clear): the game's
top screen after frame NNN + 1 is drawn is compared with eNNN in each pixel the engine does not leave clear, at 5 bits
a colour. Prints the count that differ at each frame, and fails if any frame has more than ALLOWED.

About 1 min. usage: run.sh cutin_check.py ROM [ENGINE_DIR]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_fieldmove as fm  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

STEP = 0x02244004
ALLOWED = 0
STATES = {3: 5, 4: 13, 5: 25, 6: 55, 7: 61, 8: 73, 9: 89, 10: 103, 11: 113, 12: 115, 13: 117}
LOGGED = [(5, 254, 95, 97, 296), (7, 190, 95, 97, 296), (11, 62, 95, 97, 296), (13, 0, 95, 97, 296), (15, 0, 93, 99, 296),
          (23, 0, 65, 127, 296), (25, 0, 56, 136, 296), (55, 0, 56, 136, 296), (57, 0, 56, 136, 232), (59, 0, 56, 136, 168),
          (61, 0, 56, 136, 192), (63, 0, 56, 136, 160), (71, 0, 56, 136, 130), (73, 0, 56, 136, 128), (89, 0, 56, 136, 128),
          (91, 0, 56, 136, 126), (101, 0, 56, 136, 2), (103, 0, 56, 136, -62), (105, 0, 57, 135, -62), (111, 0, 84, 108, -62),
          (113, 0, 88, 104, -62)]


def fx(nds: Nds, a: int) -> float:
    return struct.unpack("<i", nds.read(a, 4))[0] / 4096


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    engine = Path(sys.argv[2]) if len(sys.argv) > 2 else None
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patch = fm.TP + words(197, 0) + fm.END
    hit, work = [], []
    nds.hook("exec", sc.handler(nds, 73), lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, patch))
    nds.hook("exec", sc.handler(nds, 197), lambda a, n: hit.append(nds.frame))
    nds.hook("exec", STEP, lambda a, n: work.append(nds.register("r1")))
    nds.hold("a")
    for f in range(200):
        if hit:
            break
        if f == 4:
            nds.hold()
        nds.run(1)
    start = hit[0]
    log, first, diffs = {}, {}, {}
    for k in range(1, 124):
        drawn = engine is not None and k % 2 == 1 and 21 <= k <= 121
        nds.run(1, render=1 if drawn else 0)
        if work:
            w = work[-1]
            state = nds.u32(w)
            first.setdefault(state, k)
            spr = nds.u32(w + 0x1E8)
            px = fx(nds, spr) if spr else None
            log[k] = (int(fx(nds, w + 0x44)), int(fx(nds, w + 0x4C)), int(fx(nds, w + 0x50)), px)
        if drawn:
            ours = engine / f"e{k - 1:03d}.ppm"
            if ours.exists():
                e = ours.read_bytes().split(b"\n", 1)[1]
                g = nds.screens()
                n = 0
                for i in range(256 * 192):
                    er, eg, eb = e[3 * i:3 * i + 3]
                    if (er, eg, eb) == (255, 0, 255):
                        continue
                    if any(a >> 3 != b >> 3 for a, b in zip(g[3 * i:3 * i + 3], (er, eg, eb))):
                        n += 1
                diffs[k - 1] = n
    for f, x1, y1, y2, px in LOGGED:
        got = log.get(f)
        check(f"frame {f}", got is not None and got[:3] == (x1, y1, y2) and (f >= 113 or got[3] == px), got)
    check("state frames", all(first.get(s) == f for s, f in STATES.items()), first)
    if engine is not None:
        print("pixels differing, by frame:", diffs)
        check("pictures", diffs and all(n <= ALLOWED for n in diffs.values()), max(diffs.values()) if diffs else None)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
