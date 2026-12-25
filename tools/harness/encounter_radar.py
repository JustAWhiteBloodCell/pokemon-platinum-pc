"""The Poké Radar (encounters.md, The Poké Radar), from grass-jit.dst (Route 201, Turtwig leading) and a step right onto
the grass, where the check is pinned to meet nothing. The Radar (item 431) is written as the first entry of the Items
pocket and USE is taken in the bag, as in bag_use.py. Its charge is the byte at section 25 + 0x150 of the save in RAM;
the field's own block (0xD4 bytes) is in r3 as the routine that places the patches, 0x02069474, starts.
`use`: from charge 49 and 50: the charge after, the scripts started, the field generator's draws with their callers from
the A on USE, and the block's words that changed.
`place`: the same USE from a full charge with many seeds and chains of 0, 5 and 40 written before. Checked against
`ruled`: a tile a ring (9x9, 7x7, 5x5, 3x3), one draw each; then for each patch on grass, outer first, a draw / 656
below GOES_ON carries the chain on with its kind and, in a chain, a draw for shiny, one in 8200 - 200 a link, at best
200; one that does not draws its kind, 0 below 50.
`step`: a patch and a chain written, and one step onto it with the generator pinned as the encounter check starts;
markers in the zone's record: species 1-12 in the slots, 23 and 24 the day's, 31-34 the Radar's (+ 0x7C). Printed: the
wild species, level, personality and trainer id, the draws before the battle's seed and the block's head after.
`after`: the battle's end by a win, a flight and a catch. `walk`, `reach`: when a patch no longer counts. `charging`: the
charge a step. `best`: the table of three before and after a step onto a patch. `slots`: the kinds' slots, and a repel.
`told`: USE at 49 and 50, the script, its number, and when the shakes start and the player walks.
`look`: one patch a tile right of the player in each of its three looks (the effect's argument): when the player walks,
when the tile's picture changes, the sequences that play, and with `pictures` the top screen at each change, as lines
`picture LOOK FRAME` and base64 of its zlib RGB, 256 x 192, to be kept out of the repository.
Prints numbers only but for those. usage: run.sh encounter_radar.py ROM
use|place|step|after|walk|reach|charging|best|slots|told|look [pictures]
"""
import base64
import random
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bag_use  # noqa: E402
from audio_play import playing  # noqa: E402
import encounter_date as date  # noqa: E402
import encounter_roamer as er  # noqa: E402
import encounter_swarm as swarm  # noqa: E402
import script_surf_encounters as surf  # noqa: E402
from battle_force import BATTLE_RNG, BATTLER_SIZE, BATTLERS  # noqa: E402
from battle_turns import BAG_BALLS, BAG_BUTTON, BALL_AT, BALL_POCKET, USE_BUTTON  # noqa: E402
from battle_wild import FIELD, SEED_LR  # noqa: E402
from ndsfs import Rom  # noqa: E402  (encounter_swarm puts tools/re on the path)
from nds import ROOT, Nds, lcg_next  # noqa: E402

RADAR, CHARGE, CHARGED = 431, 0x150, 50
PLACE, RING = 0x02069474, 0x020695C8
BLOCK_WORDS = 0xD4 // 4
RAM = range(0x02000000, 0x02400000)
SEED, SEEDS = 0x12345678, 48
CHAINS, BIDOOF = (0, 5, 40), 399
GOES_ON = (88, 68, 48, 28)  # percent, by ring from the outer one: the chances a patch carries the chain on
RADAR_AT, TRAINER_ID = 0x7C, 0x74  # in the zone's record; in the battler
PATCH_RIGHT = 0x0000A715  # a seed whose only patch is one tile right of the player
DRAWN_AT = 0x1C  # in a patch: where it is drawn, x, height and z in 1/65536 of a tile
BEST_CHAINS = 0xBC  # in section 25: three of a species and a length
KEY_ITEMS = bag_use.ITEMS + 0x294  # the pocket after the Items pocket's 165 entries (saves.md)
WALKS_AGAIN = 300  # frames until the player may move
GOES_ON_CAUGHT = (98, 78, 58, 38)  # after a catch
TAIL = 0xBC // 4  # the block's words after the patches
NO_FIELD = 0xFFFF  # a tile read while the bag is open
REPEL = 0x14F  # in section 25: a repel's steps left
CHILD_SCRIPT, SHAKE, ARGUMENT, ARGUMENT_8000 = 0x0203E8E0, 0x021F3154, 0x0203F098, 0x29
LOOKS, HOLD_EARLY, LAST_SHOT = 3, 60, 130  # the frame after USE the pad is held from; frames after the effect
PATCH_BOX = (134, 154, 84, 104)  # the patch's place on the top screen: x from and to, y from and to
SETTLE = 120  # frames after the placing, for the patches' own draws
PATCHES, PATCH = 0x1C // 4, 0x28 // 4  # words in the block: where the four patches start, and each one's


def onto_grass(nds: Nds) -> None:
    quiet = er.meet_seed([(60 * 656, 0x10000)])
    nds.hook("exec", surf.CHECK, lambda a, n: nds.w32(FIELD, quiet))
    nds.hold("right")
    nds.run(surf.TAP)
    nds.hold()
    nds.run(60)
    nds.hook("exec", surf.CHECK, None)


def used(run: bag_use.Run, charge: int, seed: int) -> dict:
    """USE taken with this charge, the field generator pinned as the placing starts."""
    nds = run.nds
    run.start(str(date.STATES / "grass-jit.dst"), [(RADAR, 1)])
    onto_grass(nds)
    at = er.base(nds) + CHARGE
    nds.write(at, bytes([charge]))
    run.to_use()
    got: dict = {"tile": date.tile(nds), "placed": [], "rings": 0, "draws": []}

    def place(addr, size):
        regs = [nds.register(f"r{k}") for k in range(4)]
        got["placed"].append([hex(r) for r in regs])
        got["blocks"] = {r: nds.read(r, 4 * BLOCK_WORDS) for r in regs if r in RAM}
        nds.w32(FIELD, seed)

    def ring(addr, size):
        got["rings"] += 1
        got.setdefault("ring regs", []).append([hex(nds.register(f"r{k}")) for k in range(4)])

    def drew(addr, size):
        got["draws"].append((hex(nds.register("r14")), nds.u32(FIELD) >> 16))

    nds.hook("exec", PLACE, place)
    nds.hook("exec", RING, ring)
    nds.hook("write", FIELD, drew, size=4)
    got["watch"] = run.watch("a", 200)
    nds.hook("exec", PLACE, None)
    nds.hook("exec", RING, None)
    nds.hook("write", FIELD, None, size=4)
    got["charge"] = nds.u8(at)
    for r, before in got.pop("blocks", {}).items():
        now = nds.read(r, 4 * BLOCK_WORDS)
        rows = zip(struct.unpack(f"<{BLOCK_WORDS}I", before), struct.unpack(f"<{BLOCK_WORDS}I", now))
        got[f"block {r:08x}"] = [(hex(4 * k), b, n) for k, (b, n) in enumerate(rows) if b != n]
    return got


def use(nds: Nds) -> int:
    run = bag_use.Run(nds, Path(sys.argv[3]) if len(sys.argv) > 3 else None)
    for charge in (CHARGED - 1, CHARGED):
        got = used(run, charge, SEED)
        run.shot(f"radar-{charge}")
        print(f"charge {charge}:", flush=True)
        for key, value in got.items():
            print(f"  {key}: {value}", flush=True)
    return 0


def ready(nds: Nds) -> None:
    """The Radar's menu open on USE, on the grass with a full charge."""
    run = bag_use.Run(nds, None)
    run.start(str(date.STATES / "grass-jit.dst"), [(RADAR, 1)])
    onto_grass(nds)
    nds.write(er.base(nds) + CHARGE, bytes([CHARGED]))
    run.to_use()
    nds.hook("exec", bag_use.PLAY, None)
    nds.hook("exec", bag_use.START_SCRIPT, None)


def placed(nds: Nds, seed: int, setup=lambda block: None) -> dict:
    """The block after USE with the generator pinned as the placing starts, and the draws it made."""
    nds.checkpoint("radar-ready", ready, date.STATES / "grass-jit.dst")
    got: dict = {}

    def leave(addr, size):
        if "words" not in got:
            got["words"] = struct.unpack(f"<{BLOCK_WORDS}I", nds.read(got["block"], 4 * BLOCK_WORDS))
            x, n = seed, 0
            while x != nds.u32(FIELD) and n < 64:
                x, n = lcg_next(x), n + 1
            got["draws"] = er.draws(seed, n)

    def place(addr, size):
        if "block" not in got:
            got["block"] = nds.register("r3")
            got["back"] = nds.register("r14") & ~1
            setup(got["block"])
            nds.w32(FIELD, seed)
            nds.hook("exec", got["back"], leave)

    nds.hook("exec", PLACE, place)
    nds.hold("a")
    nds.run(2)
    nds.hold()
    for _ in range(200):
        nds.run(1)
        if "words" in got:
            break
    got["later"] = []

    def drew(addr, size):
        got["later"].append(nds.u32(FIELD))  # the value the draw replaces

    nds.hook("write", FIELD, drew, size=4)
    nds.run(SETTLE)
    nds.hook("write", FIELD, None, size=4)
    got["later"] = [v >> 16 for v in (*got["later"], nds.u32(FIELD))[1:]]
    if "block" in got:
        got["words"] = struct.unpack(f"<{BLOCK_WORDS}I", nds.read(got["block"], 4 * BLOCK_WORDS))
    nds.hook("exec", PLACE, None)
    if "back" in got:
        nds.hook("exec", got["back"], None)
    return got


def ring_tile(ring: int, index: int) -> tuple[int, int]:
    """Where the ring's tile `index` lies from the player: its top row, its bottom row, then the sides by pairs."""
    side = 9 - 2 * ring
    half = side // 2
    row, at = divmod(index, side)
    if row < 2:
        return at - half, half if row else -half
    index -= 2 * side
    return half if index % 2 else -half, index // 2 - half + 1


def ruled(seed: int, chain: int, kind: int, counted: list[int], shiny_by, chances=GOES_ON, skip=4) -> list[tuple]:
    """By patch that counts: kind, goes on, shiny; from the draws after the four for the tiles."""
    left = iter(er.draws(seed, 16)[skip:])
    out = []
    for ring in counted:
        goes = next(left) // 656 < chances[ring]
        if goes:
            out.append((kind, 1, int(chain > 0 and shiny_by(next(left), max(8200 - 200 * chain, 200)))))
        else:
            out.append((int(next(left) // 656 >= 50), 0, 0))
    return out


def share(draw: int, n: int) -> bool:
    return draw // (0xFFFF // n + 1) == 0


def modulo(draw: int, n: int) -> bool:
    return draw % n == 0


def rare(tested, other) -> int:
    """A seed whose first patch, on the 3x3 ring, goes on and is shiny by one test of the draw and not by the other."""
    def fits(d: list[int]) -> bool:
        tiles = [ring_tile(k, v // (0xFFFF // (32 - 8 * k) + 1)) for k, v in enumerate(d[:4])]
        return (tiles[3] == (1, 0) and all(x < 0 for x, _ in tiles[:3]) and d[4] // 656 < GOES_ON[3]
                and tested(d[5], 200) and not other(d[5], 200))
    return next(s for s in range(1, 1 << 26) if fits(er.draws(s, 6)))


def place(nds: Nds) -> int:
    rnd, failed = random.Random(431), 0
    cases = [(rnd.getrandbits(32), CHAINS[n % len(CHAINS)]) for n in range(SEEDS)]
    cases += [(rare(share, modulo), 40), (rare(modulo, share), 40), (rare(share, modulo), 0)]
    for seed, chain in cases:
        def setup(block: int) -> None:
            if chain:
                nds.write(block, struct.pack("<6I", 1, chain, BIDOOF, 3, 1, 0))
        got = placed(nds, seed, setup)
        rows = [got["words"][PATCHES + PATCH * k:PATCHES + PATCH * (k + 1)] for k in range(4)]
        counted = [k for k in range(4) if rows[k][3]]
        x, z = date.tile(nds)
        tiles = [ring_tile(k, v // (0xFFFF // (32 - 8 * k) + 1)) for k, v in enumerate(er.draws(seed, 4))]
        want = ruled(seed, chain, 1 if chain else 0, counted, share)
        is_ = [(rows[k][2], rows[k][4], rows[k][5]) for k in counted]
        ok = is_ == want and all(rows[k][:2] == (x + tiles[k][0], z + tiles[k][1]) for k in counted)
        failed += not ok
        print(f"{'ok' if ok else 'FAILED'}: seed {seed:08x} chain {chain} rings {counted}: kind, goes on, shiny {is_} "
              f"wants {want} head {got['words'][:PATCHES]}", flush=True)
    print(f"{failed} failed", flush=True)
    return failed


def stepped(nds: Nds, record: bytes, head: tuple, patch: tuple, seed: int, before=lambda block: None) -> dict:
    """One step right onto the patch, with the head's seven words and the patch's kind, goes on and shiny written."""
    block = placed(nds, PATCH_RIGHT)["block"]
    nds.run(WALKS_AGAIN)
    at = nds.read(swarm.MAIN_RAM, swarm.RAM_SIZE).find(record) + swarm.MAIN_RAM
    for k in range(12):
        nds.w32(at + swarm.SLOTS_AT + swarm.SLOT_SIZE * k + 4, k + 1)
    for where, first, count in ((swarm.DAY_AT, 23, 2), (RADAR_AT, 31, 4)):
        for k in range(count):
            nds.w32(at + where + 4 * k, first + k)
    nds.write(BAG_BALLS, struct.pack("<4H", er.MASTER_BALL, 9, 0, 0))
    nds.write(block, struct.pack("<7I", *head))
    mine = block + 4 * (PATCHES + 3 * PATCH)
    got: dict = {"block": block, "patch": struct.unpack("<6I", nds.read(mine, 24)), "from": date.tile(nds)}
    got["met"] = False
    kind, goes, shiny = patch
    nds.w32(mine + 8, kind)
    nds.w32(mine + 16, goes)
    nds.w32(mine + 20, shiny)
    before(block)

    def pin(addr, size):
        if "pinned" not in got:
            got["pinned"] = True
            nds.w32(FIELD, seed)

    def seeded(addr, size):
        if nds.register("r14") == SEED_LR and not got["met"]:
            got["met"], got["end"] = True, nds.u32(FIELD)

    nds.hook("exec", surf.CHECK, pin)
    nds.hook("write", BATTLE_RNG, seeded, size=4)
    nds.hold("right")
    nds.run(surf.TAP)
    nds.hold()
    nds.run(400)
    nds.hook("exec", surf.CHECK, None)
    nds.hook("write", BATTLE_RNG, None, size=4)
    got["head"] = struct.unpack("<7I", nds.read(block, 28))
    if got["met"]:
        x, n = seed, 0
        while x != got["end"] and n < 400:
            x, n = lcg_next(x), n + 1
        got["count"], got["draws"] = n, [v // 656 for v in er.draws(seed, min(n, 14))]
        foe = BATTLERS + BATTLER_SIZE
        got["species"], got["level"] = nds.u16(foe), nds.u8(foe + surf.LEVEL)
        got["personality"], got["trainer"] = hex(nds.u32(foe + er.FOE_PERSONALITY)), hex(nds.u32(foe + TRAINER_ID))
    return got


def shiny_personality(d: list[int], ids: int) -> int:
    """From 15 draws: the low three bits of each half, then a bit of the low half each, its twin made to fit the ids."""
    low, high = d[0] & 7, d[1] & 7
    for bit, v in enumerate(d[2:15], 3):
        low |= (v & 1) << bit
        high |= ((v & 1) ^ (ids >> bit & 1)) << bit
    return high << 16 | low


def thrown(nds: Nds) -> None:
    """A Master Ball at the first choice; er.ended() then taps A through what follows a catch."""
    nds.run(600)
    for at in (BAG_BUTTON, BALL_POCKET, BALL_AT[er.MASTER_BALL], USE_BUTTON):
        nds.touch(*at)
        nds.run(8)
        nds.touch(None)
        nds.run(60)


def after(nds: Nds) -> int:
    """The battle on a patch won, left or ended by a catch: the patches against the four draws before the battle's seed
    and the player's tile, their kinds against the draws after the roamers' one, and the head."""
    rom = Rom(Path(sys.argv[1]).read_bytes())
    nds.load(date.STATES / "grass-jit.dst")
    record = swarm.record_of(rom, nds.u32(date.BLOCK0 + date.ZONE_AT))
    first, chain = (0, 0, 0, 0, 1, 1, 0), (1, 5, 1, 2, 1, 0, 0)
    rnd = random.Random(0x4310)
    for how, times in (("win", 3), ("run", 1), ("catch", 6)):
        for head, patch in ((first, (0, 0, 0)), (chain, (1, 1, 0)), (chain, (0, 0, 0)))[:2 if how == "catch" else 3]:
            for _ in range(times):
                got = stepped(nds, record, head, patch, rnd.getrandbits(32))
                if not got["met"]:
                    print(f"FAILED: {how} {head}: not met", flush=True)
                    continue
                nds.w16(BATTLERS + BATTLER_SIZE + er.FOE_HP, 1)
                x, z = got["from"][0] + 1, got["from"][1]
                before = lcg_back(got["end"], 4)
                tiles = [ring_tile(k, v // (0xFFFF // (32 - 8 * k) + 1)) for k, v in enumerate(er.draws(before, 4))]
                seed = rnd.getrandbits(32)
                if how == "catch":
                    thrown(nds)
                end = er.ended(nds, how, seed)
                nds.run(WALKS_AGAIN)
                words = struct.unpack(f"<{BLOCK_WORDS}I", nds.read(got["block"], 4 * BLOCK_WORDS))
                rows = [words[PATCHES + PATCH * k:PATCHES + PATCH * (k + 1)][:6] for k in range(4)]
                counted = [k for k in range(4) if rows[k][3]]
                own = lcg_next(seed)  # past the roamers' draw
                by = GOES_ON_CAUGHT if how == "catch" else GOES_ON
                want = ruled(own, words[1], words[0], counted, share, by, 0)
                fits = [(rows[k][2], rows[k][4], rows[k][5]) for k in counted] == want
                chains = struct.unpack("<6H", nds.read(er.base(nds) + BEST_CHAINS, 12))
                print(f"{how} fits {fits} rings {counted} best chains {chains} head {head} patch {patch}: "
                      f"met {got['species']} head then {got['head']} ended {'back' in end} head {words[:PATCHES]}\n  tiles wanted {[(x + a, z + b) for a, b in tiles]}\n"
                      f"  patches {rows}\n  draws {[v // 656 for v in er.draws(seed, 10)]}", flush=True)
    return 0


def walk(nds: Nds) -> int:
    """Away from one patch, step by step, each step's check pinned to meet nothing: the head and the patch then."""
    quiet = er.meet_seed([(60 * 656, 0x10000)])
    for way, count in (("left", 9), ("up", 9), ("down", 9)):
        block = placed(nds, PATCH_RIGHT)["block"]
        nds.run(WALKS_AGAIN)
        at = er.base(nds) + CHARGE
        mine = block + 4 * (PATCHES + 3 * PATCH)
        nds.hook("exec", surf.CHECK, lambda a, n: nds.w32(FIELD, quiet))
        for _ in range(count):
            nds.hold(way)
            nds.run(surf.TAP)
            nds.hold()
            nds.run(40)
            print(f"walk {way}: at {date.tile(nds)} head {struct.unpack('<7I', nds.read(block, 28))} patch "
                  f"{struct.unpack('<10I', nds.read(mine, 40))} charge {nds.u8(at)}", flush=True)
        nds.hook("exec", surf.CHECK, None)
    return 0


def reach(nds: Nds) -> int:
    """One step left with the one patch written at a distance from where the step ends: whether it still counts."""
    quiet = er.meet_seed([(60 * 656, 0x10000)])
    for axis in ("x", "z"):
        for away in (*range(-13, -4), *range(5, 14)):
            block = placed(nds, PATCH_RIGHT)["block"]
            nds.run(WALKS_AGAIN)
            nds.run(1)
            turn_left(nds, quiet)
            x, z = date.tile(nds)
            mine = block + 4 * (PATCHES + 3 * PATCH)
            to = x - 1 + away * (axis == "x"), z + away * (axis == "z")
            nds.write(mine, struct.pack("<2I", *to))
            nds.w32(mine + DRAWN_AT, to[0] << 16)
            nds.w32(mine + DRAWN_AT + 8, to[1] << 16)
            step_left(nds, quiet)
            print(f"reach {axis} {away}: at {date.tile(nds)} from {(x, z)} active {nds.u32(block + 16)} "
                  f"counts {nds.u32(mine + 12)}", flush=True)
    return 0


def step_left(nds: Nds, quiet: int) -> None:
    nds.hook("exec", surf.CHECK, lambda a, n: nds.w32(FIELD, quiet))
    nds.hold("left")
    nds.run(surf.TAP)
    nds.hold()
    nds.run(40)
    nds.hook("exec", surf.CHECK, None)


turn_left = step_left  # the first press only turns the player


def charging(nds: Nds) -> int:
    """Six steps with the Radar in the Key Items pocket, in the Items pocket or in neither: the charge after each."""
    quiet = er.meet_seed([(60 * 656, 0x10000)])
    for name, where in (("key items", KEY_ITEMS), ("items", bag_use.ITEMS), ("none", None)):
        for start in (0, 48):
            nds.load(date.STATES / "grass-jit.dst")
            nds.write(bag_use.ITEMS, bytes(8))
            nds.write(KEY_ITEMS, bytes(8))
            if where:
                nds.write(where, struct.pack("<HH", RADAR, 1))
            at = er.base(nds) + CHARGE
            nds.write(at, bytes([start]))
            seen = []
            for _ in range(6):
                step_left(nds, quiet)
                seen.append((date.tile(nds), nds.u8(at)))
            print(f"charge with it in {name} from {start}: {seen}", flush=True)
    return 0


def lcg_back(state: int, n: int) -> int:
    inverse = pow(0x41C64E6D, -1, 1 << 32)
    for _ in range(n):
        state = (state - 0x6073) * inverse & 0xFFFFFFFF
    return state


def step(nds: Nds) -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    nds.load(date.STATES / "grass-jit.dst")
    record = swarm.record_of(rom, nds.u32(date.BLOCK0 + date.ZONE_AT))
    first, chain = (0, 0, 0, 0, 1, 1, 0), (0, 5, 40, 9, 1, 0, 0)
    cases = [("no chain, kind 0", first, (0, 0, 0)), ("no chain, kind 1", first, (1, 0, 0)),
             ("no chain, goes on", first, (0, 1, 0)), ("a chain, goes on", chain, (0, 1, 0)),
             ("a chain, does not", chain, (0, 0, 0)), ("a chain, shiny", chain, (0, 1, 1))]
    rnd = random.Random(0x431)
    for what, head, patch in cases:
        for seed in (rnd.getrandbits(32), rnd.getrandbits(32)):
            print(f"{what} {seed:08x}: {stepped(nds, record, head, patch, seed)}", flush=True)
    return 0


def best(nds: Nds) -> int:
    """The three best chains and the words after the patches, before and after a step onto a patch."""
    rom = Rom(Path(sys.argv[1]).read_bytes())
    nds.load(date.STATES / "grass-jit.dst")
    record = swarm.record_of(rom, nds.u32(date.BLOCK0 + date.ZONE_AT))
    first, chain = (0, 0, 0, 0, 1, 1, 0), (0, 5, 40, 9, 1, 0, 0)
    for head, patch in ((first, (0, 0, 0)), (chain, (0, 1, 0))):
        for table in ((0, 0, 0, 0, 0, 0), (25, 5, 26, 3, 0, 0), (25, 5, 26, 3, 27, 3), (25, 9, 26, 8, 27, 7),
                      (25, 5, 26, 5, 27, 5), (25, 5, 26, 6, 27, 4)):
            tails = []

            def write(block):
                nds.write(er.base(nds) + BEST_CHAINS, struct.pack("<6H", *table))
                tails.append(struct.unpack("<6I", nds.read(block + 4 * TAIL, 24)))

            got = stepped(nds, record, head, patch, SEED, write)
            tails.append(struct.unpack("<6I", nds.read(got["block"] + 4 * TAIL, 24)))
            now = struct.unpack("<6H", nds.read(er.base(nds) + BEST_CHAINS, 12))
            print(f"chain {head[1]} table {table}: met {got.get('species')} now {now} tail {tails}", flush=True)
    return 0


def slots(nds: Nds) -> int:
    """A patch of each kind in slots 4, 5, 10 and 11, then a repel that works with a lead at a higher level."""
    rom = Rom(Path(sys.argv[1]).read_bytes())
    nds.load(date.STATES / "grass-jit.dst")
    record = swarm.record_of(rom, nds.u32(date.BLOCK0 + date.ZONE_AT))
    bad = 0
    for kind in (0, 1):
        for k, (slot, percent) in enumerate(((4, 62), (5, 72), (10, 98), (11, 99))):
            seed = er.meet_seed([(0, 0x10000), (percent * 656, min(0x10000, (percent + 1) * 656))])
            got = stepped(nds, record, (0, 0, 0, 0, 1, 1, 0), (kind, 0, 0), seed)
            want = 31 + k if kind else slot + 1
            bad += got.get("species") != want
            print(f"kind {kind} slot {slot}: met {got.get('species')}, expected {want}", flush=True)
    repelled = stepped(nds, record, (0, 0, 0, 0, 1, 1, 0), (0, 0, 0), SEED,
                       lambda block: nds.write(er.base(nds) + REPEL, bytes([100])))
    left = nds.u8(er.base(nds) + REPEL)
    bad += not repelled["met"]
    print(f"a repel works, {left} steps left: met {repelled['met']} at level {repelled.get('level')}", flush=True)
    print("FAILED" if bad else "passed", flush=True)
    return bad


def told(nds: Nds) -> int:
    """USE at a charge of 49 and of 50: the child script with its number, and the frames each effect starts at and the
    player walks at, held to the left."""
    for charge in (49, CHARGED):
        nds.checkpoint("radar-ready", ready, date.STATES / "grass-jit.dst")
        nds.write(er.base(nds) + CHARGE, bytes([charge]))
        now, seen = [0], []

        def note(what):
            def hook(addr, size):
                seen.append((now[0], what, [hex(nds.register(f"r{k}")) for k in range(4)]))
            return hook

        nds.hook("exec", CHILD_SCRIPT, note("script"))
        nds.hook("exec", SHAKE, note("shake"))
        variable = []

        def argument(addr, size):
            """The routine that gives a script task's argument: 0x29 is the script's variable 0x8000."""
            if nds.register("r1") == ARGUMENT_8000:
                back = nds.register("r14") & ~1
                nds.hook("exec", back, lambda a, n: variable.append(nds.register("r0")))

        nds.hook("exec", ARGUMENT, argument)
        nds.hold("a")
        nds.run(2)
        nds.hold()
        start = None  # known once the field is back
        for now[0] in range(2, 700):
            if now[0] == 60 and charge == CHARGED:
                nds.hold("left")
            nds.run(1)
            tile = date.tile(nds)
            if NO_FIELD in tile or tile == start:
                continue
            if start is None:
                start = tile
                seen.append((now[0], "the field is back", tile))
            else:
                seen.append((now[0], "walked", tile))
                break
        nds.hold()
        for at in (CHILD_SCRIPT, SHAKE, ARGUMENT):
            nds.hook("exec", at, None)
        held = [nds.u16(v) for v in variable[:1] if v in RAM]
        print(f"charge {charge}: 0x8000 holds {held}", *seen, sep="\n  ", flush=True)
    return 0


def look(nds: Nds) -> int:
    """Each look on the tile right of the player: when he walks, held to the left from before the effect and from its
    start; the sequences that play; and when the tile's picture changes, with nothing held. That run holds left only at
    LAST_SHOT, so its walk less LAST_SHOT is a free step's time, and the others' walks less that the release."""
    quiet = er.meet_seed([(60 * 656, 0x10000)])
    for k in range(LOOKS):
        for held in (HOLD_EARLY, 0, None):
            nds.checkpoint("radar-ready", ready, date.STATES / "grass-jit.dst")
            started, songs, now = [], [], [0]

            def pin(addr, size):
                nds.w32(FIELD, PATCH_RIGHT)

            def shake(addr, size):
                started.append(now[0])
                nds.set_register("r3", k)

            nds.hook("exec", PLACE, pin)
            nds.hook("exec", SHAKE, shake)
            nds.hook("exec", surf.CHECK, lambda a, n: nds.w32(FIELD, quiet))
            nds.hold("a")
            nds.run(2)
            nds.hold()
            tile, walked, shown, seen = date.tile(nds), None, [], {}
            for now[0] in range(2, 500):
                if held is not None and now[0] == (held or (started[0] + 1 if started else 0)):
                    nds.hold("left")
                if held is None and started and now[0] == started[0] + LAST_SHOT + 1:
                    nds.hold("left")
                nds.run(1, render=1 if held is None else 0)
                since = now[0] - started[0] if started else None
                on = {n for n, _ in playing(nds)}
                if not songs or songs[-1][1] != on:
                    songs.append((since if started else now[0] - 1000, on))
                if since is not None and held is None and since < LAST_SHOT:
                    rgb = nds.screens()[:256 * 192 * 3]
                    left, right, top, bottom = PATCH_BOX
                    box = b"".join(rgb[(y * 256 + left) * 3:(y * 256 + right) * 3] for y in range(top, bottom))
                    picture = seen.setdefault(box, len(seen))
                    if not shown or shown[-1][1] != picture:
                        shown.append((since, picture))
                        if "pictures" in sys.argv:
                            print("picture", k, since, base64.b64encode(zlib.compress(rgb, 9)).decode(), flush=True)
                if date.tile(nds) not in (tile, (NO_FIELD, NO_FIELD)) and started:
                    walked = (since, date.tile(nds))
                    break
            nds.hold()
            for at in (PLACE, SHAKE, surf.CHECK):
                nds.hook("exec", at, None)
            print(f"look {k} held {held}: effects at {started}, walked {walked}, pictures {shown}, music {songs}",
                  flush=True)
    return 0


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    parts = {"use": use, "place": place, "step": step, "after": after, "walk": walk, "reach": reach,
             "charging": charging, "best": best, "slots": slots, "told": told, "look": look}
    return 1 if parts[sys.argv[2]](nds) else 0


if __name__ == "__main__":
    sys.exit(main())
