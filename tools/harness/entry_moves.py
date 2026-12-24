"""People moved by a zone's entry script (script-commands/300-399.md, Command 390): zone 373 is entered by a script's warp
with badge 3, flag 259 set, and flags 260, 280 and 538 (person 30's own) clear, and then with 259 clear, and person 30's
object read: moved to (654, 812) by the entry script, or on its event's tile (683, 833).

usage: entry_moves.py ROM   about 30 s"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORDS, RECORD, MOST, IN_USE = 0x022A1A18, 0x128, 64, 0x1
ID, X, Z = 0x8, 0x64, 0x6C
SET_FLAG, CLEAR_FLAG, WARP, END, DOWN, LOAD = 30, 31, 190, 2, 1, 400
ZONE, AT, PERSON = 373, (647, 812), 30
MOVES, CLEARED, MOVED, EVENT = 259, (260, 280, 538), (654, 812), (683, 833)
BADGES = 0x0227E232


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    bad = 0
    for moves in (True, False):
        nds.load(str(sc.HOUSE))
        sc.keys(nds, sc.TO_HER)
        done = []

        def on73(_addr, _n, done=done, moves=moves):
            if not done:
                done.append(1)
                flags = [SET_FLAG if moves else CLEAR_FLAG, MOVES] + [w for f in CLEARED for w in (CLEAR_FLAG, f)]
                script = words(*flags, WARP, ZONE, 0, *AT, DOWN, END)
                nds.write(BADGES, b"\xff")
                nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

        hook = sc.handler(nds, 73)
        nds.hook("exec", hook, on73)
        nds.press("a")
        nds.run(LOAD)
        nds.hook("exec", hook, None)
        people = {nds.u32(at + ID): (nds.u32(at + X), nds.u32(at + Z))
                  for at in range(RECORDS + RECORD, RECORDS + RECORD * MOST, RECORD) if nds.u32(at) & IN_USE}
        ok = people.get(PERSON) == (MOVED if moves else EVENT)
        bad += not ok
        print("ok  " if ok else "FAIL", f"flag {MOVES} {'set' if moves else 'clear'}: person {PERSON} at", people.get(PERSON),
              "of", len(people))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
