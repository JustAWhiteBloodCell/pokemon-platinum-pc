"""The Frontier's key reads (frontier-scripts.md, Text): the game runs the scene once a pass of two frames, so a key
is read on every second frame. In the Battle Factory's scene, started as in frontier_factory_cases.py, the first
103 is overwritten with 103 19, then message 16 0x10 (which waits for A), then either the YES/NO box (31 into
0x8000) or a menu of two rows giving 5 and 6 (27 1 1 0 1 0x8000, 28 0 0 5, 28 1 0 6, 29), then 61 copies 0x8000 to
the field's 0x40B7, and 85 and 1 end it. Each case presses keys counted in frames from the box's command (31 or
29) and checks the answer and the frame 85 runs in:
- a one-frame A on a pass frame is answered, and the script goes on two frames after it for the YES/NO box, four
  for the menu (whose 27 yields a pass, so its pass frames are the other parity);
- a one-frame A on the other frame is not read at all;
- down then A, and B, give their answers.
About 3 min. usage: run.sh frontier_text_keys.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import frontier_factory_cases as fc  # noqa: E402
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

MESSAGE, YES_NO, MENU, ROW, SHOW, COPY, SOUND = 16, 31, 27, 28, 29, 61, 85
ANSWER, KEPT = 0x8000, 0x40B7
MENU_PROGRAM = (words(MENU) + bytes([1, 1, 0, 1]) + words(ANSWER, ROW, 0, 0, 5, ROW, 1, 0, 6, SHOW))
BOXES = {YES_NO: words(YES_NO, ANSWER) + bytes([0]), SHOW: MENU_PROGRAM}
NOT_READ = None
# (box, presses as (frame after the box's command, key, frames held), the answer, frames from the last press to 85)
CASES = [
    (YES_NO, [(22, "a", 1)], 0, 2),
    (YES_NO, [(21, "a", 1)], NOT_READ, None),
    (YES_NO, [(22, "down", 2), (32, "a", 2)], 1, None),
    (YES_NO, [(22, "b", 2)], 1, None),
    (SHOW, [(22, "a", 1)], 5, 4),
    (SHOW, [(21, "a", 1)], NOT_READ, None),
    (SHOW, [(22, "down", 2), (32, "a", 2)], 6, None),
    (SHOW, [(22, "b", 2)], 0xFFFE, None),
]
WATCHED = 60  # frames after the last press


def ran(nds: Nds, at: dict, box: int, presses: list) -> tuple:
    by_address = {a: k for k, a in at.items()}
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"on": False, "done": False, "log": [], "frame": 0}

    def on73(addr, size):
        if got["on"]:
            return
        got["on"] = True
        for v in (0x40B8, 0x40B9, 0x4003, KEPT):
            nds.w16(sc.variable(v), 0)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(504, fc.SCENE) + bytes([fc.FACTORY]) + words(fc.END))

    def on103(addr, size):
        if got["done"]:
            return
        got["done"] = True
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == fc.CASE)
        nds.write(pc - 2, words(fc.CASE) + bytes([19, 0, 0]) + words(0x8007, MESSAGE, 0x10) + BOXES[box]
                  + words(COPY, KEPT, ANSWER, SOUND, 0x5DC, fc.END))

    def command(addr, size):
        if got["done"]:
            got["log"].append((got["frame"], by_address[addr]))

    for a in at.values():
        nds.hook("exec", a, command)
    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", at[fc.CASE], on103)
    opened = None
    held = {}
    for f in range(2000):
        got["frame"] = f
        if opened is None:
            seen = [g for g, k in got["log"] if k == box]
            opened = seen[0] if seen else None
        keys = []
        if f < 4 or (opened is None and f > 40 and f % 30 < 2):
            keys = ["a"]  # through the counter's talk and the message
        elif opened is not None:
            for at_frame, key, frames in presses:
                if opened + at_frame <= f < opened + at_frame + frames:
                    keys.append(key)
        nds.hold(*keys)
        held[f] = keys
        nds.run(1)
        if opened is not None and f > opened + presses[-1][0] + WATCHED:
            break
    nds.hold()
    for a in list(at.values()) + [sc.handler(nds, 73), at[fc.CASE]]:
        nds.hook("exec", a, None)
    sound = [g for g, k in got["log"] if k == SOUND]
    return opened, (sound[0] if sound else None), nds.u16(sc.variable(KEPT))


def main() -> int:
    at = {k: a for a, k in ff.handlers(Path(sys.argv[1]).read_bytes()).items()}
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for box, presses, answer, after in CASES:
        opened, sound, kept = ran(nds, at, box, presses)
        last = presses[-1][0]
        if answer is NOT_READ:
            ok = opened is not None and sound is None
        else:
            ok = sound is not None and kept == answer and (after is None or sound - opened - last == after)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {box} {presses}: opened {opened}, 85 at {sound}, answer {kept:#x}",
              flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
