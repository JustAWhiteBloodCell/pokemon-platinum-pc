"""Fishing with the three rods: the tries, the wait, the press in time and the slots (docs/re/field-movement.md, Fishing).

    tools/harness/run.sh tools/harness/fishing_rods.py ROM.nds try NAME,ROD,SEED,RATE,PRESSES...
    tools/harness/run.sh tools/harness/fishing_rods.py ROM.nds slots ROD...
    tools/harness/run.sh tools/harness/fishing_rods.py ROM.nds bridge walked|cleared|warped|set

ROD is the item: 445 Old, 446 Good, 447 Super. A try puts the rod on Y before water in Twinleaf Town (zone 411) with
the zone's record given RATE and the field generator SEED, presses Y at frame 0 and A for 3 frames from each frame of
PRESSES (joined by +; "s" and a frame there saves a picture instead), and prints the draws (return address), the sounds
and a wild battle with their frames. "slots" gives each slot a species and levels of its own, pins the slot's draw to the
buckets beside each weight's edge, and prints the slot and level that come. "bridge" stands
on zone 354's bridge over water, facing down at it, and presses Y: walked there from the bridge's end, the same with the
player's bridge bit cleared, set down there, and the same with the bit set; it prints whether the rod's check let the
rod be used. One case a process.
"""

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "re"))

import field_snow_ice as fs  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

ZONE, X, Z, RECORD = 411, 107, 891, 176
FIELD_RNG, REGISTERED = 0x021BFB14, 0x0227E1B0 + 0xDA0
RATE = {445: 0x124, 446: 0x150, 447: 0x17C}  # the rod's part of a record (encounter-tables.md)
CHECK, WILD, PLAY = 0x0224106C, 0x02050E78, 0x02005748
SLOT_DRAW, LEVEL_DRAW, NATURE_DRAW = 0x022419F7, 0x02241B61, 0x02241B23
QUIET = {0x02074057, 0x0207405D}  # the built Pokémon's personality draws
LEVEL_ON_STACK = 7  # the word of the stack that holds the level at the nature's draw; r7 holds the species
BUCKET = 656
EDGES = {445: (0, 59, 60, 89, 90, 94, 95, 98, 99), 446: (0, 39, 40, 79, 80, 94, 95, 98, 99), 447: (0, 39, 40, 79, 80, 94, 95, 98, 99)}
FIRST, SPREAD = 129, 5  # slot k gets species FIRST + k at levels 10 k + 1 to 10 k + SPREAD
OUT = Path(".harness/work/fishing")


def lcg(s):
	return (s * 0x41C64E6D + 0x6073) & 0xFFFFFFFF


def beside_water(path, rod, change):
	"""The player beside the water with the rod on Y, and the zone's record in RAM as `change` makes it."""
	rom = Rom(Path(path).read_bytes())
	archive = {p: i for i, p in rom.names.items()}["fielddata/encountdata/pl_enc_data.narc"]
	record = Narc(rom.file(archive)).member(RECORD)
	n = Nds(path, jit=False)
	fs.start(n, ZONE, X, Z)
	at = n.read(0x02000000, 0x400000).find(record)
	if at < 0:
		raise SystemExit("the zone's record is not in RAM")
	changed = bytearray(record)
	change(changed)
	n.write(0x02000000 + at, bytes(changed))
	n.w16(REGISTERED, rod)
	return n


def attempt(path, spec):
	name, rod, seed, rate, presses = spec.split(",")
	rod = int(rod)
	n = beside_water(path, rod, lambda r: struct.pack_into("<I", r, RATE[rod], int(rate)))
	n.w32(FIELD_RNG, int(seed, 16))
	f, log = [0], []

	def drawn(_a, _s):
		if n.register("r14") not in QUIET:
			log.append(f"{f[0]}:R{n.register('r14'):x}={n.u32(FIELD_RNG) >> 16}")

	n.hook("write", FIELD_RNG, drawn, size=4)
	n.hook("exec", PLAY, lambda a, s: log.append(f"{f[0]}:S{n.register('r0'):x}"))
	n.hook("exec", WILD, lambda a, s: log.append(f"{f[0]}:WILD"))
	n.hook("exec", CHECK, lambda a, s: log.append(f"{f[0]}:check"))
	parts = presses.split("+")
	marks = [int(p) for p in parts if p.isdigit()]
	shots = [int(p[1:]) for p in parts if p[:1] == "s"]
	OUT.mkdir(parents=True, exist_ok=True)
	n.hold("y")
	for k in range(900):
		f[0] = k + 1
		if k == 2 or k - 3 in marks:
			n.hold()
		if k in marks:
			n.hold("a")
		if any(q - 3 <= k <= q for q in shots):
			n.run(1, render=1)
		else:
			n.run(1)
		if k in shots:
			n.screenshot(OUT / f"{name}-{k:04d}.png")
	print(f"\n== {name} rod {rod} seed {seed} rate {rate} presses {presses}: " + " ".join(log), flush=True)
	n.close()


def slots(path, rod):
	def spread(r):
		struct.pack_into("<I", r, RATE[rod], 100)
		for k in range(5):
			struct.pack_into("<BBHI", r, RATE[rod] + 4 + 8 * k, 10 * k + SPREAD, 10 * k + 1, 0, FIRST + k)

	n = beside_water(path, rod, spread)
	state = OUT / f"slots-{rod}.dst"
	OUT.mkdir(parents=True, exist_ok=True)
	n.save(state)
	draws, built = {}, []

	def drawn(_a, _s):
		at = n.register("r14")
		draws.setdefault(at, n.u32(FIELD_RNG) >> 16)
		if at == NATURE_DRAW and not built:
			built.append((n.register("r7") - FIRST, n.u32(n.register("r13") + 4 * LEVEL_ON_STACK)))

	n.hook("write", FIELD_RNG, drawn, size=4)
	for want in EDGES[rod]:
		seed = next(s for s in range(1, 1 << 24) if (lcg(lcg(s)) >> 16) // BUCKET == want)
		n.load(state)
		n.w32(FIELD_RNG, seed)
		draws.clear()
		built.clear()
		n.hold("y")
		n.run(3)
		n.hold()
		n.run(1)
		slot, level = built[0]
		at = 10 * slot + 1 + draws[LEVEL_DRAW] % SPREAD
		print(f"rod {rod} bucket {draws[SLOT_DRAW] // BUCKET}: slot {slot} level {level} by the rule {at}", flush=True)
	n.close()


def bridge(path, name):
	bit, end, steps = 0x10000000, (394, 724), 6  # the bit of the player's status word; the row's first tile
	walks, change = {"walked": (True, None), "cleared": (True, False), "warped": (False, None),
	                 "set": (False, True)}[name]
	n = Nds(path, jit=False)
	player = fs.start(n, 354, end[0] + (0 if walks else steps), end[1])
	n.w16(REGISTERED, 445)
	used = []
	n.hook("exec", CHECK, lambda a, s: used.append(1))
	for key, frames in ((("right",), 16 * steps), ((), 20)) * walks + ((("down",), 4), ((), 40)):
		n.hold(*key)
		n.run(frames)
	if change is not None:
		n.w32(player, n.u32(player) & ~bit | bit * change)
	tile, status = (n.u32(player + fs.TILE_X), n.u32(player + fs.TILE_Z)), n.u32(player)
	n.hold("y")
	n.run(3)
	n.hold()
	n.run(90)
	print(f"{name}: tile {tile} bridge bit {bool(status & bit)} rod used {bool(used)}", flush=True)
	n.close()


def main():
	path, what, *rest = sys.argv[1:]
	for one in rest:
		if what == "try":
			attempt(path, one)
		elif what == "bridge":
			bridge(path, one)
		else:
			slots(path, int(one))


main()
