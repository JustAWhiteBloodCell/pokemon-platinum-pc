"""People with no ground (script-commands/800-899.md, Command 813), from the house state of script_commands.py: as
the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `190 zone 0 x z 1`, optionally `813`,
and a cry, so the player warps beside the person of the zone that the engine finds no ground under. The people's
records are 0x128 bytes each from the player's. Checked for zone 56 (tile (3, 11), beside person 0 at (2, 11)) and
zone 100 (tile (9, 6), beside person 0 at (9, 5)):
- the person's status word (+0) has 0x1000 120, 240 and 360 frames after the cry, and their tile (+0x64, +0x6C)
  does not change, while zone 56's person 2 walks;
- in zone 56 the top screen 120 frames after the cry differs with 813 from without it, the person drawn beside the
  player (pictures in .harness/work only), her status 0xF021 (0x2000 added) and her height (+0x74) 0, the player's,
  where it was 0x10000. Zone 100's person is drawn in neither run, and the screens are the same;
- warped to zone 579's (75, 69), every person of the Distortion World's list (ids 128-130 and 135-143) has status
  0x00800000 (height fixed) and not 0x1000, at heights 0x810000 and 0x730000, their events' heights.
About 3 min. usage: run.sh field_no_ground.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORD, PEOPLE = 0x128, 48
IN_USE, NO_GROUND, SHOWN, FIXED = 0x1, 0x1000, 0x2000, 0x00800000
LISTED = (*range(128, 131), *range(135, 144))
TOP = 256 * 192 * 3
WAIT = 120


def warp(nds: Nds, zone: int, x: int, z: int, show: bool) -> bool:
    """Warps the player to (x, z) of `zone`, then 813 if `show`; whether the cry came."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    cried = []

    def on73(addr, size):
        patch = words(190, zone, 0, x, z, 1) + (words(813) if show else b"") + words(76, 25, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: cried.append(True)}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(600):
        if f == 4:
            nds.hold()
        nds.run(1)
        if cried:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return bool(cried)


def people(nds: Nds) -> dict:
    """In-use people by id (+0x08): status, tile x and z, height."""
    out = {}
    for k in range(1, PEOPLE):
        at = sc.PLAYER_RECORD + RECORD * k
        if nds.u32(at) & IN_USE:
            out[nds.u32(at + 8)] = (nds.u32(at), nds.u32(at + 0x64), nds.u32(at + 0x6C), nds.u32(at + 0x74))
    return out


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for zone, x, z, tile in ((56, 3, 11, (2, 11)), (100, 9, 6, (9, 5))):
        arrived = warp(nds, zone, x, z, False)
        seen = []
        for _ in range(3):
            nds.run(WAIT)
            seen.append(people(nds))
        her = [s.get(0) for s in seen]
        check(f"zone {zone}: person 0 has no ground and stays at {tile}",
              arrived and all(h and h[0] & NO_GROUND and h[1:3] == tile for h in her),
              [(hex(h[0]), h[1], h[2]) if h else None for h in her])
        if zone == 56:
            walker = [s.get(2)[1:3] if s.get(2) else None for s in seen]
            check("zone 56: person 2 walks meanwhile", len(set(walker)) > 1, walker)
        pictures = []
        for show in (False, True):
            warp(nds, zone, x, z, show)
            nds.run(WAIT, render=4)
            nds.screenshot(ROOT / ".harness/work" / f"no_ground_{zone}_{'813' if show else 'plain'}.png")
            pictures.append((nds.screens()[:TOP], people(nds).get(0)))
        (plain, before), (shown, after) = pictures
        differ = sum(plain[i:i + 3] != shown[i:i + 3] for i in range(0, TOP, 3))
        if zone == 56:
            check("zone 56: 813 shows her at the player's height",
                  differ > 0 and after[0] == before[0] | SHOWN and before[3] == 0x10000 and after[3] == 0,
                  (differ, hex(before[0]), hex(after[0]), hex(before[3]), hex(after[3])))
        else:
            check("zone 100: drawn in neither run", differ == 0 and after[0] & SHOWN, (differ, hex(after[0])))
    warp(nds, 579, 75, 69, False)
    nds.run(WAIT)
    found = people(nds)
    listed = {i: (hex(found[i][0]), hex(found[i][3])) for i in LISTED if i in found}
    check("zone 579: the listed people have fixed heights and ground",
          len(listed) == len(LISTED) and all(found[i][0] & FIXED and not found[i][0] & NO_GROUND for i in LISTED)
          and {found[i][3] for i in LISTED} == {0x810000, 0x730000}, listed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
