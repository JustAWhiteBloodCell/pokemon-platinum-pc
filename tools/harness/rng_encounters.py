#!/usr/bin/env python3
"""Reproduce the wild-encounter findings of docs/re/encounters.md from .harness/states/grass-jit.dst.

	rng_encounters.py edges ROM [--rate R] [--steps N]   edge of each encounter check (interpreter)
	rng_encounters.py steps ROM PATTERN [--write A=V@K]   which checks each step calls (interpreter)
	rng_encounters.py slots ROM                           slot for each 1/100 bucket of the slot draw (interpreter)
	rng_encounters.py dist ROM OUT [--part P/N]           pinned battles: predicted against observed (JIT)
	rng_encounters.py stats OUT...                        agreement and a chi-square test of slot weights

Prints ids, counts and values only. Run through tools/harness/run.sh."""
import argparse
import collections
import math
import pathlib
import random
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from nds import ROOT, Nds, lcg_draws, lcg_next  # noqa: E402

STATE = ROOT / ".harness" / "states" / "grass-jit.dst"
TILE_X, TILE_Y = 0x021C5CE6, 0x021C5CEE
RECORD = 0x022A1580            # encounter record 140 as loaded in RAM in this state
WILD = 0x022C5814              # the wild battler: species u16 at +0, level u8 at +0x34
STEPS = 0x0229F9F0             # steps counted toward the first-steps gate, stops at 5
# Return addresses of the encounter code's draws, in order: first-steps gate, rate check, second rate check, slot.
GATE, RATE1, RATE2, SLOT = 0x022417ED, 0x02241849, 0x022418E5, 0x0224190B
SITES = [GATE, RATE1, RATE2, SLOT]
SLOT_ENDS = [20, 40, 50, 60, 70, 80, 85, 90, 94, 98, 99, 100]
DAY = {396: 2, 399: 3}         # at 12:00 record 140's day species replace slots 2 and 3
QUIET = 0x12345678             # a seed whose step draws three times before the encounter code and starts no battle


def predict(seed, gate=True):
	"""The slot a battle would use if the next draw is the encounter code's first, else None."""
	d = [lcg_next(seed, k) >> 16 for k in range(1, 5)]
	if gate:
		if d[0] // 656 >= 5:
			return None
		d = d[1:]
	if d[0] // 656 >= 30 or d[1] // 656 >= 30:
		return None
	return next(i for i, end in enumerate(SLOT_ENDS) if d[2] // 656 < end)


class Run:
	def __init__(self, rom, jit):
		self.n = Nds(rom, jit=jit)

	def tile(self):
		return self.n.u16(TILE_X), self.n.u16(TILE_Y)

	def start(self, markers=True):
		self.n.load(STATE)
		if markers:   # species id 1 + slot into each grass slot, so the battler's species names its slot
			for i in range(12):
				self.n.w32(RECORD + 8 + 8 * i, 1 + i)

	def step(self, key="right"):
		t = self.tile()
		self.n.hold(key)
		for _ in range(40):
			self.n.run(1)
			if self.tile() != t:
				break
		self.n.hold()
		self.n.run(16)

	def battle_slot(self):
		self.n.run(300)
		if self.tile() != (0, 0):
			return None
		species = self.n.u16(WILD)
		return DAY.get(species, species - 1)

	def hooked_step(self, force, seen):
		def at(site):
			def fn(addr, size):
				seen.append((site, self.n.register("r0")))
				if site in force:
					self.n.set_register("r0", force[site])
			return fn
		for s in SITES:
			self.n.hook("exec", s & ~1, at(s))
		self.n.pin_rng(QUIET)
		self.step()
		for s in SITES:
			self.n.hook("exec", s & ~1, None)


def edges(a):
	r = Run(a.rom, jit=False)
	for site in SITES[:3]:
		def passes(v):
			force = {s: 0 for s in SITES[:SITES.index(site)]}
			force[site] = v
			seen = []
			r.start(markers=False)
			if a.rate is not None:
				r.n.w32(RECORD, a.rate)
			for _ in range(a.steps):
				r.step()
			r.hooked_step(force, seen)
			return SITES[SITES.index(site) + 1] in [s for s, _ in seen]
		lo, hi = 0, 65536
		if not passes(lo):
			print(f"site {site:08X}: fails at 0")
			continue
		while hi - lo > 1:
			mid = (lo + hi) // 2
			lo, hi = (mid, hi) if passes(mid) else (lo, mid)
		print(f"site {site:08X}: passes below {hi} ({hi / 656:.2f} x 656)", flush=True)


def steps(a):
	r = Run(a.rom, jit=False)
	r.start(markers=False)
	writes = [(int(w.split("=")[0], 16), int(w.split("=")[1].split("@")[0]), int(w.split("@")[1])) for w in a.write]
	seen = []
	for s in SITES:
		r.n.hook("exec", s & ~1, lambda addr, size, s=s: seen.append((s, r.n.register("r0"))))
	keys = {"R": "right", "L": "left", "U": "up", "D": "down"}
	for k, c in enumerate(a.pattern, 1):
		for addr, value, at in writes:
			if at == k:
				r.n.write(addr, bytes([value]))
		seen.clear()
		counter = r.n.u8(STEPS)
		r.n.pin_rng(QUIET)
		t = r.tile()
		r.step(keys[c])
		print(f"step {k} {t}->{r.tile()} counter before {counter}: " + ", ".join(f"{s:08X}={v}" for s, v in seen), flush=True)


def slots(a):
	r = Run(a.rom, jit=False)
	values = [656 * b + 328 for b in range(100)] + [656 * e - d for e in SLOT_ENDS[:-1] for d in (1, 0)] + [65535]
	bad = 0
	for v in values:
		r.start()
		r.step()
		r.hooked_step({GATE: 0, RATE1: 0, RATE2: 0, SLOT: v}, [])
		got = r.battle_slot()
		want = next(i for i, end in enumerate(SLOT_ENDS) if v // 656 < end)
		bad += got != want
	print(f"{len(values)} slot draws, {bad} differ from floor(v / 656) in the table {SLOT_ENDS}")


def dist(a):
	part, parts = map(int, a.part.split("/"))
	rnd = random.Random(3)
	trials = []
	while len(trials) < a.battles:
		s = rnd.getrandbits(32)
		if predict(s) is not None:
			trials.append(("battle", s))
	rnd = random.Random(4)
	trials += [("control", rnd.getrandbits(32)) for _ in range(a.control)]
	r = Run(a.rom, jit=True)
	with open(a.out, "a") as out:
		for kind, s in trials[part::parts]:
			r.start()
			r.step()
			r.n.pin_rng(QUIET)
			r.n.hold("right")
			for _ in range(30):
				r.n.run(1)
				if lcg_draws(QUIET, r.n.rng(), 10) == 3:
					break
			r.n.pin_rng(s)
			x = r.tile()[0]
			for _ in range(40):
				r.n.run(1)
				if r.tile()[0] != x:
					break
			r.n.hold()
			r.n.run(16)
			out.write(f"{kind} {s:08X} predicted={predict(s)} observed={r.battle_slot()}\n")
			out.flush()


def chi2_sf(x, df):
	s, t, total, k = df / 2, 1 / (df / 2), 1 / (df / 2), 1
	while t > 1e-15 * total:
		t *= (x / 2) / (s + k)
		total += t
		k += 1
	return 1 - total * math.exp(-x / 2 + s * math.log(x / 2) - math.lgamma(s))


def stats(a):
	rows = [line.split() for f in a.files for line in open(f)]
	for kind in ("battle", "control"):
		rs = [r for r in rows if r[0] == kind]
		print(f"{kind}: {len(rs)} trials, {sum(r[2][10:] == r[3][9:] for r in rs)} as predicted, "
		      f"{sum(r[3] != 'observed=None' for r in rs)} battles")
	got = collections.Counter(int(r[3][9:]) for r in rows if r[0] == "battle" and r[3] != "observed=None")
	n, lo, expect = sum(got.values()), 0, []
	for end in SLOT_ENDS:
		hi = min(end * 656, 65536)
		expect.append(n * (hi - lo) / 65536)
		lo = hi
	obs = [got[i] for i in range(12)]
	o, e = obs[:10] + [obs[10] + obs[11]], expect[:10] + [expect[10] + expect[11]]   # slots 10 and 11 together: 5+ expected
	x = sum((oi - ei) ** 2 / ei for oi, ei in zip(o, e))
	print("observed", obs)
	print("expected", [round(v, 1) for v in expect])
	print(f"chi-square {x:.2f}, df {len(o) - 1}, p {chi2_sf(x, len(o) - 1):.3f} (fails below 0.01)")


def main():
	p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	sub = p.add_subparsers(dest="cmd", required=True)
	e = sub.add_parser("edges"); e.add_argument("rom"); e.add_argument("--rate", type=int); e.add_argument("--steps", type=int, default=1)
	s = sub.add_parser("steps"); s.add_argument("rom"); s.add_argument("pattern"); s.add_argument("--write", action="append", default=[])
	sl = sub.add_parser("slots"); sl.add_argument("rom")
	d = sub.add_parser("dist"); d.add_argument("rom"); d.add_argument("out"); d.add_argument("--part", default="0/1")
	d.add_argument("--battles", type=int, default=400); d.add_argument("--control", type=int, default=200)
	st = sub.add_parser("stats"); st.add_argument("files", nargs="+")
	a = p.parse_args()
	{"edges": edges, "steps": steps, "slots": slots, "dist": dist, "stats": stats}[a.cmd](a)


if __name__ == "__main__":
	sys.exit(main())
