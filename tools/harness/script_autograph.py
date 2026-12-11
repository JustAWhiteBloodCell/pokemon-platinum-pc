"""Command 299, the autograph screen (script-commands/200-299.md, Command 299), from the house state of
script_commands.py: as
the test-bed script's 73 starts, her script after 73 is rewritten to 299 and a cry, and save block 0 + 0x5000-0x6FFF
may be filled with 0xFF. Touches are held 6 frames (the screen takes a press only after its animation). The screen
asks for an autograph drawn on the touch screen, with DONE (touched at 228, 181); DONE asks whether it is right, YES
the top button (224, 64) and NO below it (read off the screen; the explainer gave the rectangles). Checked, each from
a fresh load:
- no touch, or DONE alone: no cry in 900 frames;
- the area filled, DONE then YES with nothing drawn: the cry, and the 0x600 bytes at block 0 + 0x5BA8 all 0;
- a stroke drawn, then DONE and YES: the cry, and block 0 differs from the blank autograph's run only inside those
  0x600 bytes, some of them not 0.
The explainer named the routines and the overlay (72). About 1 min. usage: run.sh script_autograph.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

AUTOGRAPH, CRY, FRAMES, HOLD = 299, 76, 900, 6
BLOCK0, BLOCK_SIZE, PLAY_TIME = 0x0227E1B0, 0x20000, range(0x8A, 0x8E)
FILL_AT, FILL_SIZE = 0x5000, 0x2000
CANVAS, CANVAS_SIZE = 0x5BA8, 0x600
DONE, YES = (228, 181), (224, 64)
STROKE = [(60 + 6 * i, 120 + (i % 5) * 4) for i in range(20)]


def touches(*steps: tuple[int, list[tuple[int, int]]]) -> dict:
    keys = {}
    for at, points in steps:
        if len(points) == 1:
            keys[at], keys[at + HOLD] = points[0], None
        else:
            keys.update({at + i: p for i, p in enumerate(points)})
            keys[at + len(points)] = None
    return keys


def ran(nds: Nds, keys: dict, fill: bool = False) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            if fill:
                nds.write(BLOCK0 + FILL_AT, b"\xff" * FILL_SIZE)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(AUTOGRAPH, CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, AUTOGRAPH): lambda a, s: got.setdefault("at", frame[0]),
             sc.CRY: lambda a, s: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f in keys:
            nds.touch(*keys[f]) if keys[f] else nds.touch(None)
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["save"] = nds.read(BLOCK0, BLOCK_SIZE)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    canvas = range(CANVAS, CANVAS + CANVAS_SIZE)

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    for name, keys in (("no touch", {}), ("DONE alone", touches((200, [DONE])))):
        got = ran(nds, keys)
        check(f"{name}: no cry in {FRAMES} frames", got.get("at") == 1 and "cry" not in got, got.get("cry"))
    blank = ran(nds, touches((200, [DONE]), (300, [YES])), fill=True)
    check("blank, DONE, YES: the cry, the canvas all 0", "cry" in blank
          and not any(blank["save"][i] for i in canvas), blank.get("cry"))
    drawn = ran(nds, touches((200, STROKE), (260, [DONE]), (360, [YES])), fill=True)
    changed = {i for i in range(BLOCK_SIZE) if drawn["save"][i] != blank["save"][i]} - set(PLAY_TIME)
    check("a stroke, DONE, YES: the cry, changes only in the canvas", "cry" in drawn and changed
          and changed <= set(canvas), (drawn.get("cry"), len(changed), sorted(map(hex, changed))[:4]))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
