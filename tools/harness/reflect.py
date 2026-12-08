#!/usr/bin/env python3
"""Checks how the game makes and draws a person's reflection (docs/re/field-moves.md, Reflections).

From the house state of script_commands.py, as the test-bed script's 73 starts, the test-bed script after 73 is
rewritten to `190 411 0 108 890 1` (Twinleaf, on the pond's bank, facing down, the pond's water south) and 2.
Claims checked:
- MAKE is called once, with the player's record (script_commands.PLAYER_RECORD) and kind 1, and the player's flag
  word gets HAS;
- the effect record (EFFECT) holds the kind at +0x10, the look at +0x08 and the person at +0x20;
- its x scale (+0x28, 20.12) moves by 1/64 every second frame, turning at 1.125 and 0.875;
- its drawable (+0x24) stands at the person's x, the person's z less 7 units, and the person's height less kind 1's
  drop, which MAKE reads from DROPS; written to 8.0 as MAKE starts, the drawable stands 8 units higher;
- clearing HAS takes the reflection's pixels away, and setting HIDDEN hides them.

About 90 s. usage: run.sh reflect.py ROM
"""
import struct
from itertools import groupby
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, SCREEN_H, SCREEN_W, Nds  # noqa: E402
from script_commands import words  # noqa: E402

MAKE = 0x021F1800  # the reflection's make routine: r0 the person, r1 the kind
EFFECT = 0x02335174  # where the effect record is made, from this state
DROPS = 0x0220032C  # each kind's drop below the person, 20.12
HAS, HIDDEN = 0x01000000, 0x200  # in the person's flag word
KIND_WATER = 1
ONE, STEP, HIGH, LOW = 0x1000, 0x40, 0x1200, 0xE00
BACK = 7.0
FRAMES = 300


def field(nds: Nds, drop: int | None = None) -> list[tuple[int, int]]:
	"""Warps beside the pond and runs FRAMES frames; the MAKE calls as (person, kind)."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	patch = words(190, 411, 0, 108, 890, 1) + words(2)
	nds.hook("exec", sc.handler(nds, 73), lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, patch))
	calls = []

	def make(_a: int, _n: int) -> None:
		calls.append((nds.register("r0"), nds.register("r1")))
		if drop is not None:
			nds.w32(DROPS + 4 * KIND_WATER, drop)

	nds.hook("exec", MAKE, make)
	nds.hold("a")
	nds.run(4)
	nds.hold()
	nds.run(FRAMES - 4)
	nds.hook("exec", MAKE, None)
	nds.hook("exec", sc.handler(nds, 73), None)
	return calls


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	ok = True

	def claim(good: bool, text: str) -> None:
		nonlocal ok
		ok &= good
		print(("ok   " if good else "FAIL ") + text)

	calls = field(nds)
	claim(calls == [(sc.PLAYER_RECORD, KIND_WATER)], f"MAKE called with the player and kind 1: {calls}")
	claim(bool(nds.u32(sc.PLAYER_RECORD) & HAS), "the player's flag word has HAS")
	record = struct.unpack("<14I", nds.read(EFFECT, 0x38))
	look = nds.u32(sc.PLAYER_RECORD + 0x10)
	claim(record[0x10 // 4] == KIND_WATER and record[0x08 // 4] == look and record[0x20 // 4] == sc.PLAYER_RECORD,
	      f"the record: kind {record[0x10 // 4]}, look {record[0x08 // 4]}, person {record[0x20 // 4]:#x}")
	drops = [nds.u32(DROPS + 4 * k) / 4096 for k in range(3)]
	claim(drops == [12, 16, 12], f"the drops: {drops}")
	scales = []
	for _ in range(130):
		nds.run(1)
		scales.append(nds.u32(EFFECT + 0x28))
	runs = [len(list(g)) for _, g in groupby(scales)]
	values = [v for v, _ in groupby(scales)]
	moves = {abs(b - a) for a, b in zip(values, values[1:])}
	claim(set(runs[1:-1]) == {2} and moves == {STEP} and (min(values), max(values)) == (LOW, HIGH),
	      f"the x scale moves 1/64 every second frame between {min(values) / ONE} and {max(values) / ONE}")
	person = [v / 4096 for v in struct.unpack("<3i", nds.read(sc.PLAYER_RECORD + 0x70, 12))]
	at = [v / 4096 for v in struct.unpack("<3i", nds.read(nds.u32(EFFECT + 0x24), 12))]
	claim(at == [person[0], person[1] - drops[KIND_WATER], person[2] - BACK], f"the drawable at {at}, person {person}")

	field(nds, 0x8000)
	higher = [v / 4096 for v in struct.unpack("<3i", nds.read(nds.u32(EFFECT + 0x24), 12))]
	claim(higher[1] == person[1] - 8, f"with kind 1's drop 8.0 the drawable's height is {higher[1]}")

	field(nds)
	state = ROOT / ".harness/states/reflect.dst"
	nds.save(state)

	def picture(bit: int, on: bool) -> bytes:
		nds.load(str(state))
		flags = nds.u32(sc.PLAYER_RECORD)
		nds.w32(sc.PLAYER_RECORD, flags | bit if on else flags & ~bit)
		nds.run(4, render=4)
		return nds.screens()[:SCREEN_W * SCREEN_H * 3]

	base = picture(0, True)
	changed = lambda other: sum(base[i:i + 3] != other[i:i + 3] for i in range(0, len(base), 3))  # noqa: E731
	gone, hidden = changed(picture(HAS, False)), changed(picture(HIDDEN, True))
	claim(gone > 0, f"clearing HAS changes {gone} pixels")
	claim(hidden == gone, f"setting HIDDEN changes {hidden} pixels")
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main())
