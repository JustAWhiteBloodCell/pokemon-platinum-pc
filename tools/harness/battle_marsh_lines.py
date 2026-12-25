"""What the Great Marsh's battle says as it ends (battle.md, The Great Marsh's battle), from battle_marsh.py's state:
the entries of bank 368 read from the last action on (0x0200B1EC, r1), with their frames from the first of them, and
the frame of the battle generator's last write. The battle is over when the menu does not come back. No key is pressed
after an action. `run`: the player runs. `flight`: bait until the wild Pokémon flees. `last`: one ball left, thrown at
a species that is hard to catch.
Prints numbers only. usage: run.sh battle_marsh_lines.py ROM [CASE...]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_marsh as marsh  # noqa: E402
from battle_force import BATTLE_RNG, BATTLER_SIZE, BATTLERS, STATES  # noqa: E402
from nds import Nds  # noqa: E402

FETCH = 0x0200B1EC   # a text entry is read from a bank: r1 its number
HARD = 115           # a species with catch rate 45 and flee rate 150
MENU = range(931, 938)   # the commands' words, read as the menu opens again
CASES = {"run": ("r", 1, 30), "flight": ("t", 20, 30), "last": ("b", 1, 1)}   # the action, how often at most, the balls
SEEDS = (0x51A0C3E7, 0x9E61D52B, 0xB3D15E8B)
PATIENCE = 1500      # frames after an action until it is over or the menu is back


def play(nds: Nds, name: str, seed: int) -> None:
    action, most, balls = CASES[name]
    nds.load(STATES / marsh.STATE)
    nds.w16(BATTLERS + BATTLER_SIZE + marsh.SPECIES, HARD)
    nds.w16(marsh.BALLS, balls)
    nds.w32(BATTLE_RNG, seed)
    read: list[tuple] = []
    drawn: list[int] = []
    over = False
    nds.hook("exec", FETCH, lambda a, n: read.append((nds.frame, nds.register("r1"))))
    nds.hook("write", BATTLE_RNG, lambda a, s: drawn.append(nds.frame), size=4)
    for used in range(1, most + 1):
        nds.run(60)
        read.clear()
        nds.touch(*marsh.BUTTONS[action])
        nds.run(4)
        nds.touch(None)
        for _ in range(PATIENCE // 10):
            nds.run(10)
            if any(entry in MENU for _, entry in read):
                nds.run(120)
                break
        else:
            over = True
        if over:
            break
    nds.hook("exec", FETCH, None)
    nds.hook("write", BATTLE_RNG, None)
    start = read[0][0] if read else 0
    print(f"{name} {seed:08x}: over {over} after {used}: lines {[(f - start, entry) for f, entry in read]}, "
          f"last draw at {drawn[-1] - start if drawn else None}", flush=True)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    for name in sys.argv[2:] or CASES:
        for seed in SEEDS:
            play(nds, name, seed)
    return 0


if __name__ == "__main__":
    sys.exit(main())
