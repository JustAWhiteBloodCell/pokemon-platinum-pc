"""The bag's medicine and battle items used in a wild battle (docs/re/battle.md, Healing items). From grass-jit.dst a
battle begins with five of the case's item and two members; the fighter's battler, the party's copies and the foe are
written as the case says, and the item is used by touch. Printed: both battlers and both members (status, HP,
friendship, PP; every copy of the party) at the start, at the turn's first draw and after it, and the turn's draws by
their return addresses, or NO TURN. JIT off, a process a case, under a minute each.
usage: run.sh battle_items.py ROM CASE
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import evolution_battle as eb  # noqa: E402
from nds import Nds, lcg_draws  # noqa: E402

BATTLE_POCKET = 0x0227E7E0 + 0x6F8


def begin(n, medicine=(), battle=(), balls=()):
	n.load(bt.STATES / "grass-jit.dst")
	for at, items in ((bt.BAG_MEDICINE, medicine), (BATTLE_POCKET, battle), (bt.BAG_BALLS, balls)):
		if items:
			n.write(at, b"".join(struct.pack("<HH", i, 5) for i in items) + bytes(4))
	n.write(bt.PARTY + 236, n.read(bt.PARTY, 236))
	n.write(bt.PARTY - 4, bytes([2]))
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


STATUS_POCKET, BATTLE_ITEMS, FIRST_ITEM = (64, 120), (190, 120), (64, 30)
MEMBERS = ((64, 40), (190, 50))
u16 = bt.u16
S = bt.BATTLERS
W = lambda v: struct.pack("<I", v)
STAGE, ST, CO, ME, SPEED = 0x18, 0x6C, 0x70, 0x80, 0x06
LONG = {(0, bt.HP): u16(150), (0, bt.MAX_HP): u16(200), (1, bt.HP): u16(200), (1, bt.MAX_HP): u16(200)}
H = bt.HEAL_POCKET


def case(item, pocket, member=0, edits=None, party=None, times=1, move=None, foe=0, pp=None):
	return dict(item=item, pocket=pocket, member=member, edits=edits or {}, party=party or {}, times=times, move=move,
	            foe=foe, pp=pp)


CASES = {
	"antidote": case(18, STATUS_POCKET, edits={(0, ST): W(8)}, party={0: (8, 150)}),
	"antidote-bad": case(18, STATUS_POCKET, edits={(0, ST): W(0x380)}, party={0: (0x80, 150)}),
	"antidote-none": case(18, STATUS_POCKET, party={0: (0, 150)}),
	"antidote-burn": case(18, STATUS_POCKET, edits={(0, ST): W(0x10)}, party={0: (0x10, 150)}),
	"antidote-bench": case(18, STATUS_POCKET, 1, party={1: (8, 20)}),
	"burn": case(19, STATUS_POCKET, edits={(0, ST): W(0x10)}, party={0: (0x10, 150)}),
	"ice": case(20, STATUS_POCKET, edits={(0, ST): W(0x20)}, party={0: (0x20, 150)}),
	"awake": case(21, STATUS_POCKET, edits={(0, ST): W(3), (0, CO): W(0x08000000)}, party={0: (3, 150)}),
	"para": case(22, STATUS_POCKET, edits={(0, ST): W(0x40)}, party={0: (0x40, 150)}),
	"full-heal-confused": case(27, STATUS_POCKET, edits={(0, CO): W(3)}, party={0: (0, 150)}),
	"full-heal-love": case(27, STATUS_POCKET, edits={(0, CO): W(0x20000)}, party={0: (0, 150)}),
	"full-heal-all": case(27, STATUS_POCKET, edits={(0, ST): W(8), (0, CO): W(3)}, party={0: (8, 150)}),
	"full-restore": case(23, H, edits={(0, ST): W(8), (0, CO): W(3)}, party={0: (8, 150)}),
	"full-restore-poison": case(23, H, edits={(0, ST): W(8), (0, bt.HP): u16(200)}, party={0: (8, 200)}),
	"full-restore-none": case(23, H, edits={(0, bt.HP): u16(200)}, party={0: (0, 200)}),
	"revive": case(28, STATUS_POCKET, 1, party={1: (0, 0)}),
	"max-revive": case(29, STATUS_POCKET, 1, party={1: (0, 0)}),
	"revive-standing": case(28, STATUS_POCKET, 1, party={1: (0, 5)}),
	"potion-fallen": case(17, H, 1, party={1: (0, 0)}),
	"potion-poison": case(17, H, edits={(0, ST): W(8)}, party={0: (8, 150)}),
	"potion-asleep": case(17, H, edits={(0, ST): W(3)}, party={0: (3, 150)}),
	"potion-para": case(17, H, edits={(0, ST): W(0x40)}, party={0: (0x40, 150)}),
	"potion-confused": case(17, H, edits={(0, CO): W(3)}, party={0: (0, 150)}),
	"potion-foe-asleep": case(17, H, edits={(1, ST): W(3)}, party={0: (0, 150)}),
	"potion-foe-para": case(17, H, edits={(1, ST): W(0x40)}, party={0: (0, 150)}),
	"potion-foe-confused": case(17, H, edits={(1, CO): W(3)}, party={0: (0, 150)}),
	"potion-foe-poison": case(17, H, edits={(1, ST): W(8)}, party={0: (0, 150)}),
	"potion-tie": case(17, H, edits={(0, SPEED): u16(50), (1, SPEED): u16(50)}, party={0: (0, 150)}),
	"potion-stage": case(17, H, edits={(0, SPEED): u16(50), (1, SPEED): u16(50), (0, STAGE + 3): bytes([8])},
	                     party={0: (0, 150)}),
	"x-attack": case(57, BATTLE_ITEMS), "x-defend": case(58, BATTLE_ITEMS), "x-speed": case(59, BATTLE_ITEMS),
	"x-accuracy": case(60, BATTLE_ITEMS), "x-special": case(61, BATTLE_ITEMS), "x-spdef": case(62, BATTLE_ITEMS),
	"x-speed-tie": case(59, BATTLE_ITEMS, edits={(0, SPEED): u16(50), (1, SPEED): u16(50)}),
	"x-attack-top": case(57, BATTLE_ITEMS, edits={(0, STAGE + 1): bytes([12])}),
	"x-attack-11": case(57, BATTLE_ITEMS, edits={(0, STAGE + 1): bytes([11])}),
	"guard": case(55, BATTLE_ITEMS, times=2), "dire": case(56, BATTLE_ITEMS, times=2),
	"ether": case(38, H, edits={(0, 0x2C): bytes([3, 0])}, move=0, pp=(3, 0, 0, 0)),
	"elixir": case(40, H, edits={(0, 0x2C): bytes([3, 0])}, pp=(3, 0, 0, 0)),
	"max-ether": case(39, H, edits={(0, 0x2C): bytes([3, 0])}, move=0, pp=(3, 0, 0, 0)),
	"max-elixir": case(41, H, edits={(0, 0x2C): bytes([3, 0])}, pp=(3, 0, 0, 0)),
	"ether-near": case(38, H, edits={(0, 0x2C): bytes([30, 40])}, move=0, pp=(30, 40, 0, 0)),
	"ether-bench": case(38, H, 1, move=0, pp=(3, 0, 0, 0)),
	"potion-bench": case(17, H, 1, party={1: (8, 5)}),
	"powder": case(34, H, party={0: (0, 150)}),
	"root": case(35, H, party={0: (0, 150)}),
	"heal-powder": case(36, STATUS_POCKET, edits={(0, ST): W(8)}, party={0: (8, 150)}),
	"herb": case(37, STATUS_POCKET, 1, party={1: (0, 0)}), "berry": case(33, H, party={0: (0, 150)}),
	"ether-full": case(38, H, move=0),
}


def values(n, at):
	pid = n.u32(at)
	return bt.crypt(list(struct.unpack("<50H", n.read(at + 0x88, 100))), pid)


def set_member(n, base, k, status, hp):
	at = base + bt.ENTRY * k
	v = values(n, at)
	v[0], v[1], v[3] = status & 0xFFFF, status >> 16, hp
	if k == 0:
		v[4] = 200
	n.write(at + 0x88, struct.pack("<50H", *bt.crypt(v, n.u32(at))))


def set_pp(n, at, pp):
	entry = n.read(at, 0x88)
	pid, flags, check = struct.unpack_from("<IHH", entry)
	w = bt.crypt(list(struct.unpack_from("<64H", entry, 8)), check)
	b = 16 * bt.ORDERS[(pid >> 13 & 31) % 24].index("B")
	w[b + 4], w[b + 5] = pp[0] | pp[1] << 8, pp[2] | pp[3] << 8
	check = sum(w) & 0xFFFF
	n.write(at, struct.pack("<IHH", pid, flags, check) + struct.pack("<64H", *bt.crypt(w, check)))


def member(n, at):
	v = values(n, at)
	a = eb.decoded(n, at)[2]["A"]
	b = eb.decoded(n, at)[2]["B"]
	return f"st{v[0]:x} hp{v[3]}/{v[4]} fr{a[12]} pp{list(b[8:12])}"


def run(path, name):
	k = CASES[name]
	n = Nds(path, jit=False)
	med = k["pocket"] != BATTLE_ITEMS
	begin(n, (k["item"],) if med else (), () if med else (k["item"],))
	draws, choice = [], []

	def drew(a, s):
		lr = n.register("r14")
		draws.append(lr)
		if lr == 0x02260E1B:
			choice.append((n.frame, len(draws)))
	n.hook("write", bt.BATTLE_RNG, drew, size=4)
	while not choice:
		n.run(1)
	n.run(400)
	bases = sorted(set(a for a in bt.party_copies(n)))
	bases = [a for a in bases if a + bt.ENTRY in bases]
	for a in bases:
		n.write(a - 4, bytes([2]))
		for who, (st, hp) in k["party"].items():
			set_member(n, a, who, st, hp)
		if k["pp"]:
			set_pp(n, a + bt.ENTRY * k["member"], k["pp"])
	for (who, off), data in {**LONG, **k["edits"]}.items():
		n.write(S + bt.BATTLER_SIZE * who + off, data)
	n.w32(bt.BATTLE_RNG, 0x51ED2701)
	draws.clear()

	def state():
		out = []
		for i in (0, 1):
			b = n.read(S + bt.BATTLER_SIZE * i, bt.BATTLER_SIZE)
			w = lambda o: struct.unpack_from("<I", b, o)[0]
			out.append(f"b{i} hp{w(bt.HP)&0xffff} st{w(ST):x} co{w(CO):x} me{w(ME):x} "
			           f"stages{list(b[0x18:0x20])} pp{list(b[0x2C:0x30])}")
		members = {member(n, a) + " / " + member(n, a + bt.ENTRY) for a in bases}
		return " | ".join(out) + " || " + " ; ".join(sorted(members))

	def frames(count):
		for _ in range(count):
			bt.force_enemy(n, move=k["foe"])
			n.run(1)

	def touch(p):
		n.touch(*p); frames(8); n.touch(None); frames(60)
	print(f"\n== {name} item {k['item']}\n   start {state()}")
	for t in range(k["times"]):
		draws.clear()
		choice.clear()
		touch(bt.BAG_BUTTON); touch(k["pocket"]); touch(FIRST_ITEM); touch(bt.USE_BUTTON)
		if k["pocket"] != BATTLE_ITEMS:
			touch(MEMBERS[k["member"]])
			if k["move"] is not None:
				touch((64, 50))
		opened = None
		if k["member"] or k["pp"]:
			frames(500)
			touch((128, 170))
		for f in range(1500):
			frames(1)
			if opened is None and draws:
				opened = state()
				print(f"   opening after {f}: {opened}")
			if choice:
				break
		frames(300)
		drawn = " ".join(f"{d & 0xFFFFFF:x}" for d in draws)
		print(f"   {'turn' if opened else 'NO TURN'}: draws {drawn}\n   end {state()}")
	n.close()


if __name__ == "__main__":
	run(sys.argv[1], sys.argv[2])
