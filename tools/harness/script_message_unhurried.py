"""Command 46 (script-commands/000-099.md, Command 46), from the house state of script_commands.py: as the test-bed
script's 73 starts, the script after 73 is rewritten to `45 E` or `46 E` (E an entry of her bank), a cry and 2, and A
is pressed every 8 frames from the command on; the frames from the command to the cry, when the message is all out,
are counted. Checked, for E 1 and 3: both end (A turns the pages of each), and 46 takes longer than 45, whose
printing A hurries. Without presses neither ends in 600 frames (the pages wait for A). The explainer named the text
flag. About 1 min. usage: run.sh script_message_unhurried.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FRAMES, PRESS_EVERY = 2000, 8


def frames(nds: Nds, command: int, entry: int) -> int | None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(a, n):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(command, entry, 76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, n: got.setdefault("at", frame[0]),
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        if "at" in got:
            if (f - got["at"]) % PRESS_EVERY < PRESS_EVERY // 2:
                nds.hold("a")
            else:
                nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    nds.hold()
    for a in hooks:
        nds.hook("exec", a, None)
    return got["cry"] - got["at"] if "cry" in got and "at" in got else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for entry in (1, 3):
        hurried, unhurried = frames(nds, 45, entry), frames(nds, 46, entry)
        ok = None not in (hurried, unhurried) and unhurried > hurried
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} entry {entry}: 45 {hurried} frames, 46 {unhurried}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
