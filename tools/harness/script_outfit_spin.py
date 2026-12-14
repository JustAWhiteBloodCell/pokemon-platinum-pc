"""Command 198, the spin into the contest outfit (script-commands/100-199.md, Command 198), from the house state of
script_commands.py: 73's script is rewritten to 198 then end. Each frame the player's record (0x022A1A18) is read: its
look (+0x10) and facing (low byte of +0x28). Checked: the frames after 198 at which the facing changes, the facings,
the frame the look becomes 0xBA (the boy's outfit), and the frame the script goes on (191 after 198). What the sim keeps
(src/script/state_requests.h, kOutfitSpinTurns) is checked against the same numbers in tests/script_test_bag7.cpp.
About 1 min. usage: run.sh script_outfit_spin.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORD, LOOK, FACING = 0x022A1A18, 0x10, 0x28
OUTFIT, FRAMES, HOLD = 0xBA, 400, 191
END = 2
TURNS = [2, 12, 22, 32, 42, 48, 54, 60, 66, 68, 70, 72, 74, 76, 78, 80, 84, 86, 88, 90, 92, 94, 96, 98, 100, 106, 112,
         118, 124, 134, 148, 166, 188]
FACINGS = [1, 2, 0, 3]
LOOK_FRAME = 84


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patch = words(198, END)
    started, ended, frame = [], [], [0]
    hooks = {sc.handler(nds, 73): lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, patch),
             sc.handler(nds, 198): lambda a, n: started.append(frame[0]),
             sc.handler(nds, END): lambda a, n: ended.append(frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    turns, facings, looked, prev = [], [], None, nds.u8(RECORD + FACING)
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        now = nds.u8(RECORD + FACING)
        if started and now != prev:
            turns.append(f - started[0])
            facings.append(now)
        if started and looked is None and nds.u16(RECORD + LOOK) == OUTFIT:
            looked = f - started[0]
        prev = now
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print("ok  " if ok else "FAIL", what)

    check(bool(started) and bool(ended) and ended[0] == started[0] + HOLD,
          f"198 at {started}, the next command at {ended}")
    check(turns == TURNS, f"{len(turns)} turns at {turns}")
    check(facings == [FACINGS[i % 4] for i in range(len(TURNS))], f"facings {facings}")
    check(looked == LOOK_FRAME, f"the outfit from frame {looked}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
