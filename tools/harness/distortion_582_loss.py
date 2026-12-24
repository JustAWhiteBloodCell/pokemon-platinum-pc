#!/usr/bin/env python3
"""Giratina's battle lost in zone 582 (distortion-world.md, Listed people at a field start). From the house state of
script_commands.py, the test-bed script after 73 is rewritten to give a level 100 Pokémon, warp (190) to zone 579 (as
field_fill.py, so overlay 9 is loaded), wait, warp to zone 582 at (15, 14) facing up with 0x4055 at 13, wait and end.
A is tapped below Giratina; in the battle the lead's HP is held at 1 and its one move is Splash, so it faints.
Logged on the frames they change: 0x4055, the zone, the player's tile and facing, the records of 0x80, 0x83 and 0x84;
the runs of commands 235, 236 and 237, the special map's start routine (overlay 5, 0x021D19FC) and overlay 9's setup
(0x02249960), both the explainer's addresses.
Checked:
- the battle begins, then 236 and 235 run;
- the player wakes in zone 414;
- 0x4055 stays 13, and 0x83 and 0x84 are never up.
About 2 min. usage: run.sh tools/harness/distortion_582_loss.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_fill as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from audio_battle_music import GIFT, HP, MOVES, PP  # noqa: E402
from battle_force import BATTLERS, ENEMY, battler  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

STORY, BEFORE, ZONE, START, FACING_UP, WOKE_IN = 0x4055, 13, 582, (15, 14), 0, 414
GIRATINA, SHADOW, EXIT, OTHER = 487, 0x80, 0x83, 0x84
START_ROUTINE, SETUP = 0x021D19FC, 0x02249960
READY, FRAMES, TAP, SPLASH, SPLASH_PP = 460, 4000, 8, 150, 40
ZONE_NOW, FACING_AT = 0x0227F430, 0x28  # the current zone; the player record's facing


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
    nds.hook("exec", START_ROUTINE, lambda a, s: events.append((frame[0], "start routine")))
    nds.hook("exec", SETUP, lambda a, s: events.append((frame[0], "setup")))
    for cmd in (235, 236, 237):
        nds.hook("exec", sc.handler(nds, cmd), lambda a, s, cmd=cmd: events.append((frame[0], f"cmd {cmd}")))
    player = sc.PLAYER_RECORD
    nds.hold("a")
    last, log, fighting = {}, [], []
    for frame[0] in range(FRAMES):
        f = frame[0]
        in_battle = battler(nds, ENEMY)["species"] == GIRATINA and battler(nds, ENEMY)["max_hp"] > 0
        if in_battle:
            if not fighting:
                fighting.append(f)
            nds.w16(BATTLERS + MOVES, SPLASH)
            nds.write(BATTLERS + PP, bytes([SPLASH_PP]))
            if battler(nds, 0)["hp"] > 1:
                nds.w16(BATTLERS + HP, 1)
        if f == 4:
            nds.hold()
        elif f >= READY:
            nds.hold(*(("a",) if f % TAP < 2 else ()))
        nds.run(1)
        now = {"0x4055": nds.u16(sc.variable(STORY)), "zone": nds.u16(ZONE_NOW),
               "player": (nds.u32(player + ff.TILE_X), nds.u32(player + ff.TILE_Z)), "battle": in_battle,
               "facing": nds.u32(player + FACING_AT)}
        for who in (SHADOW, EXIT, OTHER):
            r = ff.record(nds, (who,))
            now[hex(who)] = (nds.u32(r + ff.TILE_X), nds.u32(r + ff.TILE_Z)) if r else None
        changed = {k: v for k, v in now.items() if last.get(k) != v}
        log.extend((f, k, v) for k, v in changed.items())
        last = now
        if now["zone"] == WOKE_IN and f > (fighting[0] if fighting else f) + 60:
            break
    nds.close()

    def first(what, value=None, after=0):
        hits = (f for f, k, v in log if k == what and f >= after and (v == value if value is not None else v))
        return next(hits, None)

    for e in sorted(log + [(f, w, "") for f, w in events]):
        if e[0] >= READY:
            print("LOG", e, flush=True)
    began = fighting[0] if fighting else None
    ran = {w: f for f, w in reversed(events)}
    woke = first("zone", WOKE_IN)
    checks = {
        "the battle begins": began is not None,
        "then 236 and 235 run": began is not None and ran.get("cmd 236", -1) > began
        and ran.get("cmd 235", -1) >= ran["cmd 236"],
        "the player wakes in zone 414": woke is not None,
        "0x4055 stays 13": last.get("0x4055") == BEFORE and first("0x4055", BEFORE + 1) is None,
        "0x83 and 0x84 are never up": first(hex(EXIT)) is None and first(hex(OTHER)) is None,
    }
    failed = 0
    for name, ok in checks.items():
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)
    print("began", began, "236", ran.get("cmd 236"), "235", ran.get("cmd 235"), "zone 414", woke)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
