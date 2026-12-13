#!/usr/bin/env python3
"""Talking across a counter (field-movement.md, Talking), in Sandgem's Pokémon Center (zone 419), from the house state
of script_commands.py. The test-bed script after 73 is rewritten to warp (190) to zone 419 at (3, 7) facing up, wait
and end; the nurse stands at (3, 5) behind the counter tile (3, 6). Then A is pressed. Checked:
- across: a script starts (0x0203E880, the field's start of a script);
- not a counter: when the behaviour test (0x0205DAE0) is given 0x80, it is given another value instead: no script;
- height: the nurse's height (+0x74) raised by 0x8000 each frame: no script.
About 30 s. usage: run.sh tools/harness/field_counter.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

WARP, WAIT, END = 190, 3, 2
ZONE, X, Z, FACING_UP = 419, 3, 7, 0
COUNTER, NOT_COUNTER, COUNTER_TEST, SCRIPT = 0x80, 0x00, 0x0205DAE0, 0x0203E880
RECORDS, RECORD_SIZE, MOST, IN_USE, LOCAL_ID, TILE_X, TILE_Z, HEIGHT = 0x022A1A18, 0x128, 48, 0x1, 0x8, 0x58, 0x60, 0x74
NURSE, NURSE_X, NURSE_Z, HALF_TILE = 0, 3, 5, 0x8000
READY, FRAMES = 300, 120


def nurse(nds: Nds) -> int | None:
    for k in range(1, MOST):
        r = RECORDS + RECORD_SIZE * k
        if nds.u32(r) & IN_USE and (nds.u32(r + TILE_X), nds.u32(r + TILE_Z)) == (NURSE_X, NURSE_Z):
            return r
    return None


def run(nds: Nds, case: str) -> list:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, starts, armed = [False], [], [False]

    def on73(addr, size):
        if not done[0]:
            done[0] = True
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      words(WARP, ZONE, 0, X, Z, FACING_UP) + words(WAIT, 60, 0x8004) + words(END))

    def on_test(addr, size):
        if case == "not a counter" and nds.register("r0") == COUNTER:
            nds.set_register("r0", NOT_COUNTER)

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", COUNTER_TEST, on_test)
    nds.hook("exec", SCRIPT, lambda a, s: starts.append(nds.register("r1")) if armed[0] else None)
    sc.keys(nds, sc.TALK)
    nds.run(READY)
    r = nurse(nds)
    raised = nds.u32(r + HEIGHT) + HALF_TILE if r else 0
    armed[0] = True
    nds.hold("a")
    for f in range(FRAMES):
        if f == 4:
            nds.hold()
        if case == "height" and r:
            nds.w32(r + HEIGHT, raised)
        nds.run(1)
    for addr in (sc.handler(nds, 73), COUNTER_TEST, SCRIPT):
        nds.hook("exec", addr, None)
    player = (nds.u32(sc.PLAYER_RECORD + TILE_X), nds.u32(sc.PLAYER_RECORD + TILE_Z))
    print(f"{case}: player {player}, nurse record {'found' if r else 'missing'}, scripts started {starts}", flush=True)
    return starts


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    got = {case: run(nds, case) for case in ("across", "not a counter", "height")}
    nds.close()
    checks = {"across: the nurse's script starts": len(got["across"]) == 1,
              "not a counter: nothing starts": got["not a counter"] == [],
              "height: nothing starts": got["height"] == []}
    failed = 0
    for name, ok in checks.items():
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
