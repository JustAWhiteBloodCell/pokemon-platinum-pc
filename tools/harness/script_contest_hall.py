"""The Contest Hall's commands that need no contest (script-commands/200-299.md, The Contest Hall), from the house
state of script_commands.py: the test-bed script after its 73 is rewritten to the case's commands and a cry of 0x8004,
so the cry's argument is the answer; frames are counted from the first command's handler to the cry. Checked, each
from a fresh load:
- `168 c 0x8004` for the boards' choices 0 to 4: 1 (nothing to show on this save), the cry a frame later, as 167's;
- `650 0x8004`: 1 with the Poffin case as the save has it, 0 with its 100 slots filled (first bytes 0, not 0x1E);
- 248, 275, 276, 688 and 689, off-link: the cry in the frame each runs.
249, 256 and 47 run only after 250 has set up a contest, and are checked with it.
usage: run.sh script_contest_hall.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

CRY_OF = words(76, 0x8004, 0, 2)
POFFINS, POFFIN_SLOTS, POFFIN_BYTES = 0x0227E1B0 + 0x52E8, 100, 8


def ran(nds: Nds, patch: bytes, first: int, full_case=False, frames=120) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + CRY_OF)
        if full_case:
            nds.write(POFFINS, bytes(POFFIN_SLOTS * POFFIN_BYTES))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, first): lambda a, n: log.setdefault("start", frame[0]),
             sc.CRY: lambda a, n: log.setdefault("cry", (frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in log:
            break
    nds.hold()
    for a in hooks:
        nds.hook("exec", a, None)
    if "cry" not in log or "start" not in log:
        return None, None
    return log["cry"][1], log["cry"][0] - log["start"]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {what}", flush=True)

    for choice in range(5):
        got, at = ran(nds, words(168, choice, 0x8004), 168)
        check(got == 1 and at == 1, f"168 {choice} gave {got}, the cry {at} frames after")
    got, _ = ran(nds, words(650, 0x8004), 650)
    check(got == 1, f"650 with the case as saved gave {got}")
    got, _ = ran(nds, words(650, 0x8004), 650, full_case=True)
    check(got == 0, f"650 with every slot filled gave {got}")
    for name, patch, first in (("248", words(248, 3), 248), ("275", words(275), 275), ("276", words(276), 276),
                               ("688", words(688), 688), ("689", words(689), 689)):
        _, at = ran(nds, patch, first)
        check(at == 0, f"{name}: the cry {at} frames after it")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
