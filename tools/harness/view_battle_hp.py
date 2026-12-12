#!/usr/bin/env python3
"""The HP boxes at four HP levels (docs/design/battle-view.md, HP boxes), against the engine's. From grass-jit.dst
with the wild seed of battle_force.py (the player's Turtwig, level 6, 23 HP, against a Starly, level 3, 16 HP): as
each battler appears (the Starly first), its HP is written to the battler and to every copy of its party entry,
before its box is made, so the box shows it. The command prompt's picture (BG0, BG1, BG3 and the objects) is taken
1100 frames on. Cases, the player's HP and the Starly's:
- full: 23 and 16, green bars;
- half: 11 and 8 (22 and 24 of 48 pixels), yellow bars;
- red: 2 and 1 (4 and 3 pixels), red bars;
- zero: 0 and 0, empty bars.
For each, the engine's picture ENGINE/hp-CASE.ppm (from `pt_battle_view --player 387 --kind 2 --enemy 396
--message 921 --box 0,6,P,23,7,16 --box 1,3,F,16 --picture ENGINE/hp-CASE.ppm`) must equal the game's at 5 bits a
colour in both boxes' rectangles: the Starly's (0, 8)-(122, 56) and the Turtwig's (128, 85)-(256, 133), less the
Starly's shadow (rows 80-95, x 160-223), which the engine does not draw. With GAME, the game's pictures are written
there as hp-CASE.ppm (they stay in build/). Prints one line a case; exits 1 if one differs. About 2 min.
usage: run.sh tools/harness/view_battle_hp.py ROM ENGINE [GAME]
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
from battle_force import BATTLER_SIZE, BATTLERS, ENEMY, STATES, WILD_SEED, battler, step  # noqa: E402
from nds import Nds  # noqa: E402

TURTWIG, STARLY = 387, 396
HP, MAX_HP = 0x4C, 0x50
FRAMES = 1100
CASES = {"full": (23, 16), "half": (11, 8), "red": (2, 1), "zero": (0, 0)}
BOXES = [(0, 8, 122, 56), (128, 85, 256, 133)]
SHADOW = (160, 80, 224, 96)
SIZE = 256 * 192 * 3


def set_entries(n: Nds, who: int, hp: int) -> None:
	"""HP into every copy of battler `who`'s party entry: the box reads it there."""
	at = BATTLERS + BATTLER_SIZE * who
	pid = struct.pack("<I", n.u32(at + bt.PERSONALITY))
	ram = n.read(bt.RAM_START, bt.RAM_SIZE)
	k = ram.find(pid)
	while k >= 0:
		entry = bt.RAM_START + k
		values = bt.crypt(list(struct.unpack_from("<50H", n.read(entry + 0x88, 100))), n.u32(at + bt.PERSONALITY))
		if k % 4 == 0 and values[4] == n.u16(at + MAX_HP):
			values[3] = hp
			n.write(entry + 0x88, struct.pack("<50H", *bt.crypt(values, n.u32(at + bt.PERSONALITY))))
		k = ram.find(pid, k + 1)


def game_picture(rom: str, case: str) -> bytes:
	"""The game's upper screen at the command prompt with the case's HP; run as a process of its own."""
	player, foe = CASES[case]
	n = Nds(rom, jit=False)
	n.load(str(STATES / "grass-jit.dst"))
	step(n)
	n.pin_rng(WILD_SEED)
	step(n)
	done = set()
	for _ in range(FRAMES):
		for who, species, hp in ((ENEMY, STARLY, foe), (0, TURTWIG, player)):
			b = battler(n, who)
			if who not in done and b["species"] == species and b["max_hp"] > 0 and (who == ENEMY or ENEMY in done):
				n.w16(BATTLERS + BATTLER_SIZE * who + HP, hp)
				set_entries(n, who, hp)
				done.add(who)
		n.run(1)
	dispcnt = n.u32(0x04000000)
	for _ in range(4):  # the 3D layer shows only after a few frames drawn in a row
		n.w32(0x04000000, (dispcnt & ~0x1F00) | 0x1B00)
		n.run(1, render=1)
	return bytes(n.screens()[:SIZE])


def main() -> int:
	if len(sys.argv) == 5 and sys.argv[2] == "--one":
		Path(sys.argv[4]).write_bytes(game_picture(sys.argv[1], sys.argv[3]))
		return 0
	if len(sys.argv) not in (3, 4):
		print(__doc__)
		return 2
	engine, keep = Path(sys.argv[2]), Path(sys.argv[3]) if len(sys.argv) == 4 else None
	failed = False
	for case in CASES:
		with tempfile.TemporaryDirectory() as folder:
			taken = Path(folder) / "game.rgb"
			subprocess.run([sys.executable, "-I", __file__, sys.argv[1], "--one", case, str(taken)], capture_output=True,
						   check=True)
			game = taken.read_bytes()
		if keep:
			keep.mkdir(parents=True, exist_ok=True)
			(keep / f"hp-{case}.ppm").write_bytes(b"P6\n256 192\n255\n" + game)
		ours = (engine / f"hp-{case}.ppm").read_bytes()[-SIZE:]
		at = lambda img, x, y: tuple(v >> 3 for v in img[3 * (256 * y + x):3 * (256 * y + x) + 3])
		shadow = lambda x, y: SHADOW[0] <= x < SHADOW[2] and SHADOW[1] <= y < SHADOW[3]
		apart = [(x, y) for x0, y0, x1, y1 in BOXES for y in range(y0, y1) for x in range(x0, x1)
				 if not shadow(x, y) and at(game, x, y) != at(ours, x, y)]
		print(f"{case} {CASES[case]}: both HP boxes {'equal' if not apart else 'differ'} {apart[:6]}", flush=True)
		failed |= bool(apart)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
