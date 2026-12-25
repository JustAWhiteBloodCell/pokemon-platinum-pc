"""The experience of a won battle with an Exp. Share or a Lucky Egg in the party (docs/re/battle.md, Items that change
the experience). From evolution_battle.py's bed: the party's members get the case's items and stand well below their next
level, the foe has 1 HP and the case's level, and member 0 wins alone, but for the members the battle's record says were
out. Read before the battle and after it: each member's experience, level and effort values. Checked against `share`,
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
from battle_doubles import ITEM, MOVES, PP  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

EXP_SHARE, LUCKY_EGG = 216, 231
TURTWIG, LEVEL = 387, 30
YIELD, EFFORT = 0x09, 0x0A              # in a species' record
OWNER, EXPERIENCE, EFFORTS = 4, 8, 16   # in the entry's section A
EGG_FLAG, IVS = 4, 0x10                 # the entry's flag; the word in section B whose bit 30 says egg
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
}


def share(c: Case, base: int) -> list:
	"""Each member's experience by the rule; member 0 alone was out."""
	able = [not m.dead for m in c.members]
	holders = sum(a and m.item == EXP_SHARE for a, m in zip(able, c.members))
	out = []
	for k, m in enumerate(c.members):
		won = 0
		if able[k] and m.level < 100:
			half = base // 2 if holders else base
			won += max(half, 1) if k == 0 else 0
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
	foe = bt.BATTLERS + bt.BATTLER_SIZE
	n.write(bt.BATTLERS, bt.u16(TURTWIG))
	n.write(bt.BATTLERS + bt.LEVEL, bytes([c.members[0].level]))
	n.write(bt.BATTLERS + MOVES, struct.pack("<4H", 33, 110, 45, 75))
	n.write(bt.BATTLERS + PP, bytes([35] * 4))
	n.write(bt.BATTLERS + ITEM, bt.u16(c.members[0].item))
	n.write(foe + bt.HP, bt.u16(1))
	n.write(foe + bt.LEVEL, bytes([c.foe]))
	species = n.u16(foe)
	record = records(rom, "poketool/personal/pl_personal.narc").member(species)
	effort = struct.unpack_from("<H", record, EFFORT)[0]
	yields = tuple(effort >> 2 * k & 3 for k in range(6))
	base, before = record[YIELD] * c.foe // 7, state(n, len(c.members))
	draws = []
	n.hook("write", eb.FIELD_RNG, lambda a, _s: draws.append(n.register("r14")), size=4)
	for f in range(FRAMES):
		n.hold(*(("a",) if f % 20 < 6 else ()))
		n.run(1)
		if eb.BACK_LR in draws[-8:]:
			break
	n.hold()
	n.run(120)
	after = state(n, len(c.members))
	got = [b[0] - a[0] for a, b in zip(before, after)]
	efforts = [tuple(y - x for x, y in zip(a[2], b[2])) for a, b in zip(before, after)]
	want = share(c, base)
	ok = got == want and efforts == [yields if w else (0,) * 6 for w in want] and (c.trainer or f + 1 < FRAMES)
	print(f"== {label} {'ok' if ok else 'DIFFERS'} after {f} frames: foe {species} level {c.foe} base {base}; gained {got}, by the rule {want}; "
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
