#!/usr/bin/env python3
"""The field's generator across a battle (battle.md, The battle's generator): plays one of battle_turns.py's cases
with a write watch on the field generator's word, runs on past the record for FRAMES more, and prints the writes:
how many in the battle and after it, the restore (the seed routine's store at 0x0201D2DE) and the return addresses
of the draws near the battle's end.

	tools/harness/run.sh tools/harness/battle_field_rng.py ROM CASE [FRAMES]    e.g. touchfaint-9-1, run-fast

Interpreter; about a minute a case. Prints numbers and ids only."""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

FIELD_RNG_STATE = 0x021BFB14   # the field generator's word (rng.md)
FIELD_RNG_DRAW = 0x0201D2E8    # its draw routine
RESTORE_PC = 0x0201D2DE        # the seed routine's store: the battle's teardown writes the kept state back
NEAR_END = 100                 # frames past the record whose draws' return addresses are printed

made: list = []


class Watched(Nds):
	"""Nds with the watch set at each load, kept open past the record."""

	def __init__(self, *a, **k) -> None:
		super().__init__(*a, **k)
		made.append(self)

	def load(self, path) -> None:
		super().load(path)
		self.start = self.frame
		self.draws: list[tuple[int, int]] = []
		self.watch("write", FIELD_RNG_STATE, 4)
		self.hook("exec", FIELD_RNG_DRAW, lambda *_: self.draws.append((self.frame, self.register("r14"))), 2)

	def close(self) -> None:
		pass


def main() -> None:
	p = argparse.ArgumentParser()
	p.add_argument("rom")
	p.add_argument("case")
	p.add_argument("frames", type=int, nargs="?", default=1200)
	a = p.parse_args()
	bt.Nds = Watched
	bt.run_case(a.rom, a.case, ROOT / ".harness" / "work" / f"field_rng_{a.case}.txt")
	n = made[0]
	recorded = n.frame
	n.run(a.frames)
	writes = [h for h in n.hits() if h.kind == "write"]
	inside = sum(h.frame < recorded for h in writes)
	print(f"{a.case}: frames {n.start}-{recorded} in the battle, {inside} writes; {len(writes) - inside} in the "
	      f"{a.frames} after")
	print(" restores", [(h.frame, f"{h.value:08x}") for h in writes if h.pc == RESTORE_PC])
	print(" draws near the end", [(f, f"{lr:08x}") for f, lr in n.draws if f < recorded + NEAR_END])
	Nds.close(n)


if __name__ == "__main__":
	main()
