"""The balls' factors in a wild battle (docs/re/battle.md, Catching). From grass-jit.dst a battle begins with 50 of the
case's ball; the foe is written as Onix (catch rate 45) with the case's level, types and HP of 200, and the ball is
thrown. Printed a throw: the shake threshold (r7 at the shake's call) and the factors, in tenths, that give it by the
catch value's rule. The clock is the emulated DS's. JIT off, a process a case, about a minute each.
usage: run.sh battle_balls.py ROM CASE
"""
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
from nds import Nds, lcg_draws  # noqa: E402

SHAKE, BLOCK, CAUGHT = 0x0224A938, bt.PARTY - 0xA0, 0x132C
u16, S, Z = bt.u16, bt.BATTLERS, bt.BATTLER_SIZE
ONIX, RATE = 95, 45


def b_of(a):
	return min(1048560 // math.isqrt(math.isqrt(16711680 // max(a, 1))), 0xFFFF)


def tenths(b, hp, top):
	return [t for t in range(1, 101) if b_of(RATE * t // 10 * (3 * top - 2 * hp) // (3 * top)) == b]


def case(ball, hour=12, level=50, types=(5, 4), terrain=None, caught=False, hp=1, throws=1, species=ONIX):
	return locals()


ROCK, WATER, BUG, FLY = 5, 11, 6, 2
CASES = {
	"poke": case(4),
	"great": case(3),
	"safari": case(5),
	"net-other": case(6),
	"net-water": case(6, types=(WATER, 4)),
	"net-bug": case(6, types=(5, BUG)),
	"net-both": case(6, types=(WATER, BUG)),
	**{f"dive-{t}": case(7, terrain=t) for t in (2, 5, 7, 24)},
	**{f"nest-{lv}": case(8, level=lv) for lv in (1, 5, 11, 20, 29, 30, 31, 39, 40, 60)},
	"repeat-new": case(9),
	"repeat-caught": case(9, caught=True),
	"timer": case(10, hp=200, throws=9),
	"luxury": case(11),
	"premier": case(12),
	**{f"dusk-{h}": case(13, hour=h) for h in (3, 4, 9, 10, 12, 16, 17, 19, 20, 23)},
	"dusk-cave": case(13, terrain=5),
	"dusk-cave4": case(13, terrain=4),
	**{f"net2-{h}": case(6, types=(WATER, 4), hp=h) for h in (200, 100, 150)},
	**{f"dive2-{h}": case(7, terrain=7, hp=h) for h in (200, 100, 150)},
	**{f"rep2-{h}": case(9, caught=True, hp=h) for h in (200, 100, 150)},
	**{f"dusk2-{h}": case(13, hour=22, hp=h) for h in (200, 100, 150)},
	**{f"nest2-{lv}-{h}": case(8, level=lv, hp=h) for lv in (1, 5, 11, 20, 27, 28) for h in (200, 100)},
	"quick2": case(15, hp=100),
	"quick3": case(15, hp=150),
	"timer2": case(10, hp=200, throws=34),
	"heal": case(14), "quick": case(15, hp=200, throws=8), "cherish": case(16),
}


def run(path, name):
	k = CASES[name]
	n = Nds(path, rtc=(2026, 1, 1, k["hour"], 5, 0), jit=False)
	n.load(bt.STATES / "grass-jit.dst")
	n.write(bt.BAG_BALLS, struct.pack("<HHHH", k["ball"], 50, 0, 0))
	if k["caught"]:
		at = BLOCK + CAUGHT + (k["species"] - 1) // 8
		n.write(BLOCK + CAUGHT, b"\xff" * 0x3E)
		n.write(BLOCK + CAUGHT + 0x40, b"\xff" * 0x3E)
	n.write(0x0229F9F0, bytes([5]))
	n.pin_rng(0x12345678)
	n.hold("right")
	for _ in range(30):
		n.run(1)
		if lcg_draws(0x12345678, n.u32(0x021BFB14), 10) == 3:
			break
	n.pin_rng(0xD7210DFF)
	n.run(60)
	n.hold()
	choice, shakes = [], []
	chosen = lambda a, s: choice.append(n.frame) if n.register("r14") == 0x02260E1B else None
	n.hook("write", bt.BATTLE_RNG, chosen, size=4)
	n.hook("exec", SHAKE, lambda a, s: shakes.append(n.register("r7")))
	while not choice:
		n.run(1)
	n.run(400)
	out = []
	for t in range(k["throws"]):
		e = {(1, 0): u16(k["species"]), (1, bt.LEVEL): bytes([k["level"]]),
		     (1, bt.TYPES): bytes(k["types"]), (1, bt.HP): u16(k["hp"]), (1, bt.MAX_HP): u16(200),
		     (0, bt.HP): u16(200), (0, bt.MAX_HP): u16(200)}
		for (who, off), data in e.items():
			n.write(S + Z * who + off, data)
		if k["terrain"] is not None:
			n.w32(bt.TERRAIN, k["terrain"])
		choice.clear()
		shakes.clear()
		terrain = n.u32(bt.TERRAIN)
		for p in (bt.BAG_BUTTON, bt.BALL_POCKET, (64, 30), bt.USE_BUTTON):
			n.touch(*p)
			n.run(8)
			n.touch(None)
			n.run(60)
		for _ in range(1500):
			n.run(1)
			if choice:
				break
		n.run(300)
		if not shakes:
			out.append("no shake draw")
			break
		ts = tenths(shakes[0], k["hp"], 200)
		out.append(f"b {shakes[0]:x} tenths {ts[0]}-{ts[-1]}" if ts else f"b {shakes[0]:x} ?")
		if not choice:
			out.append("caught")
			break
	print(f"\n== {name} ball {k['ball']} terrain {terrain}: {'; '.join(out)}", flush=True)
	n.close()


run(sys.argv[1], sys.argv[2])
