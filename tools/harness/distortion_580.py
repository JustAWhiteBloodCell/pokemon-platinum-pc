#!/usr/bin/env python3
"""What moves person 134 off zone 580's lift down and sets 0x4055 to 7 (distortion-world.md, 580). From
field_fill.py's way into 580, with 0x4055 at 6 as 576's scene leaves it and the progress word written as it loads.
- fill: the word as after the first two holes were filled and the third boulder sank in 579 (bits 5, 6, 7 and 10-13).
  The player fills the last hole (8) with boulder 0x82 as field_fill.py does, A is tapped through the hole's script,
  the player walks round to (85, 79), above 134 on (85, 80), and A is tapped.
- unfilled: the word with bits 5-7 set (all three holes' bits, so not the boulders' doing), the player warped to (85, 79)
  facing down, and A tapped; flag 0x9AD is never set.
Logged on the frames they change: 0x4055, flag 0x9AD, 134's tile and the player's. Checked:
- fill: flag 0x9AD is set after the last hole's script; talking to 134 then walks it down and off the column (to
  (84, 84)), after which 0x4055 is 7;
- unfilled: 134 and 0x4055 do not change.
About 2 min. usage: run.sh tools/harness/distortion_580.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_fill as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

STORY, STORY_VALUE, NEXT_VALUE, FILLED_FLAG, LIFT_GUARD = 0x4055, 6, 7, 0x9AD, 134
FILL_BITS, UNFILLED_BITS = 0x20 | 0xC0 | 0x3C00, 0xE0
ABOVE_GUARD, GUARD, GUARD_AWAY = (85, 79), (85, 80), (84, 84)
ORIGIN_X, ORIGIN_Z = 56, 38  # zone 580's grid origin in world tiles
# From the filled hole to the tile above 134, on 580's grid: (axis, key held, grid tile to reach).
ROUTE = [("z", "down", 24), ("x", "left", 25), ("z", "down", 35), ("x", "right", 29), ("z", "down", 41)]
WALK_AFTER, FRAMES, TAP = 1300, 4000, 8


def run(nds: Nds, fill: bool) -> list:
    """The changes, as (frame, what, value)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, frame = [False], [0]
    bits = FILL_BITS if fill else UNFILLED_BITS
    start = (86, 55) if fill else ABOVE_GUARD

    def on73(addr, size):
        if not done[0]:
            done[0] = True
            nds.write(sc.variable(STORY), STORY_VALUE.to_bytes(2, "little"))
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      words(ff.WARP, ff.FIRST_ZONE, 0, 74, 68, ff.FACING_RIGHT) + words(ff.WAIT, 60, 0x8004)
                      + words(ff.WARP, ff.ZONE, 0, *start, ff.FACING_DOWN) + words(ff.WAIT, 60, 0x8004)
                      + words(ff.SET_FLAG, ff.STRENGTH) + words(ff.END))

    def on_test(addr, size):
        word = nds.u32(nds.register("r0") + 4) + ff.PROGRESS_WORD
        if frame[0] > ff.READY // 2 and nds.u32(word) & ff.FIRST_BITS == ff.FIRST_BITS:
            nds.write(word, ((nds.u32(word) & ~ff.FIRST_BITS) | bits).to_bytes(4, "little"))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", ff.TEST_BIT, on_test)
    flag_at, flag_bit = sc.flag(FILLED_FLAG)
    player = sc.PLAYER_RECORD
    phase = "wait" if fill else "talk"
    route = list(ROUTE)
    last, log = {}, []
    nds.hold("a")
    for frame[0] in range(FRAMES):
        if frame[0] == 4:
            nds.hold()
        r = ff.record(nds, (ff.BOULDER, ff.FILLED))
        px, pz = nds.u32(player + ff.TILE_X), nds.u32(player + ff.TILE_Z)
        if fill and frame[0] >= ff.READY and r and phase in ("wait", "down", "right", "down2", "push"):
            bz = nds.u32(r + ff.TILE_Z)
            if phase == "wait":
                phase = "down"
                nds.hold("down")
            elif phase == "down" and bz == 60 and pz == 59:
                phase = "right"
                nds.hold("right")
            elif phase == "right" and px == 87:
                phase = "down2"
                nds.hold("down")
            elif phase == "down2" and pz == 60:
                phase = "push"
                nds.hold("left")
            elif phase == "push" and nds.u32(r + ff.TILE_X) == ff.HOLE_X:
                phase = "walk"
                nds.hold()
        elif phase == "walk" and frame[0] > WALK_AFTER:
            if not route:
                phase = "talk"
            else:
                axis, key, target = route[0]
                if ((px - ORIGIN_X) if axis == "x" else (pz - ORIGIN_Z)) == target:
                    route.pop(0)
                    nds.hold()
                else:
                    nds.hold(key)
        elif (phase == "talk" and frame[0] >= ff.READY) or phase == "walk":  # the hole's script has a message
            nds.hold(*(("a",) if frame[0] % TAP < 2 else ()))
        nds.run(1)
        guard = ff.record(nds, (LIFT_GUARD,))
        now = {"0x4055": nds.u16(sc.variable(STORY)), "flag": bool(nds.read(flag_at, 1)[0] & flag_bit),
               "134": (nds.u32(guard + ff.TILE_X), nds.u32(guard + ff.TILE_Z)) if guard else None,
               "player": (nds.u32(player + ff.TILE_X), nds.u32(player + ff.TILE_Z))}
        for k, v in now.items():
            if frame[0] >= ff.READY and last.get(k) != v:
                log.append((frame[0], k, v))
        last = now
    for addr in (sc.handler(nds, 73), ff.TEST_BIT):
        nds.hook("exec", addr, None)
    return log


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    fill, unfilled = run(nds, True), run(nds, False)
    nds.close()

    def first(log, what, value):
        return next((f for f, k, v in log if k == what and v == value), None)

    flagged, talked = first(fill, "flag", True), first(fill, "player", ABOVE_GUARD)
    away, story = first(fill, "134", GUARD_AWAY), first(fill, "0x4055", NEXT_VALUE)
    checks = {
        "fill: flag 0x9AD set before the player reaches 134": flagged is not None and talked is not None
        and flagged < talked,
        "fill: 134 walks off to (84, 84), then 0x4055 is 7": talked is not None and away is not None
        and story is not None and talked < away < story,
        "unfilled: 134 and 0x4055 stay": not [e for e in unfilled if e[1] in ("134", "0x4055", "flag")],
    }
    failed = 0
    for name, ok in checks.items():
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)
    if failed:
        for log in (fill, unfilled):
            print([e for e in log if e[1] != "player"][:20])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
