#!/usr/bin/env python3
"""Zone 581's battle with Cyrus (distortion-world.md, 581): what starts it after 581's trigger sets 0x4055 to 9. From
the house state of script_commands.py, the test-bed script after 73 is rewritten to warp (190) to zone 579 (as
field_fill.py, so overlay 9 is loaded), wait, warp to zone 581 at world (85, 78) (581's grid (11, 46)) facing up with
0x4055 at 8, wait and end. Up is held for two tiles, onto the trigger row (84-86, 76), then A is tapped through the scene; at frame 2200 up is held
for a tile, to (85, 75) below Cyrus, and A tapped.
Logged on the frames they change: 0x4055, the player's tile, and the tiles of persons 0x80 and 0x81 (Cyrus); and the
trainer loader's runs (0x02079170). Checked:
- the scene walks Cyrus from (85, 70) down to (85, 74) and sets 0x4055 to 9, with no battle;
- talking to him from (85, 75) then loads his party (the battle starts).
About 2 min. usage: run.sh tools/harness/distortion_581.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_fill as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

STORY, BEFORE, ZONE, START, FACING_UP = 0x4055, 8, 581, (85, 78), 0
SHADOW, CYRUS = 0x80, 0x81
READY, FRAMES, TAP, TALK = 460, 4000, 8, 2200
CYRUS_FROM, CYRUS_TO, BELOW = (85, 70), (85, 74), (85, 75)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, frame, loads = [False], [0], []

    def on73(addr, size):
        if not done[0]:
            done[0] = True
            nds.write(sc.variable(STORY), BEFORE.to_bytes(2, "little"))
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      words(ff.WARP, ff.FIRST_ZONE, 0, 74, 68, ff.FACING_RIGHT) + words(ff.WAIT, 60, 0x8004)
                      + words(ff.WARP, ZONE, 0, *START, FACING_UP) + words(ff.WAIT, 60, 0x8004) + words(ff.END))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", sc.TRAINER_LOADER, lambda a, s: loads.append(frame[0]))
    player = sc.PLAYER_RECORD
    nds.hold("a")
    last, log = {}, []
    for frame[0] in range(FRAMES):
        f = frame[0]
        if f == 4:
            nds.hold()
        elif READY <= f < READY + 40 or TALK <= f < TALK + 20:
            nds.hold("up")
        elif f >= READY + 40:
            nds.hold(*(("a",) if f % TAP < 2 else ()))
        nds.run(1)
        now = {"0x4055": nds.u16(sc.variable(STORY)),
               "player": (nds.u32(player + ff.TILE_X), nds.u32(player + ff.TILE_Z)),
               "zone": nds.u16(0x0227F430)}
        for who in (SHADOW, CYRUS):
            r = ff.record(nds, (who,))
            now[hex(who)] = (nds.u32(r + ff.TILE_X), nds.u32(r + ff.TILE_Z)) if r else None
        changed = {k: v for k, v in now.items() if last.get(k) != v}
        log.extend((f, k, v) for k, v in changed.items())
        last = now
    nds.close()

    def first(what, value):
        return next((f for f, k, v in log if k == what and v == value), None)

    walked, nine, below = first(hex(CYRUS), CYRUS_TO), first("0x4055", 9), first("player", BELOW)
    checks = {
        "the scene walks Cyrus down and sets 0x4055 to 9, with no battle": first(hex(CYRUS), CYRUS_FROM) is not None
        and walked is not None and nine is not None and walked < nine and not [f for f in loads if f < TALK],
        "talking to him from (85, 75) starts the battle": below is not None and any(f > below for f in loads),
    }
    failed = 0
    for name, ok in checks.items():
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)
    if failed:
        print([e for e in log if e[0] >= READY][:30], loads[:5])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
