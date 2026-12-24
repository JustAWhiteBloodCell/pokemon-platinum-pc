"""The Distortion World's floating floors (distortion-world.md, Floating floors), from the test-bed script: a 190 warp
to 579, which loads overlay 9, then one to the zone. Checked: the field generator's draws as each zone is put up, one a
floor of it and of the zone below; in 582, the word of hidden groups at first, and frame by frame as the player steps
up onto (15, 1, 23) and back down onto (15, 1, 24); and a floor's height over the bobbing's cycle.
With --shots DIR, pictures of the screen go there: never into the repository.
About 2 min. usage: run.sh tools/harness/distortion_floors.py ROM [--shots DIR]
"""
import collections
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

WARP, WAIT, END, RESULT = 190, 3, 2, 0x8004
RNG, AREAS, ZONE = 0x0201D2E8, 0x0224B748, 0x0227F430
HIDDEN = 0x16B8      # in the overlay's work: the groups hidden, a bit each
STORY = 0x4055
UP, DOWN = 0, 1
FIRST = (579, 74, 68, 3)
DRAWS = {579: 14 + 9, 582: 11, 573: 18 + 21}
CHANGES = [(86, "shown", 1), (182, "shown", 2), (278, "shown", 3), (46, "hidden", 3), (142, "hidden", 2),
           (238, "hidden", 1)]
BETWEEN_STEPS = [286, 358]
CYCLE, SHOWN_FLOORS = 64, 5
BOB = [0, -1, -2, -4, -5, -5.5, -5.75, -6]
FAILED = []


def check(name, ok, detail=""):
    print(f"{'ok  ' if ok else 'FAIL'} {name}{': ' + str(detail) if detail != '' else ''}", flush=True)
    if not ok:
        FAILED.append(name)


def enter(nds, zone, x, z, facing, story):
    """Into the zone by its own warp: the draws by zone, and what each draw's registers point to."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, draws, held = [], collections.Counter(), []

    def on73(_a, _n):
        if not done:
            done.append(1)
            nds.write(sc.variable(STORY), story.to_bytes(2, "little"))
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      words(WARP, FIRST[0], 0, *FIRST[1:], WAIT, 60, RESULT, WARP, zone, 0, x, z, facing, WAIT, 60,
                            RESULT, END))

    def on_draw(_a, _n):
        draws[nds.u32(ZONE)] += 1
        held.append([nds.register(f"r{k}") for k in range(8)])

    hook = sc.handler(nds, 73)
    nds.hook("exec", hook, on73)
    nds.hook("exec", RNG, on_draw)
    nds.press("a")
    nds.run(900)
    nds.hook("exec", hook, None)
    nds.hook("exec", RNG, None)
    return draws, held


def tile(nds):
    return nds.u32(sc.PLAYER_RECORD + 0x64), nds.u32(sc.PLAYER_RECORD + 0x6C)


def walks(nds, word, frames):
    """Up, down, then up again, each key held until its step: each change of the hidden word, in frames after the press
    of the last step, and the frames of the steps' presses. A press counts from the frame before the tile changes."""
    keys, at, last, changes, presses = ["up", "down", "up"], tile(nds), nds.u32(word), [], []
    for f in range(frames):
        nds.hold(*keys[:1])
        nds.run(1)
        now = nds.u32(word)
        if tile(nds) != at:
            at = tile(nds)
            keys = keys[1:]
            presses.append(f - 1)
        if now != last:
            changes.append((f - presses[-1], "shown" if last & ~now else "hidden", (last ^ now).bit_length() - 1))
            last = now
    nds.hold()
    return changes, presses


def shot(nds, name):
    if "--shots" in sys.argv:
        nds.run(2, render=1)
        nds.screenshot(str(Path(sys.argv[sys.argv.index("--shots") + 1]) / f"{name}.png"))


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    draws, _ = enter(nds, 573, 40, 53, DOWN, 1)
    check("573: a draw a floor, its own and 574's", draws[573] == DRAWS[573] and draws[579] == DRAWS[579], dict(draws))
    shot(nds, "floors573")
    draws, held = enter(nds, 582, 15, 25, UP, 13)
    check("582: a draw a floor", draws[582] == DRAWS[582], dict(draws))

    works = []
    nds.hook("exec", AREAS, lambda a, n: works.append(nds.register("r0")))
    nds.hold("up")
    nds.run(4)
    nds.hold()
    nds.run(30)
    nds.hook("exec", AREAS, None)
    word = works[0] + HIDDEN
    check("582: every group but 0 is hidden at first", nds.u32(word) & 0x1FFFFFF == 0x1FFFFFE, hex(nds.u32(word)))

    # The floors: of the registers at a draw, the pointers whose +0xC moves by the bobbing's heights.
    held = sorted({r for regs in held[-DRAWS[582]:] for r in regs if 0x02200000 <= r < 0x02400000})
    seen = {c: [] for c in held}
    for _ in range(CYCLE + 1):
        nds.run(1)
        for c in held:
            v = nds.u32(c + 0xC)
            seen[c].append((v - (1 << 32) if v >> 31 else v) / 4096)
    floors = [v for v in seen.values() if set(v) == set(BOB)]
    check("582: the floors move over the eight heights, and are back after 64 frames",
          len(floors) >= SHOWN_FLOORS and all(v[0] == v[-1] for v in floors), len(floors))
    shot(nds, "floors582_hidden")
    changes, tiles = walks(nds, word, 660)
    check("582: the groups shown and hidden, in frames after each press", changes == CHANGES, changes)
    # From one step to the next: the first falls on either frame of the game's two-frame beat.
    between = [b - a for a, b in zip(tiles, tiles[1:])]
    check("582: the player is free to step again", between == BETWEEN_STEPS, between)
    nds.close()
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
