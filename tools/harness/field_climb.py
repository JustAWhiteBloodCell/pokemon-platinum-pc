"""Commands 193 (Waterfall) and 191 (Rock Climb) as the game's own facing scripts run them
(script-commands/100-199.md, Commands
191 and 193), from the house state of script_commands.py: as the test-bed script's 73 starts, a party of one is
written to save section 2 as in field_facing.py (its moves 57, 431, 127 and 33; the game reads it as an egg, species
494, for the cry), all eight badges are set, and the test-bed script after 73 rewritten to a warp (190), with 192 after
it for the waterfall, and 2. For the waterfall, the direction is held from frame 400 to 440 to surf to the tile before
it and the party written again at 495 (192 leaves it unreadable); then A is pressed every 24 frames, which starts the
facing script, answers its question YES and pages its messages. The player's tile (record +0x58, +0x60) and the surf
state word (0x022A6454) are read after each frame. Checked, frames counted from 193 or 191:
- the waterfall, zone 172: up from (843, 570) and down from (843, 568), the cut-in's cry at 75, the player on the
  tile two ahead (past the waterfall, 569) at 316 with no tile between, still surfing, and the next command (513) in
  frame 316;
- climb walls (0x4B up and down, 0x4C left): the player steps a tile at a time, the first at F, the second 10 frames
  later whatever it is, then 8 frames a tile while the tile ahead is a wall for the facing, then 16 frames to the
  tile past it, and 513 runs the frame after; never surfing. F is 141 with the cry at 75 (zones 336 up and 469),
  142 (zone 262, zone 336 left) and 144 with the cry at 76 (zone 132, whose last tile takes 15). Walls of 1, 2, 4
  and 8 tiles: a wall of 1 (zone 336) moves the player 3 tiles, as one of 2.
About 2 min. usage: run.sh field_climb.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_facing as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SURF_STATE = 0x022A6454


def ran(nds: Nds, warp: tuple, surf_to: str | None) -> tuple[list, list]:
    """From the command (191 or 193): the frames of the cry and of 513, and each (frame, tile, surf state) that changed."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    section = ff.SAVE + 0x14 + nds.u32(ff.SAVE + 0x2002C + 16 * 2)
    frame, events, rewritten = [0], [], []

    def party():
        nds.w32(section, 6)
        nds.w32(section + 4, 1)
        nds.write(section + 8, bytes(ff.SLOT))
        nds.w16(section + 8 + 4, 1)
        nds.w16(section + 8 + 8, 387)
        for i, move in enumerate((57, 431, 127, 33)):
            nds.w16(section + 8 + 0x28 + 2 * i, move)
        nds.w16(section + 8 + 0x8E, 20)

    def on73(addr, size):
        if rewritten:
            return
        rewritten.append(1)
        party()
        nds.write(ff.BADGES, bytes([0xFF]))
        patch = words(190, *warp) + (words(192, 0) if surf_to else b"") + words(2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: events.append(("cry", frame[0]))}
    for c in (191, 193, 513):
        hooks[sc.handler(nds, c)] = lambda a, n, c=c: events.append((c, frame[0]))
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    presses = {0} | set(range(500, 1300, 24)) if surf_to else set(range(300, 1100, 24))
    changes, last = [], None
    for f in range(1300):
        frame[0] = f
        if surf_to and 400 <= f < 440:
            nds.hold(surf_to)
        elif f in presses:
            nds.hold("a")
        elif f - 3 in presses or f == 440:
            nds.hold()
        if f == 495 and surf_to:
            party()
        nds.run(1)
        now = ((nds.u32(sc.PLAYER_RECORD + 0x58), nds.u32(sc.PLAYER_RECORD + 0x60)), nds.u32(SURF_STATE))
        if now != last:
            changes.append((f, *now))
            last = now
    for a in hooks:
        nds.hook("exec", a, None)
    at = next((f for k, f in events if k in (191, 193)), None)
    if at is None:
        return [], []
    marks = [(k, f - at) for k, f in events if f >= at and k in ("cry", 513)][:2]
    return marks, [(f - at, *rest) for f, *rest in changes if f > at]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    cases = [
        ("waterfall up", (172, 0, 843, 574, 0), "up",
         ([("cry", 75), (513, 316)], [(316, (843, 568), 2)])),
        ("waterfall down", (172, 0, 843, 563, 1), "down",
         ([("cry", 75), (513, 316)], [(316, (843, 570), 2)])),
    ]
    walls = [  # name, warp, cry, the frame of each tile, the tiles
        ("wall of 2 up, zone 132", (132, 0, 691, 617, 0), 76, [144, 154, 169], [(691, z) for z in (616, 615, 614)]),
        ("wall of 2 down, zone 132", (132, 0, 691, 614, 1), 76, [144, 154, 169], [(691, z) for z in (615, 616, 617)]),
        ("wall of 4 up, zone 262", (262, 0, 748, 254, 0), 75, [142, 152, 160, 168, 184],
         [(748, z) for z in range(253, 248, -1)]),
        ("wall of 1 up, zone 336", (336, 0, 720, 798, 0), 75, [141, 151, 167], [(720, z) for z in (797, 796, 795)]),
        ("wall of 8 up, zone 469", (469, 0, 705, 340, 0), 75, [141, 151] + list(range(159, 200, 8)) + [215],
         [(705, z) for z in range(339, 330, -1)]),
        ("0x4C left, zone 336", (336, 0, 692, 781, 2), 75, [142, 152, 168], [(x, 781) for x in (691, 690, 689)]),
    ]
    for name, warp, cry, frames, tiles in walls:
        cases.append((name, warp, None, ([("cry", cry), (513, frames[-1] + 1)],
                                         [(f, t, 0) for f, t in zip(frames, tiles)])))
    results = []
    for name, warp, surf_to, want in cases:
        got = ran(nds, warp, surf_to)
        results.append(got == want)
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {got}", flush=True)
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
