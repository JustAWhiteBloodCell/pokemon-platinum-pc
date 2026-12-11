"""Command 437, the records screen (script-commands/400-499.md, Command 437), from the house state of
script_commands.py: as the
test-bed script's 73 starts, the script after 73 is rewritten to `437 V` and a cry (for a variable, `40 0x8004 V`
first and `437 0x8004`). Checked, each from a fresh load:
- with no key pressed the script has not gone on 600 frames after 437;
- B closes the screen: the cry comes 6 frames after the press's sound (0x5DC);
- the list has as many options as printed, its last one closing it: down pressed one less than that many times, then A,
  closes it as B does; down one time less, then A, opens a record and the script has not gone on 200 frames later;
- V modulo 3 picks the list: 7 options for 0 and 3, 5 for 1 and 4, 4 for 2 and 5; V is a value (0x8004 holding 2
  gives 4);
- 6 calls the game's error routine; its screen has 7 options.
The explainer named the routines; that the lists are battles, Pokémon and contests is read off the screen. About 4 min.
usage: run.sh script_records_screen.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORDS, CRY, ERROR, BEEP = 437, 76, 0x02022974, 0x5DC
VARIABLE = 0x8004
FIRST_PRESS, GAP, HOLD = 60, 20, 3
CLOSE_FRAMES, WAITED, OPEN_WAIT = 6, 600, 200
OPTIONS = {0: 7, 1: 5, 2: 4, 3: 7, 4: 5, 5: 4, 6: 7}


def ran(nds: Nds, v: int, keys: list[str], variable: bool = False, frames: int = WAITED + 1) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {"sounds": []}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            run = words(40, VARIABLE, v, RECORDS, VARIABLE) if variable else words(RECORDS, v)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, RECORDS): lambda a, n: got.setdefault("437", frame[0]),
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0]),
             ERROR: lambda a, n: got.setdefault("error", frame[0]),
             sc.SOUND: lambda a, n: got["sounds"].append(frame[0]) if nds.register("r0") == BEEP else None}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    presses = {FIRST_PRESS + GAP * i: k for i, k in enumerate(keys)}
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        if "437" in got:
            r = f - got["437"]
            if r in presses:
                nds.hold(presses[r])
            elif r - HOLD in presses:
                nds.hold()
        nds.run(1)
        if "cry" in got or (keys and "437" in got and f - got["437"] > FIRST_PRESS + GAP * len(keys) + OPEN_WAIT):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def closes(got: dict) -> bool:
    return "cry" in got and bool(got["sounds"]) and got["cry"] == got["sounds"][-1] + CLOSE_FRAMES


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = 0

    def report(ok: bool, what: str, got: dict) -> None:
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {what}" + ("" if ok else f": {got}"), flush=True)
        failed += not ok

    got = ran(nds, 0, [])
    report("437" in got and "cry" not in got, f"437 0, no key: the script waits {WAITED} frames", got)
    for v, n in OPTIONS.items():
        got = ran(nds, v, ["b"])
        report(closes(got) and (("error" in got) == (v == 6)),
               f"437 {v}: B closes it {CLOSE_FRAMES} frames after the beep"
               + (", error routine called" if v == 6 else ""), got)
        got = ran(nds, v, ["down"] * (n - 1) + ["a"])
        report(closes(got), f"437 {v}: down {n - 1} times and A (the last of {n}) closes it", got)
        got = ran(nds, v, ["down"] * (n - 2) + ["a"])
        report("cry" not in got, f"437 {v}: down {n - 2} times and A opens a record, the script waits", got)
    got = ran(nds, 2, ["down"] * 3 + ["a"], variable=True)
    report(closes(got), "437 0x8004 holding 2: down 3 times and A (the last of 4) closes it", got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
