"""Command 763's scene (script-commands/700-799.md, Command 763) and the game's generators: as
script_legend_scene.py runs it (from the house state, `40 0x800C 7`, 763 and a cry), with A pressed for 2 frames every
N frames from frame 100, the LCRNG state (nds.RNG_LCG) read before and after each frame and the twister's table and
place (nds.RNG_MT, 624 words and the place after them) at 763 and at the cry. Checked, for N = 30 and N = 60: neither
generator moves from 763 to the cry, though the explainer read draws of 0x0201D2E8 in overlay 100 (they do not reach
the game's LCRNG state). About 3 min. usage: run.sh script_legend_draws.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import RNG_MT, ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PRESS_FROM, LONGEST, MT_BYTES = 100, 4000, 4 * 624 + 4


def ran(nds: Nds, every: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"moved": []}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x800C, 7, 763, 76, 0x800C, 0, 2))

    def oncmd(addr, size):
        got.setdefault("cmd", (frame[0], nds.rng(), nds.read(RNG_MT, MT_BYTES)))

    def oncry(addr, size):
        got.setdefault("cry", (frame[0], nds.rng(), nds.read(RNG_MT, MT_BYTES)))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 763): oncmd, sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(LONGEST):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f >= PRESS_FROM and f % every == 0:
            nds.hold("a")
        if f >= PRESS_FROM and f % every == 2:
            nds.hold()
        before = nds.rng()
        nds.run(1)
        if "cmd" in got and nds.rng() != before:
            got["moved"].append(f)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for every in (30, 60):
        g = ran(nds, every)
        ok = ("cmd" in g and "cry" in g and not g["moved"] and g["cmd"][1] == g["cry"][1]
              and g["cmd"][2] == g["cry"][2])
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} A every {every}: 763 at frame {g.get('cmd', [None])[0]}, the cry at "
              f"{g.get('cry', [None])[0]}; frames the LCRNG moved {g['moved'][:10]}; twister kept "
              f"{'cmd' in g and 'cry' in g and g['cmd'][2] == g['cry'][2]}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
