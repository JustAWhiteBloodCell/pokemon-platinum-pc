"""Command 717, which switches the drawn weather (script-commands/700-799.md, Command 717), from the house state of
script_commands.py: as the test-bed script's 73 starts, the field system is read through the context (+0x80), and the
test-bed script after 73 is rewritten to 717, a cry and 2. Read each frame: the weather controller (the field system's
+4, then +0xC) and its effect id (+4), and the zone's weather word (RAM 0x0227F496, script_weather.py). Checked:
- the cry comes the frame after the 717 (the script yields one frame);
- the controller's id is 0 as 73 starts, 26 at the end of the 717's frame, and stays 26 to frame 120;
- the zone's weather word stays 0.
The explainer named the routines. About 1 min. usage: run.sh script_weather_set.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SET_WEATHER = 717
EFFECT = 26
WEATHER_WORD = 0x0227F496
FIELD_SYSTEM, WEATHER_PARENT, CONTROLLER, EFFECT_ID = 0x80, 4, 0xC, 4
FRAMES = 120


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got, fs = [0], {}, []

    def on73(addr, size):
        fs.append(nds.u32(nds.register("r0") + FIELD_SYSTEM))
        got["before"] = nds.u32(nds.u32(nds.u32(fs[0] + WEATHER_PARENT) + CONTROLLER) + EFFECT_ID)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(SET_WEATHER, 76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", frame[0]),
             sc.handler(nds, SET_WEATHER): lambda a, n: got.setdefault("cmd", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    ids, words_seen = [], set()
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        controller = nds.u32(nds.u32(fs[0] + WEATHER_PARENT) + CONTROLLER) if fs else 0
        ids.append(nds.u32(controller + EFFECT_ID) if controller else None)
        words_seen.add(nds.u16(WEATHER_WORD))
    for a in hooks:
        nds.hook("exec", a, None)
    failed = 0

    def check(name, ok, seen):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {seen}", flush=True)

    cmd = got.get("cmd")
    check("the cry comes the frame after the 717", cmd is not None and got.get("cry") == cmd + 1, got)
    first = next((f for f, i in enumerate(ids) if i == EFFECT), None)
    check(f"the controller's id goes from 0 to {EFFECT} in the 717's frame and stays",
          cmd is not None and got.get("before") == 0 and first == cmd
          and all(i == EFFECT for i in ids[first:]), (got.get("before"), cmd, first, ids[:8]))
    check("the zone's weather word stays 0", words_seen == {0}, words_seen)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
