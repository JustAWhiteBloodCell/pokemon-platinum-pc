"""START in the credits after 176 (field-menus.md, The credits): the skip, only when the game was cleared before. One case
a run: CLEARED 1 sets flag 0x964 ahead of 176, 0 leaves a first clear. KEY is held 4 frames once PASS passes have run,
and nothing more is pressed. Checked by the upper and lower engines' master brightness:
- SKIPS 1: both go to black in the six steps of STEPS, the first two passes on, and back from black over the 30 passes that
  FIN's fade in takes; then FIN stays until its fade out at pass 10085;
- SKIPS 0: neither changes in the 200 passes after the press.
With PICTURES (a folder), both screens at every second of 60 passes: the game's pictures, which stay in build/. usage:
run.sh menu_credits_skip.py ROM CLEARED KEY PASS SKIPS [PICTURES]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import menu_credits as mc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SET_FLAG, CLEARED_BEFORE = 30, 0x964
BRIGHT = (0x0400006C, 0x0400106C)
HELD, QUIET, SHOWN = 4, 200, 60
STEPS, FIN_IN, FIN_LEAVE = (2, 5, 7, 10, 13, 16), 30, 10085


def main():
    cleared, key, press, skips = sys.argv[2] == "1", sys.argv[3], int(sys.argv[4]), sys.argv[5] == "1"
    pictures = Path(sys.argv[6]) if len(sys.argv) > 6 else None
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    state = ROOT / ".harness/states/credits-start-cleared.dst" if cleared else mc.STATE
    if state.exists():
        nds.load(str(state))
    else:
        mc.reach_credits(nds, words(SET_FLAG, CLEARED_BEFORE) if cleared else b"", state)
    passes, reset = [0], [False]
    nds.hook("exec", mc.MAIN, lambda a, n: passes.__setitem__(0, passes[0] + 1))
    nds.hook("exec", mc.RESET, lambda a, n: reset.__setitem__(0, True))
    since, levels, drawn = 0, [], 0
    for f in range(1, mc.TOO_LONG):
        if not since and passes[0] >= press:
            nds.hold(key)
            since = f
        shot = pictures is not None and since and passes[0] != drawn and passes[0] - press <= SHOWN and passes[0] % 2 == 0
        nds.run(1, render=2 if shot else 0)
        if since and f == since + HELD:
            nds.hold()
        if shot:
            pictures.mkdir(parents=True, exist_ok=True)
            (pictures / f"skip-{passes[0]:05}.ppm").write_bytes(b"P6\n256 384\n255\n" + bytes(nds.screens()))
            drawn = passes[0]
        seen = tuple(nds.u16(a) & 0x1F for a in BRIGHT)
        if since and (not levels or levels[-1][1] != seen):
            levels.append((passes[0], seen))
        if reset[0] or (not skips and since and passes[0] >= press + QUIET):
            break
    print("pass and the engines' black:", levels, "last pass", passes[0])
    if skips:
        out = [(press + 2 + k, (black,) * 2) for k, black in enumerate(STEPS)]
        shown = next((p for p, v in levels[len(STEPS) + 1:] if v == (0, 0)), None)
        leaving = next((p for p, v in levels if shown and p > shown and v != (0, 0)), None)
        fine = [levels[1:len(STEPS) + 1] == out, shown == press + 2 + len(STEPS) + FIN_IN,
                leaving is not None and abs(leaving - FIN_LEAVE) <= 3]
        print("steps, FIN shown, FIN leaving:", fine, shown, leaving)
    else:
        fine = [len(levels) == 1]
    print("all ok" if all(fine) else "some checks failed")


if __name__ == "__main__":
    main()
