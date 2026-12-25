"""The experience of a won battle with an Exp. Share or a Lucky Egg in the party (docs/re/battle.md, Items that change
the experience). From evolution_battle.py's bed: the party's members get the case's items and stand well below their next
level, the foe has 1 HP and the case's level, and member 0 wins alone, but for the members the battle's record says were
out. In a double battle members 0 and 1 are out and both foes fall. Read before the battle and after it: each member's experience, level and effort values. Checked against `share`,
the rule as the explainer read it. Interpreter, a process a case, about 20 s.
usage: run.sh battle_exp_items.py ROM [CASE ...]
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
from battle_doubles import ATTACK, ITEM, MAGNEMITE_BOX, MOVES, PP, SPEED, STATE3  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

EXP_SHARE, LUCKY_EGG = 216, 231
TURTWIG, LEVEL = 387, 30
YIELD, EFFORT = 0x09, 0x0A              # in a species' record
OWNER, EXPERIENCE, EFFORTS = 4, 8, 16   # in the entry's section A
EGG_FLAG, IVS = 4, 0x10                 # the entry's flag; the word in section B whose bit 30 says egg
STRONG = 200            # attack and speed in a double battle: a hit ends each foe
FRAMES = 3000            # longer than any case; a trainer's battle always takes them all


class Member(NamedTuple):
	item: int = 0
	dead: bool = False
	egg: bool = False
	traded: bool = False
	level: int = LEVEL


class Case(NamedTuple):
	members: tuple
	foe: int = 5        # the foe's level
	trainer: bool = False
	double: bool = False   # a trainer's: members 0 and 1 against two foes


NONE, SHARE, EGG = Member(), Member(EXP_SHARE), Member(LUCKY_EGG)
CASES = {
	"none": Case((NONE, NONE)),
	"bench": Case((NONE, SHARE)),
	"own": Case((SHARE, NONE)),
	"both": Case((SHARE, SHARE)),
	"two": Case((NONE, SHARE, SHARE), foe=5),
	"three": Case((SHARE, SHARE, SHARE), foe=4),
	"dead": Case((NONE, SHARE._replace(dead=True))),
	"top": Case((NONE, SHARE._replace(level=100))),
	"unhatched": Case((NONE, SHARE._replace(egg=True))),
	"egg": Case((EGG, NONE)),
	"egg-bench": Case((NONE, EGG)),
	"egg-and-share": Case((EGG, SHARE)),
	"egg-traded": Case((EGG._replace(traded=True), SHARE._replace(traded=True)), foe=3),
	"trainer": Case((NONE, SHARE), trainer=True),
	"trainer-egg": Case((EGG, SHARE), trainer=True),
	"trainer-three": Case((SHARE, SHARE, EGG), foe=4, trainer=True),
	"double": Case((NONE, NONE, NONE), trainer=True, double=True),
	"double-bench": Case((NONE, NONE, SHARE), trainer=True, double=True),
	"double-out": Case((NONE, SHARE, NONE), trainer=True, double=True),
	"double-both": Case((NONE, SHARE, SHARE), foe=4, trainer=True, double=True),
	"double-egg": Case((NONE, EGG, SHARE), foe=6, trainer=True, double=True),
	"double-egg-bench": Case((NONE, NONE, EGG), trainer=True, double=True),
	"double-top": Case((NONE, SHARE._replace(level=100), SHARE), trainer=True, double=True),
}


def share(c: Case, base: int) -> list:
	"""Each member's experience for one foe by the rule; member 0 was out, and in a double battle member 1."""
	able = [not m.dead for m in c.members]
	holders = sum(a and m.item == EXP_SHARE for a, m in zip(able, c.members))
	outside, out = 2 if c.double else 1, []
	fighting = sum(able[:outside])
	for k, m in enumerate(c.members):
		won = 0
		if able[k] and m.level < 100:
			half = base // 2 if holders else base
			won += max(half // fighting, 1) if k < outside else 0
			won += max(half // holders, 1) if m.item == EXP_SHARE else 0
			for more in (m.item == LUCKY_EGG, c.trainer, m.traded):
				won = won * 3 // 2 if more else won
		out.append(won)
	return out


def records(rom: Rom, path: str) -> Narc:
	return Narc(rom.file({p: i for i, p in rom.names.items()}[path]))


def state(n: Nds, count: int) -> list:
	for _ in range(eb.SETTLE):   # a frame can end while the game has an entry open
		if all(eb.whole(n, eb.PARTY + eb.ENTRY * k) for k in range(count)):
			break
		n.run(1)
	out = []
	for k in range(count):
		_, _, s, v = eb.decoded(n, eb.PARTY + eb.ENTRY * k)
		out.append((struct.unpack_from("<I", s["A"], EXPERIENCE)[0], v[4], tuple(s["A"][EFFORTS:EFFORTS + 6])))
	return out


def prepare(n: Nds, rom: Rom, at: int, m: Member, hp: tuple) -> None:
	eb.member(n, at, eb.Case(TURTWIG, m.level, TURTWIG, item=m.item, moves=(33, 110, 45, 75)), rom, TURTWIG, (0, hp[1]) if m.dead else hp)
	pid, flags, s, v = eb.decoded(n, at)
	table = records(rom, "poketool/personal/pl_growtbl.narc").member(
		records(rom, "poketool/personal/pl_personal.narc").member(TURTWIG)[0x13])
	struct.pack_into("<I", s["A"], EXPERIENCE, struct.unpack_from("<I", table, 4 * m.level)[0])
	v[4] = m.level
	if m.traded:
		s["A"][OWNER] ^= 1
	if m.egg:
		flags |= EGG_FLAG
		struct.pack_into("<I", s["B"], IVS, struct.unpack_from("<I", s["B"], IVS)[0] | 1 << 30)
	eb.encode(n, at, pid, flags, s, v)


def run(path: str, label: str) -> bool:
	c, rom = CASES[label], Rom(Path(path).read_bytes())
	n = Nds(path, rtc=(2026, 1, 1, 12, 5, 0), jit=False)
	n.load(bt.STATES / (STATE3 if c.double else bt.TRAINER if c.trainer else bt.TWO))
	hp = (n.u16(bt.BATTLERS + bt.HP), n.u16(bt.BATTLERS + bt.MAX_HP))
	for at in bt.party_copies(n):
		if n.u32(at - 4) > 6:
			continue
		first = n.read(at, eb.ENTRY)
		for k, m in enumerate(c.members):
			n.write(at + eb.ENTRY * k, first)
			prepare(n, rom, at + eb.ENTRY * k, m, hp)
		n.write(at - 4, bytes([len(c.members)]))
	sides = 2 if c.double else 1
	for m, at in zip(c.members[:sides], (bt.BATTLERS, bt.BATTLERS + 2 * bt.BATTLER_SIZE)):
		n.write(at, bt.u16(TURTWIG))
		n.write(at + bt.LEVEL, bytes([m.level]))
		n.write(at + MOVES, struct.pack("<4H", 33, 110, 45, 75))
		n.write(at + PP, bytes([35] * 4))
		n.write(at + ITEM, bt.u16(m.item))
		if c.double:
			n.write(at + ATTACK, bt.u16(STRONG))
			n.write(at + SPEED, bt.u16(STRONG))
	foes, bases, yields = [], [], [0] * 6
	for k in range(sides):
		foe = bt.BATTLERS + (2 * k + 1) * bt.BATTLER_SIZE
		n.write(foe + bt.HP, bt.u16(1))
		n.write(foe + bt.LEVEL, bytes([c.foe]))
		foes.append(n.u16(foe))
		record = records(rom, "poketool/personal/pl_personal.narc").member(foes[-1])
		effort = struct.unpack_from("<H", record, EFFORT)[0]
		yields = [y + (effort >> 2 * i & 3) for i, y in enumerate(yields)]
		bases.append(record[YIELD] * c.foe // 7)
	before, yields = state(n, len(c.members)), tuple(yields)
	draws = []
	n.hook("write", eb.FIELD_RNG, lambda a, _s: draws.append(n.register("r14")), size=4)
	for f in range(FRAMES):
		n.hold(*(("a",) if f % 20 < 6 else ()))
		if c.double and f % 60 in (50, 54):   # the target menu's cursor rests on a fallen foe, where A does nothing
			n.touch(*(MAGNEMITE_BOX if f % 60 == 50 and n.u16(bt.BATTLERS + 3 * bt.BATTLER_SIZE + bt.HP) == 0 else (None,)))
		n.run(1)
		if eb.BACK_LR in draws[-8:]:
			break
	n.hold()
	n.run(120)
	after = state(n, len(c.members))
	got = [b[0] - a[0] for a, b in zip(before, after)]
	efforts = [tuple(y - x for x, y in zip(a[2], b[2])) for a, b in zip(before, after)]
	want = [sum(won) for won in zip(*(share(c, base) for base in bases))]
	ok = got == want and efforts == [yields if w else (0,) * 6 for w in want] and (c.trainer or f + 1 < FRAMES)
	print(f"== {label} {'ok' if ok else 'DIFFERS'} after {f} frames: foe {foes} level {c.foe} base {bases}; gained {got}, by the rule {want}; "
	      f"effort {efforts} of {yields}; levels {[a[1] for a in after]}", flush=True)
	n.close()
	return ok


def main() -> int:
	rom, names = sys.argv[1], sys.argv[2:]
	if len(names) == 1:
		return 0 if run(rom, names[0]) else 1
	bad = [name for name in names or CASES   # one emulator a process
	       if subprocess.run([sys.executable, __file__, rom, name], check=False).returncode != 0]
	print("battle_exp_items:", f"differ: {bad}" if bad else "all ok")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
