"""How a battle starts and opens (docs/design/battle-view.md, The way in and Opening): a wild battle (command 292) and a
trainer's (command 229) are started by the test-bed script with the party of two-wild-interp.dst, and each frame's
sounds, lines, brightness and task starts are logged from the call that picks the way in (0x021DDBE8) and from the first
of the battle's own (its background's, a Pokémon's or a trainer's task). Each time below must be the one the engine uses, to a frame.

--way N starts the trainer's battle with way in N in place of its own, for its pictures; --pictures DIR (in the harness's
scratch folder) writes the top screen of every frame, 256 x 192 RGB.

usage: run.sh view_battle_opening.py ROM [--way N] [--pictures DIR]   about 2 min"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from battle_force import STATES  # noqa: E402
from nds import Nds  # noqa: E402

BLOCK0, PARTY, PARTY_SIZE = 0x0227E1B0, 0x98, 0x598
START_COMMAND, SPECIES, LEVEL, TRAINER = 73, 396, 5, 195
WILD_BATTLE, TRAINER_BATTLE = 292, 229
WAY_IN, OPENING, LINE = 0x021DDBE8, (0x02263014, 0x0225E4E8, 0x0225FA70), 0x0200B1EC
SOUNDS = (0x02005748, 0x02005728)
BRIGHTNESS, SCREEN = 0x0400006C, 256 * 192 * 3
FRAMES = {"wild": 720, "trainer": 960}

# Frames from the way in's start: the two blinks' steps, then the battle's first call.
BLINKS = {17: 5, 19: 10, 21: 16, 27: 11, 29: 6, 31: 0, 37: 5, 39: 10, 41: 16, 47: 11, 49: 6, 51: 0}
OPENS = {"wild": 150, "trainer": 163}
# Frames from the battle's first call: (what, number, its frame).
EXPECTED = {
    "wild": [("sound", 0x84F, 2), ("sound", 0x850, 45), ("line", 965, 181)],
    "trainer": [("sound", 0x84F, 0), ("sound", 0x850, 43), ("sound", 0x711, 97), ("line", 969, 100),
                ("sound", 0x712, 121), ("sound", 0x713, 129)],
}
# Frames from the line that sends a Pokémon out: the ball opens.
SENDS = {"trainer": [(972, 0x706, 48), (979, 0x706, 97)], "wild": []}


def battle(nds, party, kind, way, pictures):
    patch = sc.words(WILD_BATTLE, SPECIES, LEVEL) if kind == "wild" else sc.words(TRAINER_BATTLE, TRAINER, 0, 0)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    nds.write(BLOCK0 + PARTY, party)
    log, light, now = [], {}, [0]
    seen = lambda what, number: log.append((now[0], what, number))  # noqa: E731

    def picked(_a, _s):
        if way is not None and not any(w == "way" for _, w, _ in log):
            nds.set_register("r0", way)
        seen("way", nds.register("r0"))

    nds.hook("exec", sc.handler(nds, START_COMMAND),
             lambda _a, _s: nds.write(nds.u32(nds.register("r0") + 8) + 2, patch))
    nds.hook("exec", WAY_IN, picked)
    for address in OPENING:
        nds.hook("exec", address, lambda _a, _s: seen("opening", 0))
    nds.hook("exec", LINE, lambda _a, _s: seen("line", nds.register("r1")))
    for address in SOUNDS:
        nds.hook("exec", address, lambda _a, _s: seen("sound", nds.register("r0")))
    nds.hold("a")
    for k in range(FRAMES[kind]):
        now[0] = k
        if k == 4:
            nds.hold()
        nds.run(1, render=1 if pictures else 0)
        light[k] = nds.u16(BRIGHTNESS) & 31
        if pictures:
            (pictures / f"{kind}{k:04}.rgb").write_bytes(bytes(nds.screens()[:SCREEN]))
    return log, light


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("rom")
    parser.add_argument("--way", type=int)
    parser.add_argument("--pictures", type=Path)
    args = parser.parse_args()
    if args.pictures:
        args.pictures.mkdir(parents=True, exist_ok=True)
    nds, bad = Nds(args.rom, jit=False), 0
    nds.load(str(STATES / "two-wild-interp.dst"))
    party = bytes(nds.read(BLOCK0 + PARTY, PARTY_SIZE))

    def check(what, got, want):
        nonlocal bad
        bad += got != want
        print("ok  " if got == want else "FAIL", what, got, "" if got == want else f"predicted {want}", flush=True)

    for kind in ("wild", "trainer"):
        log, light = battle(nds, party, kind, args.way, args.pictures)
        first = lambda what, number=None, after=0: next(  # noqa: E731
            (k for k, w, n in log if w == what and k >= after and number in (None, n)), None)
        way, opening = first("way"), first("opening")
        if way is None or opening is None:
            print("FAIL", kind, "no battle", flush=True)
            return 1
        print("     ", kind, "way in", next(n for _, w, n in log if w == "way"), "at", way, flush=True)
        steps = {k - way: light[k] for k in sorted(light) if way < k <= way + 51 and light[k] != light[k - 1]}
        check(f"{kind}: the blinks", steps, BLINKS)
        if args.way is None:
            check(f"{kind}: the battle opens", opening - way, OPENS[kind])
        for what, number, frame in EXPECTED[kind]:
            at = first(what, number, opening)
            check(f"{kind}: {what} {number:#x}", at and at - opening, frame)
        for line, sound, frame in SENDS[kind]:
            said = first("line", line)
            at = said and first("sound", sound, said)
            check(f"{kind}: line {line}, its ball opens", at and at - said, frame)
    print("FAILED" if bad else "all as predicted", bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
