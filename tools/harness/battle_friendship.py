"""The friendship a battle takes or gives outside a level-up (battle.md, Friendship). From two-wild-interp.dst (made by
`battle_turns.py state ROM`): party entry 0's friendship (section A +0x0C) is set in every copy of the entry, the
player's battler at 1 HP, and A is held until either side falls; 600 frames later every copy's friendship is printed.
Cases: `lose-V` faints the player's Pokémon at friendship V against the wild one at its own level, `above-V` with the
wild one 30 levels higher, `near-V` 29 higher, `win-V` gives the player's battler full HP and the wild one 1, so
the wild one falls. `leader-T-V` starts trainer T's battle with command 229 from the same state's field (as
battle_doubles.py does), both members at friendship V, and prints, 600 frames in, the friendship of every valid copy of
entry 0 (found by its personality: a changed copy has other bytes) and the routine's calls; `leader-T-V-lux` puts
member 0 in a Luxury Ball, `leader-T-V-eggP` gives it egg place P (the battle's place is 1). Each case runs in its own
process, about 10 s.
usage: run.sh battle_friendship.py ROM [CASE ...]
"""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
from nds import Nds  # noqa: E402

FRIENDSHIP_AT = 0x0C   # section A (saves.md, Party entry)
BALL_AT, EGG_PLACE_AT = 0x1B, 0x16   # section D
LUXURY_BALL = 11
ABOVE = 30             # the level gap of the larger loss (the explainer's reading: event 8)
VALUES = (0, 99, 100, 199, 200, 255)
# Trainers of classes 62 (246), 63 (247), 64 (250), 65 (261), 70 (290), 74 (315) and 79 (320)
CASES = [f"{kind}-{v}" for kind in ("lose", "above", "near", "win") for v in VALUES] + [
	f"leader-{t}-{v}" for t in (246, 247, 250, 261, 290, 315, 320) for v in (99, 100, 200, 255)] + [
	f"leader-246-{v}-{extra}" for v in (99, 200) for extra in ("lux", "egg1", "egg2")]
FRAMES = 1800          # the most frames A is held before giving up
AFTER = 600
# The battle's record: the battle's generator is at +0x2448; trainer 1's class at +0xE1, byte 1 of its record at +0xAC
# + 0x34 (the explainer's reading; trainer 246's battle reads 62)
BATTLE, TRAINER_CLASS = bt.BATTLE_RNG - 0x2448, 0xE1
BLOCK0, PARTY_SECTION, ENTRY = 0x0227E1B0, 0x98, 0xEC   # the save's party (battle_doubles.py)
CHANGE = 0x02075C74   # the friendship change: r1 the event, r2 the place (the explainer's reading)
LASTING = 200          # the wild one's HP in the loss cases: it outlasts the player's first hits


def ordered(pid: int) -> str:
	return bt.ORDERS[(pid >> 13 & 31) % 24]


def friendship(n: Nds, at: int) -> int:
	pid, _, check = struct.unpack("<IHH", n.read(at, 8))
	halves = bt.crypt(list(struct.unpack("<64H", n.read(at + 8, 128))), check)
	return halves[16 * ordered(pid).index("A") + FRIENDSHIP_AT // 2] & 0xFF


def set_friendship(n: Nds, at: int, value: int, ball: int | None = None, egg_place: int | None = None) -> None:
	"""The entry's friendship, and if given its ball (D + 0x1B) and egg place (D + 0x16) (saves.md, Party entry)."""
	pid, flags, check = struct.unpack("<IHH", n.read(at, 8))
	halves = bt.crypt(list(struct.unpack("<64H", n.read(at + 8, 128))), check)
	k = 16 * ordered(pid).index("A") + FRIENDSHIP_AT // 2
	halves[k] = halves[k] & 0xFF00 | value
	d = 16 * ordered(pid).index("D")
	if ball is not None:
		halves[d + BALL_AT // 2] = halves[d + BALL_AT // 2] & 0x00FF | ball << 8
	if egg_place is not None:
		halves[d + EGG_PLACE_AT // 2] = egg_place
	check = sum(halves) & 0xFFFF
	n.write(at, struct.pack("<IHH", pid, flags, check) + struct.pack("<64H", *bt.crypt(halves, check)))


def copies_of(n: Nds, pid: int) -> list[int]:
	"""Every copy of the entry with personality `pid` whose checksum holds."""
	ram, out = n.read(bt.RAM_START, bt.RAM_SIZE), []
	k = ram.find(struct.pack("<I", pid))
	while k >= 0:
		if k % 4 == 0 and k + bt.ENTRY <= len(ram):
			check = struct.unpack_from("<H", ram, k + 6)[0]
			if sum(bt.crypt(list(struct.unpack_from("<64H", ram, k + 8)), check)) & 0xFFFF == check:
				out.append(bt.RAM_START + k)
		k = ram.find(struct.pack("<I", pid), k + 1)
	return out


def leader(rom: str, name: str, trainer: int, value: int, extra: str = "") -> str:
	from script_commands import patched, words
	n = Nds(rom, jit=False, battery=bt.ROOT / ".harness/battery/field_timing")
	n.load(bt.STATES / bt.TWO)
	party = n.read(BLOCK0 + PARTY_SECTION, 8 + 2 * ENTRY)
	events: list[str] = []
	n.hook("exec", CHANGE, lambda a, _: events.append(f"{n.register('r1')}@{n.register('r2'):x}"))

	def before(m: Nds) -> None:
		m.write(BLOCK0 + PARTY_SECTION, party)
		for k in range(2):   # `lux`: member 0 in a Luxury Ball; `eggN`: member 0's egg place N
			set_friendship(m, BLOCK0 + PARTY_SECTION + 8 + ENTRY * k, value,
			               LUXURY_BALL if k == 0 and extra == "lux" else None,
			               int(extra[3:]) if k == 0 and extra.startswith("egg") else None)
	patched(n, words(229, trainer, 0, 0), before=before)
	n.run(AFTER)
	pid = n.u32(BLOCK0 + PARTY_SECTION + 8)
	found = " ".join(f"{at:x}:{friendship(n, at)}" for at in copies_of(n, pid))
	trainer_class = n.read(BATTLE + TRAINER_CLASS, 1)[0]
	n.close()
	return f"{name} class {trainer_class} friendship {value} -> {found} events {' '.join(events) or '-'}"


def run(rom: str, name: str) -> str:
	kind, *rest = name.split("-")
	if kind == "leader":
		return leader(rom, name, int(rest[0]), int(rest[1]), rest[2] if len(rest) > 2 else "")
	value = rest[-1]
	n = Nds(rom, jit=False)
	n.load(bt.STATES / bt.TWO)
	copies = bt.party_copies(n)
	for at in copies:
		set_friendship(n, at, int(value))
	foe = bt.BATTLERS + bt.BATTLER_SIZE
	events: list[str] = []
	n.hook("exec", CHANGE, lambda a, _: events.append(f"{n.register('r1')}@{n.register('r2'):x}"))
	if kind == "win":
		n.write(foe + bt.HP, bt.u16(1))
	else:
		bt.set_hp(n, 1, n.u16(bt.BATTLERS + bt.MAX_HP))
		n.write(foe + bt.HP, bt.u16(LASTING))
		n.write(foe + bt.MAX_HP, bt.u16(LASTING))
	if kind in ("above", "near"):
		gap = ABOVE if kind == "above" else ABOVE - 1
		n.write(foe + bt.LEVEL, bytes([n.read(bt.BATTLERS + bt.LEVEL, 1)[0] + gap]))
	levels = (n.read(bt.BATTLERS + bt.LEVEL, 1)[0], n.read(foe + bt.LEVEL, 1)[0])
	for k in range(FRAMES):
		n.hold(*(("a",) if k % 20 < 6 else ()))
		n.run(1)
		if n.u16(bt.BATTLERS + bt.HP) == 0 or n.u16(foe + bt.HP) == 0:
			break
	n.hold()
	n.run(AFTER)
	fell = "player" if n.u16(bt.BATTLERS + bt.HP) == 0 else "foe" if n.u16(foe + bt.HP) == 0 else "none"
	after = " ".join(str(friendship(n, at)) for at in copies)
	n.close()
	return (f"{name} levels {levels[0]} {levels[1]} fell {fell} friendship {value} -> {after} "
	        f"events {' '.join(events) or '-'}")


def main() -> int:
	rom, names = sys.argv[1], sys.argv[2:]
	if len(names) == 1:
		print(run(rom, names[0]), flush=True)
		return 0
	for name in names or CASES:   # one emulator a process: each case in its own
		subprocess.run([sys.executable, __file__, rom, name], check=True)
	return 0


if __name__ == "__main__":
	sys.exit(main())
