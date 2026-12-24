"""Wild Pokémon on water (encounters.md, On water), from the house state of script_commands.py: as the test-bed script's
73 starts, it is rewritten to give Turtwig (150, as script_surf.py), `190 388 0 79 745 3` (Route 218, on the bank west
of the water, facing right), `192 0` (surf onto (80, 745)) and 2; that state is kept (Nds.checkpoint). Each trial
loads it, sets the step counter (0x0229F9F0) to STEPS, taps right for one step, and pins the field generator to the
trial's seed when the field's encounter check (0x021D249C) starts on the new tile. Logged per trial: the seed, the
first six draws' buckets (value / 656), whether the battle generator was seeded (a battle started) and the wild battler's species and
level. Half the seeds are picked with their first three buckets below EASY, which meet a Pokémon by the grass
rule. The record's surf table (zone 388's, read from the ROM) is printed first.
With `gate`, every seed has its first bucket at EASY[0] or above and the next two below EASY's: whether the first
check holds at that step count. With `cap`, every seed has its first bucket 5-29 and its second below 10: at STEPS 7
they meet a Pokémon only if the steps gate has ended there (encounters.md, On water), at 6 they do not.
With `slots`, at STEPS 7 (no gate): one seed for each edge of the slot weights (EDGES), its first two buckets passing and
its third the edge, the slot's draw. Checked: the wild species is the edge's slot's in the ROM's record.
About 4 min; `cap` and `slots` 20 s. usage: run.sh script_surf_encounters.py ROM [TRIALS [STEPS [gate|cap|slots]]]
"""
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE  # noqa: E402
from battle_wild import FIELD, SEED_LR, STEPS  # noqa: E402
from check_events import ZONE_SIZE, ZONE_TABLE  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds, lcg_draws, lcg_next  # noqa: E402
from script_commands import words  # noqa: E402

CHECK = 0x021D249C
ZONE, BANK = 388, (79, 745)
SURF_AT, SLOTS = 0xCC, 5
LEVEL = 0x34
EASY = (5, 30, 10)  # the first three buckets of half the seeds are below these
EDGES = {0: 0, 59: 0, 60: 1, 89: 1, 90: 2, 94: 2, 95: 3, 98: 3, 99: 4}  # the draw's bucket: the slot by 60, 30, 5, 4, 1
TAP = 3  # frames right is held: one step


def surf_table(rom: Rom) -> tuple[int, list[tuple[int, int, int]]]:
    h = rom.header
    arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
    record = struct.unpack_from("<H", arm9, ZONE_TABLE - h.arm9[2] + ZONE_SIZE * ZONE + 0x0E)[0]
    ids = {p: i for i, p in rom.names.items()}
    m = Narc(rom.file(ids["fielddata/encountdata/pl_enc_data.narc"])).member(record)
    rate = struct.unpack_from("<I", m, SURF_AT)[0]
    slots = [struct.unpack_from("<BBxxI", m, SURF_AT + 4 + 8 * i) for i in range(SLOTS)]  # max, min, species
    return rate, slots


def buckets(seed: int, n: int) -> list[int]:
    out, x = [], seed
    for _ in range(n):
        x = lcg_next(x)
        out.append((x >> 16) // 656)
    return out


def surfed(nds: Nds) -> None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patch = words(150, 387, 5, 0, 0x800D) + words(190, ZONE, 0, *BANK, 3) + words(192, 0) + words(2)

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(400)
    nds.hook("exec", sc.handler(nds, 73), None)


def trial(nds: Nds, seed: int, steps: int) -> str:
    nds.checkpoint("surf-218", surfed, sc.HOUSE, ZONE, BANK)
    nds.write(STEPS, bytes([steps]))
    before = nds.u8(STEPS)
    pinned, seeded = [], []

    def pin(addr, size):
        if not pinned:
            pinned.append(nds.frame)
            nds.w32(FIELD, seed)

    writes = []

    def wrote(addr, size):
        if pinned:
            writes.append((nds.frame, nds.register("r14"), nds.u32(FIELD)))

    nds.hook("exec", CHECK, pin)
    nds.hook("write", FIELD, wrote, size=4)
    nds.hook("write", BATTLE_RNG, lambda a, s: seeded.append(1) if nds.register("r14") == SEED_LR else None, size=4)
    start = (nds.u32(sc.PLAYER_RECORD + 0x58), nds.u32(sc.PLAYER_RECORD + 0x60))
    nds.hold("right")
    nds.run(TAP)
    nds.hold()
    for _ in range(40):
        nds.run(1)
        if pinned:
            break
    nds.run(400)
    nds.hook("exec", CHECK, None)
    nds.hook("write", FIELD, None, size=4)
    nds.hook("write", BATTLE_RNG, None, size=4)
    foe = BATTLERS + BATTLER_SIZE
    tile = (nds.u32(sc.PLAYER_RECORD + 0x58), nds.u32(sc.PLAYER_RECORD + 0x60))
    draws = lcg_draws(seed, nds.u32(FIELD), 50)
    callers = " ".join(f"{f - pinned[0]}:{lr:08x}:{v >> 16}" for f, lr, v in writes[:6]) if pinned else ""
    met = f"[{callers}] steps {before}-{nds.u8(STEPS)} tile {tile} draws {draws} "
    met += (f"wild {nds.u16(foe)} {nds.u8(foe + LEVEL)}" if seeded else "none")
    return f"{seed:08x} {' '.join(map(str, buckets(seed, 6)))} from {start} {'pinned' if pinned else 'unpinned'} {met}"


def edges(nds: Nds, steps: int, slots: list[tuple[int, int, int]], rnd: random.Random) -> int:
    failed = 0
    for edge, slot in EDGES.items():
        while True:
            seed = rnd.getrandbits(32)
            first, second, third = buckets(seed, 3)
            if first < EASY[1] and second < EASY[2] and third == edge:
                break
        line = trial(nds, seed, steps)
        ok = f"wild {slots[slot][2]} " in line
        failed += not ok
        print(f"{'ok' if ok else 'FAILED'}: bucket {edge} gives slot {slot}, species {slots[slot][2]}: {line}", flush=True)
    return failed


def main() -> int:
    trials = int(sys.argv[2]) if len(sys.argv) > 2 else 40
    steps = int(sys.argv[3]) if len(sys.argv) > 3 else 5
    gate = len(sys.argv) > 4 and sys.argv[4] == "gate"
    cap = len(sys.argv) > 4 and sys.argv[4] == "cap"
    rate, slots = surf_table(Rom(Path(sys.argv[1]).read_bytes()))
    print(f"zone {ZONE} surf rate {rate}; slots (max, min, species) {slots}", flush=True)
    rnd = random.Random(0x218)
    if len(sys.argv) > 4 and sys.argv[4] == "slots":
        nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
        return 1 if edges(nds, steps, slots, rnd) else 0
    seeds = []
    while len(seeds) < trials:
        s = rnd.getrandbits(32)
        first, rest = buckets(s, 3)[0], buckets(s, 3)[1:]
        if cap:
            if EASY[0] <= first < EASY[1] and rest[0] < EASY[2]:
                seeds.append(s)
        elif gate and EASY[0] <= first and all(b < e for b, e in zip(rest, EASY[1:])):
            seeds.append(s)
        elif not gate and (len(seeds) % 2 or all(b < e for b, e in zip(buckets(s, 3), EASY))):
            seeds.append(s)
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    for s in seeds:
        print(trial(nds, s, steps), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
