#!/usr/bin/env python3
"""Pictures of the records screens of commands 437, 712 and 473 (game-scripts.md; O138, O140, O142), for drawing them
in play. From the house state of script_commands.py, the test-bed script after 73 is rewritten to the command and a
cry, as script_records_screen.py, script_frontier_record.py and script_tower_record.py do. After OPEN frames, and
after each key of a case's list (one every GAP frames, held HOLD), both screens are written to OUT/NAME-K.png (not for
the repository). About 20 s a case. usage: run.sh records_shots.py ROM OUT [NAME ...]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORDS, FRONTIER, TOWER = 437, 712, 473
OPEN, GAP, HOLD = 90, 40, 3
# name: (the command and its operands, the keys pressed after it opens)
CASES = {
    "records0": ((RECORDS, 0), ["down", "down", "down", "down", "down", "down", "a", "b"]),
    "records0a": ((RECORDS, 0), ["a", "down", "a"]),
    "records1": ((RECORDS, 1), ["a", "b", "down", "a"]),
    "records2": ((RECORDS, 2), ["a", "b", "down", "a"]),
    **{f"frontier{a}-{b}": ((FRONTIER, a, b, 1), []) for a in range(4) for b in range(1, 6)},
    "tower0-0": ((TOWER, 0, 0), []),
    "tower0-1": ((TOWER, 0, 1), []),
    "tower1-0": ((TOWER, 1, 0), ["down", "down"]),
}


def shoot(nds: Nds, out: Path, name: str, command: tuple, keys: list[str]) -> None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, opened, frame = [], [], [0]

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(*command) + words(76, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command[0]): lambda a, n: opened.append(frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    shots = {OPEN + GAP * i: i for i in range(len(keys) + 1)}
    presses = {OPEN + GAP * i + GAP // 2: k for i, k in enumerate(keys)}
    last = OPEN + GAP * len(keys)
    for f in range(2000):
        frame[0] = f
        if f == 4:
            nds.hold()
        r = f - opened[0] if opened else -1
        if r in presses:
            nds.hold(presses[r])
        elif r - HOLD in presses:
            nds.hold()
        nds.run(1, render=1 if r in shots or r + 1 in shots else 0)
        if r in shots:
            nds.screenshot(out / f"{name}-{shots[r]}.png", "both")
        if r >= last:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    print(name, "opened" if opened else "never opened", flush=True)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    for name in sys.argv[3:] or list(CASES):
        shoot(nds, out, name, *CASES[name])
    return 0


if __name__ == "__main__":
    sys.exit(main())
