"""The friendship a battle takes or gives outside a level-up (battle.md, Friendship). From two-wild-interp.dst (made by
`battle_turns.py state ROM`): party entry 0's friendship (section A +0x0C) is set in every copy of the entry, the
player's battler at 1 HP, and A is held until either side falls; 600 frames later every copy's friendship is printed.
Cases: `lose-V` faints the player's Pokémon at friendship V against the wild one at its own level, `above-V` with the
wild one 30 levels higher, `near-V` 29 higher, `win-V` gives the player's battler full HP and the wild one 1, so the wild one falls; `class-C-V`, from
ai-trainer-interp.dst, the same against a trainer of class C, A tapped until the battle has ended.
Each case runs in its own process, about 10 s.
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
ABOVE = 30             # the level gap of the larger loss (the explainer's reading: event 8)
VALUES = (0, 99, 100, 199, 200, 255)
CASES = [f"{kind}-{v}" for kind in ("lose", "above", "near", "win") for v in VALUES] + [
	f"class-{c}-{v}" for c in (62, 63, 65, 70, 79) for v in (99, 100, 200, 255)]
FRAMES = 1800          # the most frames A is held before giving up
AFTER = 600
ENDING = 6000         # frames run after a win over a trainer, A tapped, until the battle has ended
# The battle's record: the battle's generator is at +0x2448; trainer 1's class at +0xE1, byte 1 of its record at +0xAC
# + 0x34 (the explainer's reading; the trainer state's reads 63)
BATTLE, TRAINER_CLASS = bt.BATTLE_RNG - 0x2448, 0xE1
CHANGE = 0x02075C74   # the friendship change: r1 the event, r2 the place (the explainer's reading)
LASTING = 200          # the wild one's HP in the loss cases: it outlasts the player's first hits


def ordered(pid: int) -> str:
	return bt.ORDERS[(pid >> 13 & 31) % 24]


def friendship(n: Nds, at: int) -> int:
	pid, _, check = struct.unpack("<IHH", n.read(at, 8))
	halves = bt.crypt(list(struct.unpack("<64H", n.read(at + 8, 128))), check)
	return halves[16 * ordered(pid).index("A") + FRIENDSHIP_AT // 2] & 0xFF


def set_friendship(n: Nds, at: int, value: int) -> None:
	pid, flags, check = struct.unpack("<IHH", n.read(at, 8))
	halves = bt.crypt(list(struct.unpack("<64H", n.read(at + 8, 128))), check)
	k = 16 * ordered(pid).index("A") + FRIENDSHIP_AT // 2
	halves[k] = halves[k] & 0xFF00 | value
	check = sum(halves) & 0xFFFF
	n.write(at, struct.pack("<IHH", pid, flags, check) + struct.pack("<64H", *bt.crypt(halves, check)))


def run(rom: str, name: str) -> str:
	kind, *trainer_class, value = name.split("-")
	n = Nds(rom, jit=False)
	n.load(bt.STATES / (bt.TRAINER if kind == "class" else bt.TWO))
	copies = bt.party_copies(n)
	for at in copies:
		set_friendship(n, at, int(value))
	foe = bt.BATTLERS + bt.BATTLER_SIZE
	if trainer_class:
		n.write(BATTLE + TRAINER_CLASS, bytes([int(trainer_class[0])]))
	events: list[str] = []
	n.hook("exec", CHANGE, lambda a, _: events.append(f"{n.register('r1')}@{n.register('r2'):x}"))
	if kind in ("win", "class"):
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
	for k in range(AFTER if kind != "class" else ENDING):   # A through the trainer's words at the end
		n.hold(*(("a",) if kind == "class" and k % 20 < 6 else ()))
		n.run(1)
	n.hold()
	fell = "player" if n.u16(bt.BATTLERS + bt.HP) == 0 else "foe" if n.u16(foe + bt.HP) == 0 else "none"
	after = " ".join(str(friendship(n, at)) for at in copies)
	n.close()
	return (f"{name} levels {levels[0]} {levels[1]} fell {fell} friendship {value} -> {after} "
	        f"events {' '.join(events) or '-'} class {n.read(BATTLE + TRAINER_CLASS, 1)[0]}")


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
