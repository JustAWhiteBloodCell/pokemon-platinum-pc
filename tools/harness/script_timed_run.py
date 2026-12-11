"""Command 595, a timed run (script-commands/500-599.md, Command 595), from the house state of script_commands.py: as the
test-bed script's 73 starts, the script after 73 is rewritten to `595 S`, a count of W frames (3), `595 1` and a cry.
The run's record is at RAM 0x021C07FC (the explainer's address): the tick count at + 0x40 and the bonus at + 0x48.
Checked, each from a fresh load:
- 595 0 sets flag 0x979 and writes the tick count; 595 1 clears the flag and writes the bonus, (1000 - s) x 2 for s
  the whole seconds since 595 0: 1996 after 60 counted frames (123 in all) and 1960 after 600 (1203 in all), s = the
  frames x 560,190 / 33,513,982, the ARM9's cycles a frame over its clock;
- 595 1 adds event 17 to the trainer score (the adding routine 0x0202CFEC is given 17), and the cry comes in its frame;
- 595 0 calls the game's error routine all the same, in the house and in zone 251 (file 273's zone, warp 190 first);
- 595 1 with no 595 0 before it leaves the bonus 0; 595 2 calls the error routine and sets nothing.
The explainer named the routines. About 2 min. usage: run.sh script_timed_run.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

TIMED, CRY, ERROR, ADD = 595, 76, 0x02022974, 0x0202CFEC
RUN = 0x021C07FC
TICKS, BONUS = 0x40, 0x48
FLAG = 0x979
ZONE, X, Z = 251, 28, 50
CYCLES_A_FRAME, CLOCK = 560_190, 33_513_982
EVENT = 17


def ran(nds: Nds, start: int, wait: int, warp: bool = False) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {"595": [], "events": []}, [0], []
    at, bit = sc.flag(FLAG)

    def on73(addr, size):
        if not done:
            done.append(1)
            first = words(190, ZONE, 0, X, Z, 1, 3, 60, 0x8004) if warp else b""
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      first + words(TIMED, start, 3, wait, 0x8004, TIMED, 1, CRY, 1, 0, 2))

    def state():
        return frame[0], nds.u8(at) & bit != 0, nds.u32(RUN + TICKS), nds.u32(RUN + BONUS)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, TIMED): lambda a, n: got["595"].append(state()),
             sc.CRY: lambda a, n: got.setdefault("cry", state()),
             ADD: lambda a, n: got["events"].append(nds.register("r1")),
             ERROR: lambda a, n: got.setdefault("error", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(2 * wait + 600):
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
    nds = Nds(sys.argv[1], jit=False)
    failed = 0

    def report(ok: bool, what: str, got: dict) -> None:
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {what}" + ("" if ok else f": {got}"), flush=True)
        failed += not ok

    for wait, warp in ((60, False), (600, False), (60, True)):
        got = ran(nds, 0, wait, warp)
        ok = len(got["595"]) == 2 and "cry" in got
        if ok:
            (f0, flag0, _, _), (f1, flag1, ticks, _) = got["595"]
            fc, flagc, _, bonus = got["cry"]
            seconds = (f1 - f0) * CYCLES_A_FRAME // CLOCK
            ok = (not flag0 and flag1 and ticks != 0 and not flagc and fc == f1 and bonus == (1000 - seconds) * 2
                  and got["events"] == [EVENT] and got.get("error") == f0)
        report(ok, f"595 0, {wait} frames, 595 1{' in zone 251' if warp else ''}: flag set then clear, bonus "
               f"(1000 - s) x 2, event {EVENT} scored, error routine at 595 0, cry in 595 1's frame", got)
    got = ran(nds, 1, 60)
    report("cry" in got and got["cry"][3] == 0 and "error" not in got, "595 1 alone: bonus 0, no error", got)
    got = ran(nds, 2, 60)
    report("cry" in got and got.get("error") == got["595"][0][0] and not got["595"][1][1] and got["595"][1][2] == 0,
           "595 2: error routine, no flag, no tick count", got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
