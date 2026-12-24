"""Deep mud's encounters: the field generator's draws at each press on a tile of behaviour 0xA7 or 0xA5, from pinned seeds
(docs/re/field-movement.md, Deep mud). Lines give the frame, the draw's return address and its value.

    tools/harness/run.sh tools/harness/field_mud_draws.py ROM.nds a7|a7b|a5
"""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_snow_ice as fs  # noqa: E402
from nds import Nds  # noqa: E402

RNG, STEPS, WILD = 0x021BFB14, 0x0229F9F0, 0x02050E78
BUCKET = 656  # a draw's bucket, 0-99, is its value / 656
PLACES = {"a7": (506, 32, 79), "a7b": (506, 33, 82), "a5": (371, 538, 846)}  # beside the tile
PRESSES = ("down", "up", "down", "up", "down", "up")
HOLD, EVERY = 4, 20
# Return addresses left out: the Pokémon's personality draws, and the people's.
QUIET = {0x2074057, 0x207405D, 0x2065317, 0x206533F}


def lcg(s):
	return (s * 0x41C64E6D + 0x6073) & 0xFFFFFFFF


def seed_for(*buckets):
	"""A seed whose next draws fall in these buckets."""
	for s in range(1, 10_000_000, 7):
		t = s
		for b in buckets:
			t = lcg(t)
			if (t >> 16) // BUCKET != b:
				break
		else:
			return s
	raise SystemExit(f"no seed for {buckets}")


def main():
	n = Nds(sys.argv[1], jit=False)
	place = sys.argv[2]
	obj = fs.start(n, *PLACES[place])

	def press(k, hold, rest):
		n.hold(k)
		n.run(hold)
		n.hold()
		n.run(rest)

	if place != "a5":
		press("right", 4, 33)
	press("up", 6, 4)
	press("up", 16, 20)
	print("at", n.u32(obj + 0x58), n.u32(obj + 0x60), flush=True)
	state = Path(".harness/work") / f"mud-{place}.dst"
	n.save(state)
	log, f = [], [0]

	def drawn(_a, _s):
		at = n.register("r14")
		if at not in QUIET:
			log.append(f"{f[0]}:R{at:x}={n.u32(RNG) >> 16}")

	n.hook("write", RNG, drawn, size=4)
	n.hook("exec", WILD, lambda a, s: log.append(f"{f[0]}:WILD"))
	seeds = {"low": seed_for(0, 0, 0), "b3": seed_for(3, 0), "b20": seed_for(20, 0), "b45": seed_for(45), "b95": seed_for(95)}
	for name, s in seeds.items():
		n.load(state)
		n.w32(RNG, s)
		log.clear()
		f[0] = 0
		for k in PRESSES:
			log.append(f"[{k}]")
			n.hold(k)
			for q in range(EVERY):
				if q == HOLD:
					n.hold()
				n.run(1)
				f[0] += 1
		print("==", name, hex(s), " ".join(log), "steps", n.read(STEPS, 1)[0], flush=True)
	n.close()


main()
