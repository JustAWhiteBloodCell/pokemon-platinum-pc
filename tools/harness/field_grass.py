#!/usr/bin/env python3
"""Which tiles meet wild Pokémon: the field's tile attribute table (docs/re/encounters.md, "Encounter tiles").

	field_grass.py ROM    prints one line per case

The table at 0x020ED8C4 holds one byte per tile behaviour (256); bit 1 is read as "an encounter tile". Each case loads
grass-jit.dst, takes a step, then edits the table, and makes the second step into grass with the encounter pins of
battle_wild.py (step counter 5, the quiet seed, then a seed the rule says starts a battle). It prints whether a battle
started. Cases: the table as it is; bit 1 cleared for every behaviour;
bit 1 left only on each behaviour that has it. Prints numbers only."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import STATES, step, tile  # noqa: E402
from battle_wild import FIELD, QUIET, STEPS, battle_starts  # noqa: E402
from nds import Nds, lcg_draws  # noqa: E402

TABLE = 0x020ED8C4


def trial(n: Nds, table: bytes, seed: int) -> bool:
	n.load(STATES / "grass-jit.dst")
	step(n)
	n.write(STEPS, bytes([5]))
	n.write(TABLE, table)
	n.pin_rng(QUIET)
	n.hold("right")
	x = tile(n)[0]
	for _ in range(30):
		n.run(1)
		if lcg_draws(QUIET, n.u32(FIELD), 10) == 3:
			break
	n.pin_rng(seed)
	for _ in range(40):
		n.run(1)
		if tile(n)[0] != x:
			break
	n.hold()
	n.run(300)
	return tile(n) == (0, 0)


def main() -> int:
	rom = sys.argv[1]
	seed = next(s for s in range(0x10000000, 0x20000000, 7919) if battle_starts(s))
	n = Nds(rom)
	n.load(STATES / "grass-jit.dst")
	table = bytes(n.read(TABLE, 256))
	marked = [b for b in range(256) if table[b] & 2]
	cases = [("as-is", table), ("none", bytes(v & ~2 for v in table))]
	cases += [(f"only-{b:02x}", bytes(v & ~2 if i != b else v for i, v in enumerate(table))) for b in marked]
	print(f"seed {seed:08x} marked {' '.join(f'{b:02x}' for b in marked)}")
	for name, t in cases:
		print(f"{name} battle {int(trial(n, t, seed))}")
	n.close()
	return 0


if __name__ == "__main__":
	sys.exit(main())
