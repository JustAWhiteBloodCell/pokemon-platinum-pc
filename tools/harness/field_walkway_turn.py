#!/usr/bin/env python3
"""374's walkway turn, frame by frame (script-commands/300-399.md, Command 374; overworld-view.md, The Sunyshore
Gym's walkways;
O129). From the house state of script_commands.py, the test-bed script after 73 is rewritten as field_walkways.py
does: a warp (190) to zone 154's tile (3, 8), a 60-frame wait (3), `374 T` and a cry, with 373's rotation 2. From the
73 on, the upper screen is drawn each frame: printed, by turn, the frames after the 374 on which its rows above the
sparks changed and by how many pixels, to 8 frames after the cry, and the frame of the cry; turn -1 is a run with no 374, counted from the wait's
end, for what changes on its own. With SHOTS, a folder, also the pictures of the
frames after the 374 listed in PICTURES, as turn-T-F.png (not for the repository). About 1 min a turn.
usage: run.sh field_walkway_turn.py ROM [SHOTS]

Seen (2026-12-11): with no 374, nothing above the sparks changes; turns 0 and 1 change it on frames 5, 7, ..., 35 after
the 374 (16 times) and turn 2 on 5, 7, ..., 67 (32 times), each by 4,199-4,402 pixels; the cry comes at 34 and 66.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds, write_png  # noqa: E402
from script_commands import words  # noqa: E402

ZONE, START = 154, (3, 8)
TURN, CRY, WAIT, WAIT_FRAMES = 374, 76, 3, 60
FRAMES = 400
PICTURES = (0, 1, 2, 3, 4, 8, 16, 31, 32, 33, 34)
ROWS = 140  # the rows counted: those above the bottom's sparks, which change on their own
NONE = -1  # the run with no 374, for what changes without a turn
AFTER_CRY = 8  # frames drawn after the cry, for a last step's picture


def turn(nds: Nds, kind: int, shots: Path | None) -> None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, log, frame = [], [], [0]

    def on73(addr, size):
        if not done:
            done.append(1)
            turned = b"" if kind == NONE else struct.pack("<HB", TURN, kind)
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      words(190, ZONE, 0, START[0], START[1], 1) + words(WAIT, WAIT_FRAMES, 0x8004)
                      + turned + words(CRY, 1, 0, 2))
            log.append(("73", frame[0]))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, TURN): lambda a, s: log.append(("374", frame[0])),
             sc.CRY: lambda a, s: log.append(("cry", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    last, changes = None, []
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        # Drawn every frame from the 73 on, so each picture is its frame's; counted from the 374 (or the wait's end).
        drawn = bool(done)
        nds.run(1, render=1 if drawn else 0)
        at = next((g for what, g in log if what == "374"), None)
        if at is None and kind == NONE and done:
            at = log[0][1] + WAIT_FRAMES + 3
        if drawn and at is not None and f >= at - 1:
            top = bytes(nds.screens()[:256 * ROWS * 3])
            if last is not None:
                n = sum(1 for i in range(0, len(top), 3) if top[i:i + 3] != last[i:i + 3])
                if n:
                    changes.append((f - at, n))
            last = top
            if shots and f - at in PICTURES:
                write_png(shots / f"turn-{kind}-{f - at}.png", 256, 192, bytes(nds.screens()[:256 * 192 * 3]))
        cried = next((g for what, g in log if what == "cry"), None)
        if cried is not None and f - cried >= AFTER_CRY:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    first = dict((w, g) for w, g in reversed(log))
    cry = first.get("cry", 0) - first.get("374", 0)
    print(f"turn {kind}: cry at +{cry}; changed (frame:pixels):", " ".join(f"{d}:{n}" for d, n in changes), flush=True)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    shots = Path(sys.argv[2]) if len(sys.argv) > 2 else None
    for kind in (NONE, 0, 1, 2):
        turn(nds, kind, shots)
    return 0


if __name__ == "__main__":
    sys.exit(main())
