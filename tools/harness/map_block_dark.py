"""The Hearthome Gym's dark rooms, the map block's kind 2 (docs/re/map-blocks.md, Kind 2).

From the house state of script_commands.py, the test-bed script's 73 is rewritten to a warp (190) into zone 89 onto
a tile near its trainer (event 0, script 0xD1C), facing a given way, the player standing still after. Logged for each
case: the frame the trainer-sight script (3928) starts, seen by its command 184 running; the player's and the
trainer's tiles then; the player's facing and the trainer's range; and the trainer's tile and facing as they change.
usage: run.sh map_block_dark.py ROM [dx,dz,facing ...]   (dx, dz from (11, 8); facing 0 up, 1 down, 2 left, 3 right)
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ROOM, TRAINER = 89, (11, 8)
WARP, END, SIGHT_COMMAND = 190, 2, 184
FRAMES = 240
SIZE, FACING, RANGE = 0x128, 0x28, 0x38  # the trainer is record 1


def tile(nds: Nds, offset: int) -> tuple[int, int]:
    return nds.u32(sc.PLAYER_RECORD + offset + 0x64), nds.u32(sc.PLAYER_RECORD + offset + 0x6C)


def seen(nds: Nds, at: tuple[int, int], facing: int):
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, frame, got, steps = [], [0], [], []

    def on73(addr, n):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(WARP, ROOM, 0, *at, facing) + words(END))

    def on_sight(addr, n):
        got.append((frame[0], tile(nds, 0), tile(nds, SIZE), nds.u32(sc.PLAYER_RECORD + FACING),
                    nds.u32(sc.PLAYER_RECORD + SIZE + RANGE), steps[:]))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, SIGHT_COMMAND): on_sight}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    for f in range(300 + FRAMES):
        frame[0] = f
        nds.run(1)
        t = (tile(nds, SIZE), nds.u32(sc.PLAYER_RECORD + SIZE + FACING))
        if done and (not steps or steps[-1][1:] != t):
            steps.append((f, *t))
        if got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got[0] if got else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    for a in sys.argv[2:]:
        dx, dz, facing = (int(v) for v in a.split(","))
        at = (TRAINER[0] + dx, TRAINER[1] + dz)
        got = seen(nds, at, facing)
        print(f"({dx:+d}, {dz:+d}) {at} facing {facing}:", flush=True)
        if got:
            print("  sight at", got[0], "player", got[1], "trainer", got[2], "player facing", got[3], "range", got[4])
            print("  trainer (frame, tile, facing):", got[5], flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
