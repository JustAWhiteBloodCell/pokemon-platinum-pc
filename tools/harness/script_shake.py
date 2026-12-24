"""Command 671, a camera shake that the script waits for (script-commands/600-699.md, Command 671), from the house
state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `671 V`, a cry
and 2. Logged by frame: the 671, sound 1749 starting (the sound routine, r0) and the cry. Checked for V 0 and 1:
- sound 1749 starts once, after the 671, and the cry comes later (the script waits for the shake);
- the frames from the 671 to the cry, printed for the engine's wait.
The explainer named the routines. About 30 s. usage: run.sh script_shake.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SHAKE = 671
SOUND = 0x02005748
RUMBLE = 1749
FRAMES = 300


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for v in (0, 1):
        nds.load(str(sc.HOUSE))
        sc.keys(nds, sc.TO_HER)
        frame, log = [0], []

        def on73(addr, size):
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(SHAKE, v, 76, 25, 0, 2))

        def sound(addr, size):
            if nds.register("r0") == RUMBLE:
                log.append((RUMBLE, frame[0]))

        hooks = {sc.handler(nds, 73): on73, sc.handler(nds, SHAKE): lambda q, n: log.append(("671", frame[0])),
                 SOUND: sound, sc.CRY: lambda q, n: log.append(("cry", frame[0]))}
        for at, f in hooks.items():
            nds.hook("exec", at, f)
        nds.hold("a")
        for f in range(FRAMES):
            frame[0] = f
            if f == 4:
                nds.hold()
            nds.run(1)
            if any(e[0] == "cry" for e in log):
                break
        for at in hooks:
            nds.hook("exec", at, None)
        first = {}
        for what, f in log:
            first.setdefault(what, f)
        ok = all(k in first for k in ("671", RUMBLE, "cry")) and first["671"] <= first[RUMBLE] < first["cry"]
        rumbles = [f for what, f in log if what == RUMBLE]
        ok = ok and len(rumbles) == 1
        failed += not ok
        wait = first["cry"] - first["671"] if ok else None
        print(f"{'ok  ' if ok else 'FAIL'} 671 {v}: {first}, frames from the 671 to the cry {wait}, 1749 at {rumbles}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
