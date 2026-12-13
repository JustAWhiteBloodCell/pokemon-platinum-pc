"""Commands 784 and 790 (script-commands/700-799.md, Commands 784 and 790), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to the case's command, a cry
and 2. Logged: the frame the command's handler runs and the frame of the cry. Checked, each from a fresh load:
- 784 (the Canalave Library's picture of the lake, overlay 120) holds the script 530 frames, the same in two runs, and
  changes nothing in block 0 (0x0227E1B0, 0x20000 bytes) but the play time (+ 0x8A-0x8D);
- 790 holds it 1 frame and changes nothing there.
About 1 min. usage: run.sh script_library_film.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0, BLOCK0_SIZE = 0x0227E1B0, 0x20000
PLAY_TIME = range(0x8A, 0x8E)  # the play time (saves.md), which counts on through the hold
FRAMES = 900
WANT = {784: 530, 790: 1}  # frames from the command to the cry


def ran(nds: Nds, command: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        got["before"] = nds.read(BLOCK0, BLOCK0_SIZE)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(command) + words(76, 25, 0) + words(2))

    def mine(addr, size):
        got.setdefault("ran", frame[0])

    def cry(addr, size):
        if "cry" not in got:
            got["cry"] = frame[0]
            got["after"] = nds.read(BLOCK0, BLOCK0_SIZE)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): mine, sc.CRY: cry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for command, runs in ((784, 2), (790, 1)):
        held = []
        for _ in range(runs):
            g = ran(nds, command)
            if "cry" not in g or "ran" not in g:
                failed += 1
                print(f"FAIL {command}: ran {g.get('ran')}, no cry in {FRAMES} frames", flush=True)
                continue
            changed = [hex(i) for i in range(BLOCK0_SIZE)
                       if g["before"][i] != g["after"][i] and i not in PLAY_TIME]
            held.append(g["cry"] - g["ran"])
            print(f"     {command}: ran at frame {g['ran']}, cry at {g['cry']}, held {held[-1]}, "
                  f"block 0 changed {changed[:12]}", flush=True)
            failed += bool(changed)
        ok = held == [WANT[command]] * runs
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {command}: held {held}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
