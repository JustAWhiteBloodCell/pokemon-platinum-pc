"""What a zone's entry clears of the flags and variables (field-movement.md, A zone's entry), from the house state of
script_commands.py. Flags 0 to 79, the entry's own (OWN) and some beside them (BESIDE) are set, and variables 0x4000 to
0x4023, 0x4033 to 0x4035 filled, then the player
- warps (190) into Route 206 (zone 350);
- walks over its edge into Route 207 (353), filled again before the walk;
- the same two the other way round; and takes steps inside Route 206.
Each is done again with nothing filled, for what the zone's own scripts set. Printed: what was cleared. Checked: a warp
and an edge each clear flags 0-63, variables 0x4000-0x401F, 0x4034 and flags 0x962, 0x96D and 0x996, a warp 0x994,
0x97A and 0x97B too, and nothing else that was filled; and a step inside a zone clears 0x965 alone.
About 1 min. usage: run.sh tools/harness/field_entry_clears.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

ZONE_WORD, NORTH, SOUTH, UP = 0x0227F430, 350, 353, 0
TILES = {NORTH: (302, 701), SOUTH: (302, 708)}
WARP, END, SCRIPT_AT = 190, 2, 8
LOCAL_FLAGS, LOCAL_VARIABLES = range(64), range(0x4000, 0x4020)
OWN = (0x962, 0x96D, 0x994, 0x996)
BESIDE = (0x961, 0x964, 0x965, 0x97A, 0x97B, 0x993, 0x995)
FLAGS = (*range(80), *OWN, *BESIDE)
VARIABLES = (*range(0x4000, 0x4024), 0x4033, 0x4034, 0x4035)
VALUE, HELD, SETTLE, WALK, WALKS = 0x1234, 4, 400, 1, 200
WARM, STEPS = 60, 34
STEP_FLAG, ZONES_OWN = 0x965, 0x4020  # the first goes with a step; the second is 353's script's
WARP_CLEARS = {*LOCAL_FLAGS, *OWN, *LOCAL_VARIABLES, 0x4034, 0x97A, 0x97B}
EDGE_CLEARS = (WARP_CLEARS - {0x994, 0x97A, 0x97B}) | {STEP_FLAG}


def fill(nds: Nds) -> None:
    for n in FLAGS:
        sc.set_flag(n)(nds)
    for n in VARIABLES:
        nds.write(sc.variable(n), VALUE.to_bytes(2, "little"))


def held(nds: Nds) -> set[int]:
    """The flags that are set and the variables with the filled value."""
    out = set()
    for n in FLAGS:
        at, bit = sc.flag(n)
        out |= {n} if nds.u8(at) & bit else set()
    return out | {n for n in VARIABLES if nds.u16(sc.variable(n)) == VALUE}


def warp(nds: Nds, filled: bool, zone: int = NORTH) -> set[int]:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done = []

    def on73(addr, size):
        if not done:
            done.append(1)
            if filled:
                fill(nds)
            nds.write(nds.u32(nds.register("r0") + SCRIPT_AT) + 2, words(WARP, zone, 0, *TILES[zone], UP) + words(END))

    hook = sc.handler(nds, 73)
    nds.hook("exec", hook, on73)
    nds.hold("a")
    nds.run(HELD)
    nds.hold()
    nds.run(SETTLE)
    nds.hook("exec", hook, None)
    assert nds.u16(ZONE_WORD) == zone
    return held(nds)


def edge(nds: Nds, filled: bool, zone: int = NORTH) -> set[int]:
    warp(nds, False, zone)
    other = SOUTH if zone == NORTH else NORTH
    if filled:
        fill(nds)
    nds.hold("down" if zone == NORTH else "up")
    for _ in range(WALKS):
        nds.run(WALK)
        if nds.u16(ZONE_WORD) == other:
            break
    nds.hold()
    nds.run(WARM)
    assert nds.u16(ZONE_WORD) == other
    return held(nds)


def steps(nds: Nds, filled: bool, zone: int = NORTH) -> set[int]:
    """Two steps away from the edge, inside the zone."""
    warp(nds, False, zone)
    if filled:
        fill(nds)
    nds.hold("up")
    nds.run(STEPS)
    nds.hold()
    nds.run(WARM)
    assert nds.u16(ZONE_WORD) == zone
    return held(nds)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed, everything = 0, {*FLAGS, *VARIABLES}
    for name, run, zone, want in (("a warp to 350", warp, NORTH, WARP_CLEARS), ("a warp to 353", warp, SOUTH, WARP_CLEARS),
                                  ("the edge out of 350", edge, NORTH, EDGE_CLEARS),
                                  ("the edge out of 353", edge, SOUTH, EDGE_CLEARS), ("steps in 350", steps, NORTH, {STEP_FLAG})):
        scripts, left = run(nds, False, zone), run(nds, True, zone)
        cleared = everything - left - {ZONES_OWN}
        beyond, kept = sorted(map(hex, cleared - want)), sorted(map(hex, want - cleared))
        failed += bool(beyond or kept)
        print(f"\n{'FAIL' if beyond or kept else 'ok  '} {name}: beside the list {beyond}, not cleared {kept}; set by its "
              f"scripts {sorted(map(hex, scripts))}", flush=True)
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
