"""Commands 705/706 (the SAVE script's info window), 397/398 (the clock in the message box), 600/601 (the player's
saving look) and 399 in a talk (game-scripts.md, those commands), from the house state of script_commands.py: as the
test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's commands, then the test-bed person's message 11 (44), a wait for A
(49) and the end. A case's drawing is the bounding box of the pixels of both screens that differ from the same script
without the case's commands, 20, 40 and 80 frames on. Checked, each from a fresh load:
- 705: a box at (2, 2)-(117, 77) of the top screen, at each frame; the next command starts 5 frames after 705, and 6
  when 705 starts 3 frames later (after `400 1`), the parity of O75;
- 705, 706: no difference left in that box; 706 does not hold the script;
- 397 after the message: a box inside (240, 174)-(249, 183), the message box's bottom right corner; 397, 398: none;
  the next command starts one frame after 397 and in 398's frame;
- 600: the player's record (0x022A1A18) changes look from 0 to 198 by the next command, one frame later, and a box
  shows where the player stands; 600, 601: look 0 again by the next command, two frames after 601; no box;
- 399 7 in a talk: the result pointer (environment + 0x34) is 0 as 399's write starts, and the next command runs in
  the same frame.
About 2 min. usage: run.sh script_saveinfo.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORD, LOOK = 0x022A1A18, 0x10
STORE = 0x02043F60
SHOTS = (20, 40, 80)
MESSAGE = words(44) + bytes([11])
TAIL = words(49, 2)


def run(nds: Nds, patch: bytes) -> tuple[list, dict]:
    """The commands as they start (command, frame, player's look), and both screens at SHOTS."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, shots = [0], [], {}
    hooks = {sc.handler(nds, 73): lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)}
    for c in (705, 706, 44, 49, 397, 398, 399, 400, 600, 601):
        hooks[sc.handler(nds, c)] = (lambda c: lambda a, n: log.append((c, frame[0], nds.u16(RECORD + LOOK))))(c)
    hooks[STORE] = lambda a, n: log.append(("store", frame[0], nds.u32(sc.ENVIRONMENT + 0x34)))
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(max(SHOTS) + 1):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1, render=2 if f in SHOTS else 0)
        if f in SHOTS:
            shots[f] = nds.screens()
    for a in hooks:
        nds.hook("exec", a, None)
    return log, shots


def box(a: bytes, b: bytes):
    xs, ys = [], []
    for i in range(0, len(a), 3):
        if a[i:i + 3] != b[i:i + 3]:
            xs.append(i // 3 % 256)
            ys.append(i // 3 // 256)
    return (min(xs), min(ys), max(xs), max(ys)) if xs else None


def inside(b, outer) -> bool:
    return b is not None and outer[0] <= b[0] and outer[1] <= b[1] and b[2] <= outer[2] and b[3] <= outer[3]


def at(log: list, command, nth=0):
    found = [e for e in log if e[0] == command]
    return found[nth] if len(found) > nth else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    _, plain = run(nds, MESSAGE + TAIL)

    def boxes(shots):
        return [box(plain[f], shots[f]) for f in SHOTS]

    window = (2, 2, 117, 77)
    log, shots = run(nds, words(705) + MESSAGE + TAIL)
    got = boxes(shots)
    check("705 draws the info window", all(b == window for b in got), got)
    check("705 holds the script 5 frames", at(log, 44)[1] - at(log, 705)[1] == 5, log)
    log, _ = run(nds, words(400, 1, 705) + MESSAGE + TAIL)
    check("705 holds 6 frames after 400 1", at(log, 44)[1] - at(log, 705)[1] == 6, log)
    log, shots = run(nds, words(705, 706) + MESSAGE + TAIL)
    got = boxes(shots)
    check("706 takes the window away", not any(inside(b, window) for b in got), got)
    check("706 does not hold", at(log, 44)[1] == at(log, 706)[1], log)

    log, shots = run(nds, MESSAGE + words(397) + TAIL)
    got = boxes(shots)
    check("397 draws the clock", all(inside(b, (240, 174, 249, 183)) for b in got), got)
    check("397 holds one frame", at(log, 49)[1] - at(log, 397)[1] == 1, log)
    log, shots = run(nds, MESSAGE + words(397, 398) + TAIL)
    got = boxes(shots)
    check("398 takes the clock away", got == [None] * len(SHOTS), got)
    check("398 does not hold", at(log, 49)[1] == at(log, 398)[1], log)

    log, shots = run(nds, words(600) + MESSAGE + TAIL)
    check("600 gives look 198, one frame", at(log, 600)[2] == 0 and at(log, 44)[2] == 198
          and at(log, 44)[1] - at(log, 600)[1] == 1, log)
    got = boxes(shots)
    check("600's look is drawn", got[-1] is not None, got)
    log, shots = run(nds, words(600, 601) + MESSAGE + TAIL)
    check("601 gives look 0 back, two frames", at(log, 601)[2] == 198 and at(log, 44)[2] == 0
          and at(log, 44)[1] - at(log, 601)[1] == 2, log)
    got = boxes(shots)
    check("601 leaves nothing drawn", got == [None] * len(SHOTS), got)

    log, _ = run(nds, words(399, 7) + MESSAGE + TAIL)
    store = at(log, "store")
    check("399 in a talk has no result pointer", store is not None and store[2] == 0
          and at(log, 44)[1] == at(log, 399)[1], log)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
