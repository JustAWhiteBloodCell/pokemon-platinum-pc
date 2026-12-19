"""The Battle Tower's first scene (frontier-scripts.md, Scene commands), from the house state of script_commands.py:
the test-bed script's 73 is followed by 504 and 708 5 (file 6), with the field's 0x40DC set to 1 so that the scene
goes past its first test. Every Frontier command the game runs is logged by an exec hook on its handler, with its
frame from 708, for 400 frames (A is pressed every 40 frames). Checked:
- the commands up to the first 85, in order (the lists 34, 36, 42 and 44 at the start);
- 34 lets the next command run one frame later;
- 20 after 19 6 1 1 0 holds the script 15 frames (2 × 6 × 1 + 3, as field command 189 after 188);
- 51 after 49 holds it and 41 after 40 holds it (not yet modelled: the lengths are logged);
- 56 lets the next command run two frames later.
About 1 min. usage: run.sh frontier_tower_scene.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TOWER_SCENE, PAST_TEST = 5, {0x40DC: 1}
OPENING = [132, 32, 11, 32, 11, 10, 6, 10, 34, 36, 42, 44, 19, 20, 62, 32, 11, 12, 85]


def traced(nds: Nds, by_address: dict, frames: int) -> list:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {"on": False, "log": []}, [0]

    def on73(addr, size):
        if got["on"]:
            return
        for v, x in PAST_TEST.items():
            nds.w16(sc.variable(v), x)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(ff.CLOSE_MAP, ff.FRONTIER) + bytes([TOWER_SCENE]) +
                  words(ff.END))

    def on708(addr, size):
        got["on"] = True

    def command(addr, size):
        if got["on"]:
            got["log"].append((frame[0], by_address[addr]))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, ff.FRONTIER): on708}
    for a, f in list(hooks.items()) + [(a, command) for a in by_address]:
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4 or (f > 60 and f % 40 == 3):
            nds.hold()
        elif f > 60 and f % 40 == 0:
            nds.hold("a")
        nds.run(1)
    for a in list(hooks) + list(by_address):
        nds.hook("exec", a, None)
    return got["log"]


def after(log: list, command: int) -> int | None:
    """Frames from the first `command` to the command after it."""
    i = next((k for k, e in enumerate(log) if e[1] == command), None)
    return log[i + 1][0] - log[i][0] if i is not None and i + 1 < len(log) else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    log = traced(nds, ff.handlers(Path(sys.argv[1]).read_bytes()), 400)
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}")
        failed += not ok

    ids = [e[1] for e in log]
    check("the opening", ids[:len(OPENING)] == OPENING, ids[:len(OPENING)])
    check("34 goes on in the next frame", after(log, 34) == 1, after(log, 34))
    check("20 holds 15 frames", after(log, 20) == 15, after(log, 20))
    check("56 goes on two frames later", after(log, 56) == 2, after(log, 56))
    print("logged: 51 held", after(log, 51), "frames; 41 held", after(log, 41))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
