"""Pickup and Honey Gather after a won battle (docs/re/battle.md, Items found after a battle). From evolution_battle.py's
bed: the party's members get the case's abilities, levels and items, the foe has 1 HP and member 0 wins. As the routine
starts the battle's generator is set so that the first draws are the case's; read then: how far the generator went, and
after the battle each member's held item. The tables are read from the ROM's overlay 16 in RAM. Interpreter, a process a
case, about 20 s.
usage: run.sh battle_pickup.py ROM [CASE ...]
"""
import struct
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(1, str(Path(__file__).resolve().parents[1] / "re"))
import battle_turns as bt  # noqa: E402
import evolution_battle as eb  # noqa: E402
from battle_force import BATTLE_RNG  # noqa: E402
from battle_doubles import ITEM, MOVES, PP  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

FIND = 0x022476F8                        # the routine (the explainer named it)
CHANCES, COMMON, RARE = 0x0226EAA8, 0x0226E66C, 0x0226E590
HONEY_CHANCES = 0x0226EAB4
PICKUP, HONEY_GATHER, OVERGROW = 0x35, 0x76, 0x41
HONEY, POTION, TURTWIG = 94, 17, 387
MULTIPLIER, INCREMENT = 0x41C64E6D, 0x6073
EGG_FLAG, EXPERIENCE, IVS = 4, 8, 0x10   # the entry's flag; in section A; in section B, bit 30 says egg
FRAMES = 3000


class Member(NamedTuple):
	ability: int = OVERGROW
	level: int = 30
	item: int = 0
	egg: bool = False
	dead: bool = False


class Case(NamedTuple):
	members: tuple
	draws: tuple        # what the first draws are, each (modulus, value)
	trainer: bool = False


NONE, FINDS, GATHERS = Member(), Member(PICKUP), Member(HONEY_GATHER)
HIT = (10, 0)
CASES = {
	"miss": Case((NONE, FINDS), ((10, 1),)),
	**{f"column-{d}": Case((NONE, FINDS), (HIT, (100, d))) for d in (0, 29, 30, 60, 93, 94, 97, 98, 99)},
	**{f"level-{v}": Case((NONE, FINDS._replace(level=v)), (HIT, (100, 0))) for v in (2, 10, 11, 91, 100)},
	**{f"rare-{v}": Case((NONE, FINDS._replace(level=v)), (HIT, (100, 99))) for v in (11, 100)},
	"fighter": Case((FINDS, NONE), (HIT, (100, 0))),
	"holds": Case((NONE, FINDS._replace(item=POTION)), (HIT, (100, 0))),
	"egg": Case((NONE, FINDS._replace(egg=True)), (HIT, (100, 0))),
	"dead": Case((NONE, FINDS._replace(dead=True)), (HIT, (100, 0))),
	"trainer": Case((NONE, FINDS), (HIT, (100, 0)), trainer=True),
	"honey": Case((NONE, GATHERS._replace(level=10)), ((100, 4),)),
	"honey-miss": Case((NONE, GATHERS._replace(level=10)), ((100, 5),)),
	"honey-11": Case((NONE, GATHERS._replace(level=11)), ((100, 9),)),
	"honey-100": Case((NONE, GATHERS._replace(level=100)), ((100, 49),)),
	"two": Case((NONE, GATHERS._replace(level=10), FINDS), ((100, 4), HIT, (100, 0))),
}


def drawn(state: int) -> tuple:
	state = (state * MULTIPLIER + INCREMENT) & 0xFFFFFFFF
	return state, state >> 16


def seed(draws: tuple) -> int:
	"""The first state from which the draws come out as the case says."""
	for start in range(1 << 32):
		s = start
		for modulus, value in draws:
			s, d = drawn(s)
			if d % modulus != value:
				break
		else:
			return start
	raise ValueError(draws)


def expected(n: Nds, c: Case, state: int) -> tuple:
	"""Each member's item by the rule, and the draws made."""
	items, count = [], 0
	for m in c.members:
		item, row = m.item, (m.level - 1) // 10
		if not (m.egg or m.item) and m.ability == PICKUP:
			state, d = drawn(state)
			count += 1
			if d % 10 == 0:
				state, d = drawn(state)
				count += 1
				d %= 100
				column = next((k for k, over in enumerate(n.read(CHANCES, 9)) if d < over), None)
				item = n.u16(RARE + 2 * (row + 99 - d)) if column is None else n.u16(COMMON + 2 * (row + column))
		elif not (m.egg or m.item) and m.ability == HONEY_GATHER:
			state, d = drawn(state)
			count += 1
			item = HONEY if d % 100 < n.u8(HONEY_CHANCES + row) else 0
		items.append(item)
	return items, count


def steps(a: int, b: int, most: int = 20) -> int | None:
	for k in range(most):
		if a == b:
			return k
		a, _ = drawn(a)
	return None


def prepare(n: Nds, rom: Rom, at: int, m: Member, hp: tuple) -> None:
	eb.member(n, at, eb.Case(TURTWIG, m.level, TURTWIG, item=m.item, moves=(33, 110, 45, 75)), rom, TURTWIG,
	          (0, hp[1]) if m.dead else hp)
	pid, flags, s, v = eb.decoded(n, at)
	ids = {path: i for i, path in rom.names.items()}
	growth = Narc(rom.file(ids["poketool/personal/pl_personal.narc"])).member(TURTWIG)[0x13]
	table = Narc(rom.file(ids["poketool/personal/pl_growtbl.narc"])).member(growth)
	struct.pack_into("<I", s["A"], EXPERIENCE, struct.unpack_from("<I", table, 4 * m.level)[0])
	v[4] = m.level
	s["A"][13] = m.ability
	if m.egg:
		flags |= EGG_FLAG
		struct.pack_into("<I", s["B"], IVS, struct.unpack_from("<I", s["B"], IVS)[0] | 1 << 30)
	eb.encode(n, at, pid, flags, s, v)


def run(path: str, label: str) -> bool:
	c, rom = CASES[label], Rom(Path(path).read_bytes())
	n = Nds(path, rtc=(2026, 1, 1, 12, 5, 0), jit=False)
	n.load(bt.STATES / (bt.TRAINER if c.trainer else bt.TWO))
	hp = (n.u16(bt.BATTLERS + bt.HP), n.u16(bt.BATTLERS + bt.MAX_HP))
	for at in bt.party_copies(n):
		if n.u32(at - 4) > 6:
			continue
		first = n.read(at, eb.ENTRY)
		for k, m in enumerate(c.members):
			n.write(at + eb.ENTRY * k, first)
			prepare(n, rom, at + eb.ENTRY * k, m, hp)
		n.write(at - 4, bytes([len(c.members)]))
	n.write(bt.BATTLERS, bt.u16(TURTWIG))
	n.write(bt.BATTLERS + bt.LEVEL, bytes([c.members[0].level]))
	n.write(bt.BATTLERS + MOVES, struct.pack("<4H", 33, 110, 45, 75))
	n.write(bt.BATTLERS + PP, bytes([35] * 4))
	n.write(bt.BATTLERS + ITEM, bt.u16(c.members[0].item))
	n.write(bt.BATTLERS + bt.BATTLER_SIZE + bt.HP, bt.u16(1))
	start, want, found, back, over = seed(c.draws), [], [], [], []

	def finds(_a, _s):
		if found:
			return
		n.write(BATTLE_RNG, struct.pack("<I", start))
		want.extend(expected(n, c, start))
		found.append(n.register("r14") & ~1)
		n.hook("exec", found[0], done)

	def done(_a, _s):
		if not over:
			over.append(steps(start, n.u32(BATTLE_RNG)))
	n.hook("exec", FIND, finds)
	n.hook("write", eb.FIELD_RNG, lambda a, _s: back.append(n.register("r14")), size=4)
	for f in range(FRAMES):
		n.hold(*(("a",) if f % 20 < 6 else ()))
		n.run(1)
		if eb.BACK_LR in back[-8:]:
			break
	n.hold()
	n.run(120)
	for _ in range(eb.SETTLE):   # a frame can end while the game has an entry open
		if all(eb.whole(n, eb.PARTY + eb.ENTRY * k) for k in range(len(c.members))):
			break
		n.run(1)
	got = [struct.unpack_from("<H", eb.decoded(n, eb.PARTY + eb.ENTRY * k)[2]["A"], 2)[0] for k in range(len(c.members))]
	ok = bool(want) and got == want[0] and over == [want[1]]
	print(f"== {label} {'ok' if ok else 'DIFFERS'} after {f} frames: items {got}, draws {over}; by the rule {want}", flush=True)
	n.close()
	return ok


def main() -> int:
	rom, names = sys.argv[1], sys.argv[2:]
	if len(names) == 1:
		return 0 if run(rom, names[0]) else 1
	bad = [name for name in names or CASES   # one emulator a process
	       if subprocess.run([sys.executable, __file__, rom, name], check=False).returncode != 0]
	print("battle_pickup:", f"differ: {bad}" if bad else "all ok")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
