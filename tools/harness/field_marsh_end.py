#!/usr/bin/env python3
"""What a Great Marsh battle's end starts (field-movement.md, Great Marsh steps; O123), from battle_marsh.py's
marsh-wild-interp.dst. A case sets the battle's balls, pins the battle generator to a seed of battle_marsh.py's
marsh-last cases, throws one ball, and runs until the field is back. Prints, by case, the balls left in save section
6 and the scripts started at 0x0203E880 and 0x0203E8E0 (their numbers, r1), with the frame. Writes the last frame's picture to
.harness/work/marsh-end-NAME.ppm. Interpreter; about two minutes a case. usage: run.sh field_marsh_end.py ROM

Seen (2026-12-11): the catch with the last ball leaves 0 balls and starts 0x2262 (8802) 3218 frames after the throw;
the miss with the last ball leaves 0 and starts 0x2269 (8809) at frame 1340; the catch with a ball left leaves 1 and
starts nothing. (A later 0x4 in the first case is the A presses' talk in the field.)
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, STATES  # noqa: E402
from battle_marsh import BALLS, BUTTONS, STATE, TRIES, spread  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
import script_marsh as sm  # noqa: E402

START = 0x0203E880  # starts a script, its number in r1 (field_marsh_steps.py)
COMMON = 0x0203E8E0  # starts a common script, its number in r1 (script_whiteout.py)
FRAMES = 3600
# battle_marsh.py's marsh-last seeds: k = 0 catches with the first ball, k = 5 misses it.
CASES = {"caught-last": (spread(0x9E61D52B, 0, 0x2F4051F), 1), "missed-last": (spread(0x9E61D52B, 5, 0x2F4051F), 1),
         "caught-left": (spread(0x9E61D52B, 0, 0x2F4051F), 2)}


def run(n: Nds, name: str, seed: int, balls: int) -> None:
	n.load(STATES / STATE)
	n.w16(BALLS, balls)
	n.w32(BATTLE_RNG, seed)
	scripts: list[tuple[int, int]] = []
	start = n.frame
	for at in (START, COMMON):
		n.hook("exec", at, lambda a, s: scripts.append((n.frame - start, n.register("r1"))))
	# The ball, touched every second until the battle draws (battle_marsh.py).
	drawn = []
	n.hook("write", BATTLE_RNG, lambda a, s: drawn.append(n.frame), size=4)
	for _ in range(TRIES):
		n.touch(*BUTTONS["b"])
		n.run(4)
		n.touch(None)
		n.run(56)
		if drawn:
			break
	n.hook("write", BATTLE_RNG, None)
	if not drawn:
		raise SystemExit(f"{name}: the ball was not thrown")
	for _ in range(FRAMES // 60):
		n.run(60)
		# Every message and the Pokédex page go on with A; down first, so the nickname's question is answered NO.
		n.hold("down")
		n.run(2)
		n.hold()
		n.run(4)
		n.hold("a")
		n.run(2)
		n.hold()
	n.hook("exec", START, None)
	n.hook("exec", COMMON, None)
	field = sm.section(n, sm.FIELD)
	print(f"{name}: seed {seed:08x} balls {balls} -> section balls {n.u16(field + sm.BALLS)}, scripts",
	      [(f, hex(r)) for f, r in scripts], flush=True)
	n.run(1, render=1)
	(ROOT / ".harness" / "work" / f"marsh-end-{name}.ppm").write_bytes(
		b"P6\n256 192\n255\n" + bytes(n.screens()[:256 * 192 * 3]))


def main() -> int:
	n = Nds(sys.argv[1], jit=False)
	for name, (seed, balls) in CASES.items():
		run(n, name, seed, balls)
	return 0


if __name__ == "__main__":
	sys.exit(main())
