"""Commands 785 and 786, people of a zone's own list (script-commands/700-799.md, Commands 785 and 786), from the
house state of
script_commands.py: the test-bed script after 73 is rewritten to `190 579 0 0 0 1` (a warp to zone 579), a 60-frame
count (3), the case's commands and a cry. The people in use (person records from 0x022A1A18, 0x128 bytes each, bit 0
of the flag word; the local id at + 8) with ids 128-133 are read as the first 785 or 786 starts and at the cry. The error routine
(0x02022974) is hooked; zone 579's field calls it on even frames, so a call counts only in the command's own frame
when that frame is odd, as it is in every case here. Checked, each from a fresh load:
- after the warp ids 128-130 are up (the zone's list holds 128-133, by the explainer's reading);
- `785 131`, `785 132` and `785 0x8004` (0x8004 holding 131) add that id, and the cry comes a frame after 785;
- `785 130`, already up, adds nothing, and the cry comes in 785's frame;
- `786 129` and `785 130` then `786 130` take that id away, the cry in the command's frame; `785 131` then
  `786 131` leaves no 131, the cry a frame later;
- `785 140`, not in the zone's list, and `786 131`, with no 131 up, call the error routine in their frame and change
  no one.
The explainer named the routines and the table (0x02252EB4). About 1 min. usage: run.sh script_listed_people.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ERROR = 0x02022974
RECORDS, RECORD_SIZE, MOST_RECORDS = 0x022A1A18, 0x128, 48
ZONE, ADD, REMOVE, SET, COUNT, CRY = 579, 785, 786, 40, 3, 76
LISTED = set(range(128, 134))  # zone 579's list, by the explainer's reading; others (the next zone's) are left out


def people(nds: Nds) -> set[int]:
    in_use = (RECORDS + RECORD_SIZE * k for k in range(MOST_RECORDS))
    return {nds.u32(r + 8) for r in in_use if nds.u32(r) & 1} & LISTED


def ran(nds: Nds, commands: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done, errors = {}, [0], [], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, ZONE, 0, 0, 0, 1) + words(COUNT, 60, 0x8004)
                      + commands + words(CRY, 1, 0, 2) + words(2))

    def on_command(addr, size):
        got.setdefault("at", (frame[0], people(nds)))

    def oncry(addr, size):
        got.setdefault("cry", (frame[0], people(nds)))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry, sc.handler(nds, ADD): on_command,
             sc.handler(nds, REMOVE): on_command, ERROR: lambda a, n: errors.append(frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    at = got["at"][0]
    got["error"] = at in errors and at % 2 == 1
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    loaded = {128, 129, 130}
    cases = [("785 131", words(ADD, 131), loaded | {131}, 1, False),
             ("785 132", words(ADD, 132), loaded | {132}, 1, False),
             ("785 0x8004", words(SET, 0x8004, 131, ADD, 0x8004), loaded | {131}, 1, False),
             ("785 130", words(ADD, 130), loaded, 0, False),
             ("786 129", words(REMOVE, 129), loaded - {129}, 0, False),
             ("785 130, 786 130", words(ADD, 130, REMOVE, 130), loaded - {130}, 0, False),
             ("785 131, 786 131", words(ADD, 131, REMOVE, 131), loaded, 1, False),
             ("785 140", words(ADD, 140), loaded, 0, True),
             ("786 131", words(REMOVE, 131), loaded, 0, True)]
    for name, commands, want, late, error in cases:
        got = ran(nds, commands)
        before, after = got["at"][1], got["cry"][1]
        ok = (loaded <= before and after == want and got["cry"][0] - got["at"][0] == late
              and got["error"] == error)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {sorted(after)} at +{got['cry'][0] - got['at'][0]}, "
              f"error {got['error']}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
