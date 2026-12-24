#!/usr/bin/env python3
"""Zone 582 walked into from below (distortion-world.md, Listed people at a field start): who stands there. From the
house state of script_commands.py, the test-bed script after 73 gives a level 100 Pokémon, warps (190) to zone 579
(as field_fill.py, so overlay 9 is loaded), waits, warps to zone 582 at (15, 25) facing up with 0x4055 at 10, waits
and ends. Then up is held to (15, 14) and A tapped.
Up is held with A tapped, as the scene on the way (0x4055 to 11, then 13) has messages. Logged: every map object in
use with local id 0x80 seen in 582 (its tile and look, +0x10); the frame the battle begins.
Checked:
- in 582 there is one object 0x80, Giratina's (look 230) at (15, 13): none of zone 583's (look 0x2000 at (116, 74));
- A below it starts the battle with Giratina.
About 2 min. usage: run.sh tools/harness/distortion_582_walk.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_fill as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from audio_battle_music import GIFT  # noqa: E402
from battle_force import ENEMY, battler  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

STORY, STORY_VALUE, ZONE, START, STOP, FACING_UP = 0x4055, 10, 582, (15, 25), (15, 14), 0
GIRATINA, SHADOW, GIRATINA_LOOK = 487, 0x80, 230
LOOK, READY, FRAMES, TAP = 0x10, 460, 3000, 8


def objects(nds: Nds, who: int) -> list[tuple]:
    out = []
    for k in range(ff.MOST):
        r = ff.RECORDS + ff.RECORD_SIZE * k
        if nds.u32(r) & ff.IN_USE and nds.u32(r + ff.LOCAL_ID) == who:
            out.append((nds.u32(r + ff.TILE_X), nds.u32(r + ff.TILE_Z), nds.u32(r + LOOK)))
    return out


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done = [False]

    def on73(addr, size):
        if not done[0]:
            done[0] = True
            nds.write(sc.variable(STORY), STORY_VALUE.to_bytes(2, "little"))
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      GIFT + words(ff.WARP, ff.FIRST_ZONE, 0, 74, 68, ff.FACING_RIGHT) + words(ff.WAIT, 60, 0x8004)
                      + words(ff.WARP, ZONE, 0, *START, FACING_UP) + words(ff.WAIT, 60, 0x8004) + words(ff.END))

    nds.hook("exec", sc.handler(nds, 73), on73)
    player = sc.PLAYER_RECORD
    nds.hold("a")
    at_start = at_stop = began = None
    seen = set()
    for f in range(FRAMES):
        if f == 4:
            nds.hold()
        tile = (nds.u32(player + ff.TILE_X), nds.u32(player + ff.TILE_Z))
        if f >= READY:
            if at_start is None:
                at_start = (f, nds.u16(0x0227F430), tile, objects(nds, SHADOW))
            if tile != STOP and at_stop is None:
                nds.hold(*(("up", "a") if f % TAP < 2 else ("up",)))
            else:
                if at_stop is None:
                    at_stop = (f, tile, objects(nds, SHADOW))
                nds.hold(*(("a",) if f % TAP < 2 else ()))
        nds.run(1)
        if f >= READY and nds.u16(0x0227F430) == ZONE:
            seen.update(objects(nds, SHADOW))
        if battler(nds, ENEMY)["species"] == GIRATINA and battler(nds, ENEMY)["max_hp"] > 0:
            began = f
            break
    nds.close()
    print("start", at_start, "stop", at_stop, "battle", began, "0x80 seen", sorted(seen), flush=True)
    checks = {
        "the player walks to (15, 14) in 582": at_stop is not None and at_start[1] == ZONE,
        "in 582 object 0x80 is only Giratina's, look 230 at (15, 13), none of 583's": seen == {(15, 13, GIRATINA_LOOK)},
        "A below it starts the battle with Giratina": began is not None,
    }
    failed = 0
    for name, ok in checks.items():
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
