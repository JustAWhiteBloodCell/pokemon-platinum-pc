"""Command 627, a dress-up backdrop's name into a buffer (script-commands/600-699.md, Command 627), from the house
state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `627 S V` (S a byte, V a
value) and a cry, and the routine that fills a buffer from the backdrops' bank (0x0200C01C) is hooked. Checked, each
from a fresh load:
- `627 0 0x8004` with 0x8004 holding 2, and `627 1 5`, call the routine once in 627's frame with the buffer in r1 and
  the backdrop in r2;
- the script goes on in the next frame: the cry comes a frame after 627.
The text bank the routine reads is the explainer's reading and is not checked here. About 1 min.
usage: run.sh script_backdrop_name.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BACKDROP, SET_NUMBER, CRY = 627, 40, 76
BACKDROP_NAME = 0x0200C01C


def ran(nds: Nds, run: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {"calls": []}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, BACKDROP): lambda a, n: got.setdefault("627", frame[0]),
             BACKDROP_NAME: lambda a, n: got["calls"].append((frame[0], nds.register("r1"), nds.register("r2"))),
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        if "cry" in got:
            break
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    cases = [("627 0 0x8004 holding 2", words(SET_NUMBER, 0x8004, 2) + struct.pack("<HBH", BACKDROP, 0, 0x8004), 0, 2),
             ("627 1 5", struct.pack("<HBH", BACKDROP, 1, 5), 1, 5)]
    failed = 0
    for name, run, buffer, backdrop in cases:
        got = ran(nds, run)
        at = got.get("627")
        ok = got["calls"] == [(at, buffer, backdrop)] and at is not None and got.get("cry") == at + 1
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: buffer {buffer}, backdrop {backdrop}, the next frame"
              + ("" if ok else f": {got}"), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
