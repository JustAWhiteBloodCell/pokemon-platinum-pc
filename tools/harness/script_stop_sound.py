"""Command 74, stopping a sound effect (script-commands/000-099.md, Command 74), from the house state of
script_commands.py: as
the test-bed script's 73 starts, the script after 73 is rewritten to the case's commands and a cry, and the sound
routines are hooked (start 0x02005748, stop 0x020057A4). Checked, each from a fresh load:
- `73 0x5DC`, `74 0x5DC`: the stop routine is called once, in 74's frame, with r0 0x5DC and r1 0;
- `74 0x8004` with 0x8004 holding 0x602: the same with 0x602: the sound is a value;
- the cry comes in 73's frame: 74 goes on at once.
The explainer named the routine. About 1 min. usage: run.sh script_stop_sound.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PLAY, STOP_SOUND, SET_NUMBER, CRY = 73, 74, 40, 76
STOP = 0x020057A4


def ran(nds: Nds, run: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {"stops": []}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            got["at"] = frame[0]
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, STOP_SOUND): lambda a, n: got.setdefault("74", frame[0]),
             STOP: lambda a, n: got["stops"].append((frame[0], nds.register("r0"), nds.register("r1"))),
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
    cases = [("73 0x5DC, 74 0x5DC", words(PLAY, 0x5DC, STOP_SOUND, 0x5DC), 0x5DC),
             ("74 0x8004 holding 0x602", words(SET_NUMBER, 0x8004, 0x602, STOP_SOUND, 0x8004), 0x602)]
    failed = 0
    for name, run, sound in cases:
        got = ran(nds, run)
        at = got.get("74")
        stops = [s for s in got["stops"] if s[1] == sound]
        ok = at is not None and stops == [(at, sound, 0)] and got.get("cry") == got.get("at")
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: stop routine with {sound:#x} and 0 in 74's frame, the cry in 73's"
              + ("" if ok else f": {got}"), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
