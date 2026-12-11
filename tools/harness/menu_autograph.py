"""Command 299's autograph screen (docs/design/field-menus.md, The autograph screen): the game's screens in each case,
to check the engine's drawing against, and where a drawn point is kept. From the house state of script_commands.py,
as the test-bed script's 73 starts, the script after it is rewritten to 299 and a cry, and save block 0 + 0x5000 to
0x6FFF is filled with 0xFF. Each case's inputs start OPEN frames after 299, GAP frames apart (more where a case
waits): a touch held HOLD
frames, a stroke (a list of points, one a frame) or a key held 2 frames. Each case takes both screens SHOT frames after
its last input and logs the sounds the game starts (0x02005748), the sprites each screen shows, and, where the cry
came (the screen ended), the canvas's bytes at block 0 + 0x5BA8 that are not 0, as offset:byte.

With DIR, the game's screens are written there as CASE.game.top.ppm and CASE.game.bottom.ppm, and where DIR holds the
engine's CASE.top.ppm or CASE.bottom.ppm (magenta where the engine draws nothing), every other pixel must equal the
game's at 5 bits a colour; where a case ends, the canvas is written as CASE.game.canvas.bin and must equal the engine's
CASE.canvas.bin where DIR holds it. About 3 min. usage: run.sh menu_autograph.py ROM DIR [CASE...]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import menu_phrase as mp  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

AUTOGRAPH, CRY = 299, 76
PLAY_SOUND = 0x02005748
OPEN, GAP, SHOT, HOLD = 120, 100, 40, 6
BLOCK0, FILL_AT, FILL_SIZE = 0x0227E1B0, 0x5000, 0x2000
CANVAS, CANVAS_SIZE = 0x5BA8, 0x600
DONE, YES, NO = (228, 181), (224, 64), (224, 104)  # script_autograph.py's DONE and YES; NO read off the screen
LINE = [(40 + 4 * i, 80 + 2 * i) for i in range(30)]
FLAT = [(30 + 6 * i, 120) for i in range(25)]
# Strokes of other slopes and ways, for the line's steps.
SLOPES = ([(40 + 3 * i, 76 + i) for i in range(15)], [(40 + 2 * i, 95 + 3 * i) for i in range(12)],
          [(200 - 5 * i, 80 + 2 * i) for i in range(20)], [(60 + 7 * i, 130 - 3 * i) for i in range(12)])

# name: inputs after the screen opens, each a key name, a touch (x, y), a stroke [(x, y), ...] or a number of frames
# more to wait
CASES = {
    "open": (),
    "stroke": (LINE,),
    "strokes": (LINE, FLAT),
    "done": (LINE, DONE),
    "done-no": (LINE, DONE, NO),
    "done-yes": (LINE, DONE, YES),
    "redo-yes": (LINE, DONE, NO, 100, YES),
    "redo-no": (LINE, DONE, NO, 100, NO),
    "redo-yes-draw": (LINE, DONE, NO, 100, YES, FLAT),
    "slopes-yes": SLOPES + (DONE, YES),
    "dot-yes": ([(100, 100)] * 2, DONE, YES),
    "dot2-yes": ([(140, 120)] * 2, DONE, YES),
    "keys": ("a", "b", "up"),
}


def run_case(nds: Nds, inputs: tuple) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patched, frame, sounds, opened, cried = [], [0], [], [], []

    def on73(addr, size):
        if not patched:
            patched.append(1)
            nds.write(BLOCK0 + FILL_AT, b"\xff" * FILL_SIZE)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(AUTOGRAPH, CRY, 1, 0, 2))

    def sound(addr, size):
        if opened:
            sounds.append((frame[0] - opened[0], nds.register("r0")))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, AUTOGRAPH): lambda a, s: opened.append(frame[0]),
             PLAY_SOUND: sound, sc.CRY: lambda a, s: cried.append(frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    schedule, total = {}, None
    for f in range(OPEN + GAP * len(inputs) + SHOT + 600):
        frame[0] = f
        if f == 4:
            nds.hold()
        if opened and total is None:
            at = opened[0] + OPEN
            for x in inputs:
                if isinstance(x, int):
                    at += x
                    continue
                if isinstance(x, list):
                    schedule.update({at + i: ("touch", p) for i, p in enumerate(x)})
                    schedule[at + len(x)] = ("release", None)
                elif isinstance(x, tuple):
                    schedule[at], schedule[at + HOLD] = ("touch", x), ("release", None)
                else:
                    schedule[at], schedule[at + 2] = ("key", x), ("release", None)
                at += GAP + (len(x) if isinstance(x, list) else 0)
            total = at + SHOT
        if f in schedule:
            kind, x = schedule[f]
            if kind == "touch":
                nds.touch(*x)
            elif kind == "key":
                nds.hold(x)
            else:
                nds.hold()
                nds.touch(None)
        last = total is not None and f + 1 == total
        nds.run(1, render=2 if last else 0)
        if last:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    rgb = nds.screens()
    half = mp.W * mp.H * 3
    canvas = nds.read(BLOCK0 + CANVAS, CANVAS_SIZE)
    return {"top": rgb[:half], "bottom": rgb[half:], "sounds": sounds, "cried": cried[0] - opened[0] if cried else None,
            "canvas": [(i, b) for i, b in enumerate(canvas) if b] if cried else None,
            "sprites": {s: mp.shown_sprites(nds, s) for s in mp.OAM}}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    folder = Path(sys.argv[2])
    folder.mkdir(parents=True, exist_ok=True)
    chosen = sys.argv[3:]
    failed = False
    for name, inputs in CASES.items():
        if chosen and name not in chosen:
            continue
        got = run_case(nds, inputs)
        line = []
        for screen in ("top", "bottom"):
            (folder / f"{name}.game.{screen}.ppm").write_bytes(b"P6\n256 192\n255\n" + got[screen])
            ours = mp.ppm(folder / f"{name}.{screen}.ppm")
            if ours is None:
                line.append(f"{screen}: no engine picture")
                continue
            shown, differ = mp.compare(ours, got[screen])
            failed |= differ != 0 or shown == 0
            line.append(f"{screen}: {differ} of {shown} pixels differ")
        if got["canvas"] is not None:
            game = bytearray(CANVAS_SIZE)
            for i, b in got["canvas"]:
                game[i] = b
            (folder / f"{name}.game.canvas.bin").write_bytes(bytes(game))
            ours = folder / f"{name}.canvas.bin"
            if ours.exists():
                differ = sum(a != b for a, b in zip(ours.read_bytes(), game))
                failed |= differ != 0
                line.append(f"canvas: {differ} of {CANVAS_SIZE} bytes differ")
        sounds = ", ".join(f"{f}:{s:#x}" for f, s in got["sounds"]) or "none"
        shown = got["canvas"][:40] if got["canvas"] is not None else None
        canvas = "" if shown is None else " canvas " + " ".join(f"{i:#x}:{b:#04x}" for i, b in shown)
        print(f"{name}: {'; '.join(line)}; sprites top {got['sprites']['top']} bottom {got['sprites']['bottom']}; "
              f"sounds {sounds}; cry {got['cried']}{canvas}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
