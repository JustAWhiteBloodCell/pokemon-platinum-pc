"""Command 235, the scripted white-out (script-commands/200-299.md, Command 235), from make_states' battle-jit.dst:
the opening's
battle on Route 201 (zone 342), lost with the player's Turtwig written to 1 HP. As the 236 after the battle starts, the
script after its operand is rewritten to 235 and an end, so 235 runs where the game's scripts run it: after a lost
battle, with no 161 to start the map. A is pressed for 6 frames in every 30. Checked, each from a fresh load, with the
respawn id (the u16 at RAM 0x0227F498) as found (1, home) and written to 2:
- 235 runs 2 frames after the 236, and the zone becomes the respawn's inside zone 6 frames after the 235: home 414 at
  (8, 8), or the Pokémon Center 420 at (8, 6), with the escape location's warp -1 written there;
- the common script that starts is 2020 (0x7E4) at home and 2021 (0x7E5) in the Center;
- the party's HP stays 0 until that script's 334, and the money is the battle's 2,960 throughout.
About 1 min. usage: run.sh script_whiteout.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_center as cc  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

RESPAWN = 0x0227F498  # the zone word's record +0x68 (field-movement.md, Teleport)
COMMON = 0x0203E8E0  # starts a common script, its number in r1
MONEY = 0x0227E1B0 + 0x7C
FRAMES = 2400


def ran(n: Nds, respawn: int | None) -> tuple[list[tuple], list[tuple]]:
    """The commands', the common script's and 334's frames with the zone, HP and money; and the zone's changes."""
    n.load(bt.STATES / "battle-jit.dst")
    bt.set_hp(n, 1, n.u16(bt.BATTLERS + bt.MAX_HP))
    if respawn is not None:
        n.write(RESPAWN, struct.pack("<H", respawn))
    frame, log, zones = [0], [], []

    def mark(what, value=None):
        log.append((what, frame[0], n.u16(cc.ZONE), value, cc.member(n, 0)[3], n.u32(MONEY)))

    def on236(addr, size):
        n.write(n.u32(n.register("r0") + 8) + 2, sc.words(235, 2))
        mark(236)

    hooks = {sc.handler(n, 236): on236, sc.handler(n, 235): lambda a, s: mark(235),
             sc.handler(n, 334): lambda a, s: mark(334), COMMON: lambda a, s: mark("common", n.register("r1"))}
    for a, f in hooks.items():
        n.hook("exec", a, f)
    for f in range(FRAMES):
        frame[0] = f
        n.hold("a") if f % 30 < 6 else n.hold()
        n.run(1)
        z = n.u16(cc.ZONE)
        if not zones or zones[-1][1] != z:
            zones.append((f, z, n.u32(cc.ZONE + 4), n.u32(cc.ZONE + 8), n.u32(cc.ZONE + 12)))
    n.hold()
    for a in hooks:
        n.hook("exec", a, None)
    return log, zones


def at(log: list[tuple], what) -> tuple | None:
    return next((e for e in log if e[0] == what), None)


def main() -> int:
    n = Nds(sys.argv[1], jit=False)
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for respawn, zone, x, z, script in ((None, 414, 8, 8, 0x7E4), (2, 420, 8, 6, 0x7E5)):
        log, zones = ran(n, respawn)
        after, out, common, heal = at(log, 236), at(log, 235), at(log, "common"), at(log, 334)
        moved = zones[1] if len(zones) > 1 else None
        check(f"respawn {respawn or 1}: 235 two frames after 236, zone {zone} six after it",
              after and out and out[1] == after[1] + 2 and moved and moved[0] == out[1] + 6
              and moved[1:] == (zone, 0xFFFFFFFF, x, z), (after, out, zones))
        check(f"respawn {respawn or 1}: common script {script}, HP 0 until 334, money 2960",
              common and common[3] == script and heal and common[4] == 0
              and all(e[5] == 2960 for e in log), (common, heal))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
