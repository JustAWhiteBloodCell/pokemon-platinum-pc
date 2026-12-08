"""Movement code 0x30, a person following the player (game-scripts.md, Movement 0x30), from the test-bed script:
`109 0 0x30; 108 0 1` after its 73 makes her follow, then the player walks. Each frame the player's and her record
are read: the tile (+0x58, +0x60), the tile being stepped to (+0x64, +0x6C) and the facing (+0x28). Checked:
- each time the player starts a step (their +0x64/+0x6C changes), she starts one on the same frame, to the tile the
  player leaves, and faces the way she steps; both reach their tiles on the same frame;
- a turn alone does not move or turn her;
- the player walks onto her tile, and she takes the player's.
About 30 s. usage: run.sh field_follow.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

FOLLOW = 0x30
# Down 3, turn right and walk 2, turn left, walk back onto her tile.
PLAN = "down:40,none:20,right:30,none:10,left:8,none:20,left:16,none:30"
FACING = {(0, -1): 0, (0, 1): 1, (-1, 0): 2, (1, 0): 3}


def main() -> int:
    n = Nds(sys.argv[1], jit=False)
    sc.patched(n, sc.words(109, 0, FOLLOW, 108, 0) + bytes([1]) + sc.words(2))
    read = lambda r: tuple(n.u32(r + o) for o in (0x58, 0x60, 0x64, 0x6C, 0x28))  # noqa: E731
    frames = []
    for part in PLAN.split(","):
        key, count = part.split(":")
        n.hold() if key == "none" else n.hold(key)
        for _ in range(int(count)):
            n.run(1)
            frames.append((read(sc.PLAYER_RECORD), read(sc.HER_RECORD)))
    n.close()
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    starts, arrivals, turned = [], [], False
    for (p0, h0), (p1, h1) in zip(frames, frames[1:]):
        if p1[2:4] != p0[2:4]:
            step = (h1[2] - h1[0], h1[3] - h1[1])
            starts.append(h1[2:4] == p0[0:2] and h1[2:4] != h0[2:4] and FACING.get(step) == h1[4])
        elif h1[2:4] != h0[2:4]:
            starts.append(False)  # she starts a step the player did not
        if p1[0:2] != p0[0:2] or h1[0:2] != h0[0:2]:
            arrivals.append((p1[0:2] != p0[0:2]) == (h1[0:2] != h0[0:2]))
        if p1[4] != p0[4] and p1[2:4] == p0[2:4] and (h1 != h0):
            turned = True
    check("each of her steps starts with the player's, to the tile left, facing it", len(starts) >= 6 and all(starts),
          starts)
    check("both reach their tiles together", arrivals and all(arrivals), arrivals)
    check("a turn alone does not move her", not turned, turned)
    last_player, last_her = frames[-1]
    check("the player took her tile and she the player's", last_her[0:2] == (5, 10) and last_player[0:2] == (4, 10),
          (last_player, last_her))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
