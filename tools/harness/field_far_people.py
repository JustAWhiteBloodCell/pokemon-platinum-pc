"""People far from the player (field-movement.md, People who move by themselves, Far people): the game holds the four
map blocks of 32 x 32 tiles around the player, two each way, and a person placed on another has no ground (status
0x1000). Two walks over a block's middle in zone 45 and back: who has ground, who draws, and where people step. The
rule: blocks (v - 16) // 32 and the next, each way, by the player's tile; a person without ground draws nothing after
the first wait and does not step; one who had ground keeps it, and never steps onto a block not held. About 3 min.
usage: run.sh field_far_people.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from field_people import FIRST, MOST, SIZE  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
import script_warp as sw  # noqa: E402

CODE, GOAL, Y, PLACE = 0x14, (0x64, 0x6C), 0x74, (0x70, 0x78)
IN_USE, NO_GROUND, ONE = 0x1, 0x1000, 0x10000
DRAWS = (0x0206530C, 0x02065330)  # a wait's and a way's draw, the person in r5
DOWN, SETTLE, STAY = 1, 60, 900
BLOCK, HALF = 32, 16
# Zone, the tile entered, the key there and the frames it is held, the key back.
WALKS = ((45, (296, 788), "up", 100, "down"), (45, (267, 747), "right", 100, "left"))


def held(player: tuple[int, int], tile: tuple[int, int]) -> bool:
    return all(t // BLOCK - (p - HALF) // BLOCK in (0, 1) for p, t in zip(player, tile))


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sw.sc.HOUSE))
    bad = 0

    def tile(k: int) -> tuple[int, int]:
        return tuple(nds.u32(FIRST + SIZE * k + g) for g in GOAL)

    for zone, (x, z), key, frames, back in WALKS:
        sw.warped(nds, zone, x, z, DOWN)
        people = [k for k in range(1, MOST) if nds.u32(FIRST + SIZE * k) & IN_USE]
        far = {k: bool(nds.u32(FIRST + SIZE * k) & NO_GROUND) for k in people}
        wrong = [(k, tile(k)) for k in people if far[k] == held(tile(0), tile(k))]
        bad += bool(wrong)
        print("FAIL" if wrong else "ok  ", f"zone {zone}, placed with the player on {tile(0)}:", sum(far.values()),
              "of", len(people), "have no ground", wrong)
        draws: list[int] = []
        hooked = lambda _a, _n, draws=draws: draws.append((nds.register("r5") - FIRST) // SIZE)  # noqa: E731
        for at in DRAWS:
            nds.hook("exec", at, hooked)
        for what, hold, n in (("placed", None, SETTLE), (key, key, frames), ("there", None, STAY),
                              (back, back, frames + 40), ("back", None, STAY)):
            nds.hold(*([hold] if hold else []))
            drawn = {True: 0, False: 0}
            off = {k: [0, 0] for k in people}  # draws and steps of people whose block is not held
            goals = {k: tile(k) for k in people}
            for _ in range(n):
                before = dict(far)
                draws.clear()
                nds.run(1)
                player = tile(0)
                for k in draws:
                    drawn[before.get(k, False)] += 1
                    if k in off and not held(player, goals[k]):
                        off[k][0] += 1
                for k in people:
                    now, goal = bool(nds.u32(FIRST + SIZE * k) & NO_GROUND), tile(k)
                    if now != far[k]:
                        place = [nds.u32(FIRST + p) / ONE for p in PLACE]
                        print(f"     person {k} on {goal}", "loses ground" if now else "has ground", "player on", player,
                              "at", place, "held" if held(player, goal) else "not held")
                        far[k] = now
                    if goal != goals[k]:
                        if not held(player, goal):
                            off[k][1] += 1
                        goals[k] = goal
            stepped = sum(s for _, s in off.values())
            wrong = drawn[True] > 0 or stepped > 0 or any(far[k] and held(tile(0), goals[k]) for k in people)
            bad += wrong
            print("FAIL" if wrong else "ok  ", f"{what}: player on {tile(0)}; draws by people without ground",
                  drawn[True], "with", drawn[False], "of them off the held blocks", sum(d for d, _ in off.values()),
                  "steps onto others", stepped, flush=True)
        for at in DRAWS:
            nds.hook("exec", at, None)
    print("ENDED,", bad, "wrong")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
