"""The daily swarm on grass (encounters.md, Swarms), from encounter_date.py's grass state: Turtwig leading, one
step left of the grass that grass-jit.dst stands on. The zone's encounter record is found in RAM by its ROM bytes, and
markers are written in it: species 1-12 in the twelve grass slots, 21 and 22 in the two swarm species (+ 0x64, + 0x68).
The day pair, which slots 2 and 3 take at noon, gets 23 and 24. Entry 5 of the swarm table (overlay 6, 0x02249090) is
made the zone.
Each trial writes the day's word (block 0 + 0x7F28 and its twin + 0x7F24) and 539's mark (+ 0x8072), sets the step
counter past the first-steps gate and takes one step right with the field generator pinned as the encounter check
starts, to a seed whose first two buckets pass and whose third is the slot's. Checked: the wild species and that its
level is the slot's own.
- the mark on and the word 5 or 27 (27 mod 22 is 5): slot 0 gives 21, slot 1 gives 22; slots 2, 3, 4 and 11 do not change;
- the mark off with the word 5, and the mark on with the word 6 (another zone): slots 0 and 1 keep their own.
Prints numbers only. About 1 min. usage: run.sh encounter_swarm.py ROM
"""
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import encounter_date as date  # noqa: E402
import script_commands as sc  # noqa: E402
import script_surf_encounters as surf  # noqa: E402
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE, STATES, tile  # noqa: E402
from battle_wild import FIELD, SEED_LR, STEPS  # noqa: E402
from check_events import ZONE_SIZE, ZONE_TABLE  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

WORD, TWIN, MARK, TABLE, ENTRY, ZONES = 0x7F28, 0x7F24, 0x8072, 0x02249090, 5, 22
SLOTS_AT, SLOT_SIZE, SWARM_AT, DAY_AT = 0x04, 8, 0x64, 0x6C  # in the record; a slot is a level, then a species
MAIN_RAM, RAM_SIZE = 0x02000000, 0x400000
PASS = 5  # the first two buckets are below this
FIRST = {0: 0, 1: 20, 2: 40, 3: 50, 4: 60, 11: 99}  # a bucket of each slot
OWN = {0: 1, 1: 2, 2: 23, 3: 24, 4: 5, 11: 12}  # the marker each gives at noon with no swarm
SWARM = {**OWN, 0: 21, 1: 22}


def record_of(rom: Rom, zone: int) -> bytes:
    h = rom.header
    arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
    member = struct.unpack_from("<H", arm9, ZONE_TABLE - h.arm9[2] + ZONE_SIZE * zone + 0x0E)[0]
    ids = {p: i for i, p in rom.names.items()}
    return bytes(Narc(rom.file(ids["fielddata/encountdata/pl_enc_data.narc"])).member(member))


def seed_for(bucket: int, rnd: random.Random) -> int:
    while True:
        seed = rnd.getrandbits(32)
        a, b, c = surf.buckets(seed, 3)
        if a < PASS and b < PASS and c == bucket:
            return seed


def trial(nds: Nds, grass, record: bytes, mark: int, word: int, slot: int, seed: int) -> dict:
    date.reach(nds, "grass", grass)
    ram = nds.read(MAIN_RAM, RAM_SIZE)
    at = ram.find(record)
    got = {"copies": ram.count(record), "species": 0, "level": 0, "met": False}
    if at < 0:
        return got
    at += MAIN_RAM
    for i in range(12):
        nds.w32(at + SLOTS_AT + SLOT_SIZE * i + 4, i + 1)
    for i, species in enumerate((21, 22)):
        nds.w32(at + SWARM_AT + 4 * i, species)
    for i, species in enumerate((23, 24)):
        nds.w32(at + DAY_AT + 4 * i, species)
    nds.w32(TABLE + 4 * ENTRY, grass[0])
    for where in (WORD, TWIN):
        nds.w32(date.BLOCK0 + where, word)
    nds.write(date.BLOCK0 + MARK, bytes([mark]))
    nds.write(STEPS, bytes([date.PAST_GATE]))
    pinned = []

    def pin(addr, size):
        if not pinned:
            pinned.append(1)
            nds.w32(FIELD, seed)

    def seeded(addr, size):
        got["met"] |= nds.register("r14") == SEED_LR

    nds.hook("exec", surf.CHECK, pin)
    nds.hook("write", BATTLE_RNG, seeded, size=4)
    nds.hold("right")
    nds.run(surf.TAP)
    nds.hold()
    nds.run(400)
    nds.hook("exec", surf.CHECK, None)
    nds.hook("write", BATTLE_RNG, None, size=4)
    foe = BATTLERS + BATTLER_SIZE
    got["species"], got["level"] = nds.u16(foe), nds.u8(foe + surf.LEVEL)
    got["own level"] = struct.unpack_from("<I", record, SLOTS_AT + SLOT_SIZE * slot)[0]
    return got


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(STATES / "grass-jit.dst")
    grass = (nds.u32(date.BLOCK0 + date.ZONE_AT), *tile(nds))
    record = record_of(rom, grass[0])
    print(f"zone {grass[0]} record of {len(record)} bytes, grass rate {struct.unpack_from('<I', record)[0]}", flush=True)
    cases = [(1, ENTRY, SWARM, FIRST), (1, ENTRY + ZONES, SWARM, (0, 1)), (0, ENTRY, OWN, (0, 1)),
             (1, ENTRY + 1, OWN, (0, 1))]
    rnd, failed = random.Random(0x539), 0
    for mark, word, want, slots in cases:
        for slot in slots:
            got = trial(nds, grass, record, mark, word, slot, seed_for(FIRST[slot], rnd))
            ok = got["met"] and got["species"] == want[slot] and got["level"] == got["own level"]
            failed += not ok
            print(f"{'ok' if ok else 'FAILED'}: mark {mark} word {word} slot {slot} wants {want[slot]}: {got}", flush=True)
    print(f"{failed} failed", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
