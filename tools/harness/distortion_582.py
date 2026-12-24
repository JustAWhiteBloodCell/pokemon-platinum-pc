#!/usr/bin/env python3
"""Zone 582's way out after Giratina's battle (distortion-world.md, Listed people at a field start): when the game puts
up persons 0x83 and 0x84. From the house state of script_commands.py, the test-bed script after 73 is rewritten to give
a level 100 Pokémon, warp (190) to zone 579 (as field_fill.py, so overlay 9 is loaded), wait, warp to zone 582 at
(15, 14) facing up with 0x4055 at 13, wait and end. A is tapped below Giratina; in the battle the foe's HP is held at
1 and the lead's first move is Surf, so the first hit wins.
Logged on the frames they change: 0x4055, the zone, the player's tile, the records of 0x80 (Giratina's shadow, if
any), 0x83 and 0x84 (tile, or none); the trainer loader's and the battle's runs; and the frames of the special map's
start routine (overlay 5, 0x021D19FC) and overlay 9's setup (0x02249960), both the explainer's addresses.
Checked:
- before the battle 0x83 and 0x84 are not up;
- after the battle 0x4055 is 14 and both are up, 0x83 at (15, 13) and 0x84 at (15, 15);
- they come up in a frame at or after the setup's run that follows the battle, and after 0x4055 became 14.
About 3 min. usage: run.sh tools/harness/distortion_582.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_fill as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from audio_battle_music import GIFT, HP, MOVES, PP, SURF, SURF_PP  # noqa: E402
from battle_force import BATTLER_SIZE, BATTLERS, ENEMY, battler  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

STORY, BEFORE, AFTER, ZONE, START, FACING_UP = 0x4055, 13, 14, 582, (15, 14), 0
GIRATINA, SHADOW, EXIT, OTHER = 487, 0x80, 0x83, 0x84
START_ROUTINE, SETUP = 0x021D19FC, 0x02249960
READY, FRAMES, TAP = 460, 9000, 8


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, frame, events = [False], [0], []

    def on73(addr, size):
        if not done[0]:
            done[0] = True
            nds.write(sc.variable(STORY), BEFORE.to_bytes(2, "little"))
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      GIFT + words(ff.WARP, ff.FIRST_ZONE, 0, 74, 68, ff.FACING_RIGHT) + words(ff.WAIT, 60, 0x8004)
                      + words(ff.WARP, ZONE, 0, *START, FACING_UP) + words(ff.WAIT, 60, 0x8004) + words(ff.END))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", sc.TRAINER_LOADER, lambda a, s: events.append((frame[0], "trainer loader")))
    nds.hook("exec", START_ROUTINE, lambda a, s: events.append((frame[0], "start routine")))
    nds.hook("exec", SETUP, lambda a, s: events.append((frame[0], "setup")))
    player = sc.PLAYER_RECORD
    nds.hold("a")
    last, log, fighting = {}, [], []
    for frame[0] in range(FRAMES):
        f = frame[0]
        in_battle = battler(nds, ENEMY)["species"] == GIRATINA and battler(nds, ENEMY)["max_hp"] > 0
        if in_battle:
            if not fighting:
                fighting.append(f)
            if battler(nds, ENEMY)["hp"] > 1:
                nds.w16(BATTLERS + BATTLER_SIZE + HP, 1)
            nds.w16(BATTLERS + MOVES, SURF)
            nds.write(BATTLERS + PP, bytes([SURF_PP]))
            nds.w16(BATTLERS + HP, battler(nds, 0)["max_hp"])
        if f == 4:
            nds.hold()
        elif f >= READY:
            nds.hold(*(("a",) if f % TAP < 2 else ()))
        nds.run(1)
        now = {"0x4055": nds.u16(sc.variable(STORY)), "zone": nds.u16(0x0227F430),
               "player": (nds.u32(player + ff.TILE_X), nds.u32(player + ff.TILE_Z)), "battle": in_battle}
        for who in (SHADOW, EXIT, OTHER):
            r = ff.record(nds, (who,))
            now[hex(who)] = (nds.u32(r + ff.TILE_X), nds.u32(r + ff.TILE_Z)) if r else None
        changed = {k: v for k, v in now.items() if last.get(k) != v}
        log.extend((f, k, v) for k, v in changed.items())
        last = now
        if now["0x4055"] == AFTER and now[hex(EXIT)] and now[hex(OTHER)] and f > (fighting[0] if fighting else f) + 200:
            break
    nds.close()

    def first(what, value=None, after=0):
        return next((f for f, k, v in log if k == what and f >= after and (v == value if value is not None else v)), None)

    for e in sorted(log + [(f, w, "") for f, w in events]):
        if e[0] >= READY:
            print("LOG", e, flush=True)
    began = fighting[0] if fighting else None
    after = first("0x4055", AFTER)
    exit_up, other_up = first(hex(EXIT)), first(hex(OTHER))
    setups = [f for f, w in events if w == "setup" and began is not None and f > began]
    checks = {
        "the battle begins": began is not None,
        "before the battle 0x83 and 0x84 are not up": began is not None
        and not [e for e in log if e[0] < began and e[1] in (hex(EXIT), hex(OTHER)) and e[2]],
        "after it 0x4055 is 14": after is not None,
        "0x83 comes up at (15, 13), 0x84 at (15, 15)": exit_up is not None and other_up is not None
        and last.get(hex(EXIT)) == (15, 13) and last.get(hex(OTHER)) == (15, 15),
        "they come up after 0x4055 is 14 and at or after a setup run after the battle": exit_up is not None
        and after is not None and exit_up >= after and bool(setups) and exit_up >= setups[0],
    }
    failed = 0
    for name, ok in checks.items():
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)
    print("began", began, "0x4055=14", after, "0x83", exit_up, "0x84", other_up, "setups", setups[:4])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
