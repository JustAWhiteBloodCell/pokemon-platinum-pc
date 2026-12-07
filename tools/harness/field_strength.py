"""Pushing a boulder with Strength (field-movement.md, Strength), from the house state of script_commands.py: as the
test-bed script's 73 starts, a party of one is written to save section 2 as in field_facing.py (its first move 70,
Strength), all eight badges are set, and the test-bed script after 73 rewritten to a warp (190) to zone 245 at
(41, 33), facing down at a boulder (a person of look 84 and script 10002) on (41, 34), and 2. With Strength, A is
pressed every 24 frames from 300 to 1100, which runs the boulder's script 10002, answers YES and pages its messages;
then down is held from 1200 to 1400. The player's and the boulder's records (tile at +0x58 and +0x60, drawn z at
+0x78) are read after each frame. Checked:
- with Strength, flag 0x962 is set, and while down is held the boulder's tile changes every 50 frames, to 35, 36 and
  37 and 38, at T, T + 50, T + 100 and T + 150; the player's 18 frames after each, to 34-37; the boulder's drawn z
  moves 1/16 tile every 2 frames over the 32 frames before its tile changes (T is 1240, 33 frames after the script's
  end), and the player stays still until the boulder's tile has changed;
- without Strength (no A presses), down held from 1200 to 1400 moves neither.
About 30 s. usage: run.sh field_strength.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_facing as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORD = 0x128  # bytes between the people's records, the player's first
STRENGTH = 0x962


def pushed(nds: Nds, use_strength: bool) -> tuple[bool, list, list, list]:
    """Flag 0x962 after the presses, the (frame, z) changes of the boulder's and the player's tiles, and the boulder's
    drawn z by frame, from 1200."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    section = ff.SAVE + 0x14 + nds.u32(ff.SAVE + 0x2002C + 16 * 2)
    rewritten = []

    def on73(addr, size):
        if rewritten:
            return
        rewritten.append(1)
        nds.w32(section, 6)
        nds.w32(section + 4, 1)
        nds.write(section + 8, bytes(ff.SLOT))
        nds.w16(section + 8 + 4, 1)
        nds.w16(section + 8 + 8, 387)
        nds.w16(section + 8 + 0x28, 70)
        nds.w16(section + 8 + 0x8E, 20)
        nds.write(ff.BADGES, bytes([0xFF]))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, 245, 0, 41, 33, 1) + words(2))

    nds.hook("exec", sc.handler(nds, 73), on73)
    boulder, flag = None, None
    boulder_tiles, player_tiles, drawn = [], [], []
    for f in range(1450):
        if f == 0 or (use_strength and 300 <= f < 1100 and f % 24 == 0):
            nds.hold("a")
        elif f == 3 or (use_strength and 300 <= f < 1100 and f % 24 == 3):
            nds.hold()
        if f == 1200:
            nds.hold("down")
        if f == 1400:
            nds.hold()
        nds.run(1)
        if f == 260:
            boulder = next(sc.PLAYER_RECORD + RECORD * i for i in range(40)
                           if (nds.u32(sc.PLAYER_RECORD + RECORD * i + 0x58),
                               nds.u32(sc.PLAYER_RECORD + RECORD * i + 0x60)) == (41, 34))
        if f == 1199:
            flag = bool(nds.read(sc.BLOCK + 0x240 + STRENGTH // 8, 1)[0] >> STRENGTH % 8 & 1)
        if f >= 1200:
            for record, tiles in ((boulder, boulder_tiles), (sc.PLAYER_RECORD, player_tiles)):
                z = nds.u32(record + 0x60)
                if not tiles or tiles[-1][1] != z:
                    tiles.append((f, z))
            drawn.append((f, nds.u32(boulder + 0x78) >> 12))
    nds.hook("exec", sc.handler(nds, 73), None)
    return flag, boulder_tiles[1:], player_tiles[1:], drawn


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    results = []

    def check(name, ok, got):
        results.append(ok)
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    flag, boulder, player, drawn = pushed(nds, True)
    check("Strength on", flag, flag)
    t = boulder[0][0] if boulder else 0
    check("boulder tiles", boulder == [(t + 50 * k, 35 + k) for k in range(4)], boulder)
    check("player tiles", player == [(t + 18 + 50 * k, 34 + k) for k in range(4)], player)
    slide = [z for f, z in drawn if t - 32 <= f <= t]
    steps = [b - a for a, b in zip(slide, slide[1:])]
    check("boulder slides 1/16 tile every 2 frames", slide[-1] - slide[0] == 16 and set(steps) <= {0, 1}
          and all(steps[i] + steps[i + 1] == 1 for i in range(0, len(steps) - 1, 2)), slide)
    flag, boulder, player, _ = pushed(nds, False)
    check("without Strength", not flag and boulder == [] and player == [], (flag, boulder, player))
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
