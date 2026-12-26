#!/usr/bin/env python3
"""A single trainer and a double trainer's two people in one sight (trainer-sight.md, Two at once). Eterna Forest (zone
203) has 201 at (37, 67) looking right and 204 at (40, 67) looking left, range 2 each: a player at (38, 67) is in both
sights. As the sight search first asks for them, the two people's script words (object +0x20) are rewritten to trainer
47's (a single trainer) or to either of trainer 55's (a double trainer with no line of kind 0), and a third person far
away gets 55's other script where the case needs it. The party is the house state's one, or two-wild's two. The field
then runs with A pressed every 30 frames until the trainer loader starts the battle, or 3000 frames.

Printed for each case: the sightings (slot order), the lines asked for (trainer, kind) with what their string
held from which frame on, the walks (182) and the battle's block. Predicted:
- 47 alone: line 0 of 47, a single battle, with one or two able to fight;
- 55, one half or both in sight: with two able its two people come and it is one double battle, lines 3 and 7; with
  one able nobody is seen;
- 47 with one half of 55, 47 first: with two able both come, 55's line 0 is empty, and the battle has 47 and 55 as
  two trainers; with one able 47 comes alone;
- the half of 55 first: with two able 55's double battle; with one able nobody.
Exits 1 if a case differs. About 5 min. usage: run.sh tools/harness/field_sight_double.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from battle_doubles import BLOCK0, PARTY_BYTES, PARTY_SECTION, STATES  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import TRAINER_LOADER, TRAINER_TEXT, words  # noqa: E402

FOREST, TILE_X, TILE_Z, FACING_UP = 203, 38, 67, 0
WARP, END, WALK = 190, 2, 182
NUMBER_OF = 0x02062960      # gives a person's script number: r0 the person
SCRIPT = 0x20               # of a person
FIRST_BEATEN = 0x550
LEFT, RIGHT, FAR = 3200, 3203, 3204   # the scripts of trainers 201, 204 and 205
SINGLE, HALF, OTHER = 3046, 3054, 5054   # trainer 47's script; trainer 55's two
SINGLE_TYPE, DOUBLE_TYPE, PAIR_TYPE = 1, 3, 0x13
FRAMES, PRESS_EVERY = 3000, 30


def run(nds: Nds, party: bytes | None, scripts: dict[int, int]) -> dict:
	"""One case: `scripts` maps a forest person's script to the one they get; a person not named is beaten."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	if party:
		nds.write(BLOCK0 + PARTY_SECTION, party)
	for script in (LEFT, RIGHT, FAR):
		if script not in scripts:
			sc.set_flag(FIRST_BEATEN + script - 2999)(nds)
	done, out = [False], {"walks": 0, "lines": [], "block": None}

	def on73(addr, size):
		if not done[0]:
			done[0] = True
			at = nds.u32(nds.register("r0") + 8) + 2  # the context's script position: 73's operand
			nds.write(at, words(WARP, FOREST, 0, TILE_X, TILE_Z, FACING_UP) + words(END))

	def onnumber(addr, size):
		person = nds.register("r0")
		now = nds.u32(person + SCRIPT)
		if now in scripts:
			nds.w32(person + SCRIPT, scripts[now])

	def onload(addr, size):
		p = nds.register("r0")
		out["block"] = (nds.u32(p), nds.u32(p + 0x1C), nds.u32(p + 0x20), nds.u32(p + 0x24))

	def ontext(addr, size):
		out["lines"].append((nds.register("r0"), nds.register("r1"), nds.register("r2")))

	hooks = [(sc.handler(nds, 73), on73), (NUMBER_OF, onnumber), (TRAINER_LOADER, onload), (TRAINER_TEXT, ontext),
	         (sc.handler(nds, WALK), lambda a, s: out.__setitem__("walks", out["walks"] + 1))]
	for at, what in hooks:
		nds.hook("exec", at, what)
	texts: dict[int, list] = {}   # by line asked for: each text its string held, in turn, until the next line
	for frame in range(FRAMES):
		nds.hold(*(("a",) if frame % PRESS_EVERY < 4 else ()))
		nds.run(1)
		if out["lines"] and not out["block"]:
			string = out["lines"][-1][2]
			size = nds.u16(string + 2)   # the header: capacity, length, a marker; the code words from +8
			text = bytes(nds.read(string + 8, 2 * size)) if size < 0x400 else b"?"
			held = texts.setdefault(len(out["lines"]) - 1, [])
			if not held or held[-1][1] != text:
				held.append((frame, text))
		if out["block"]:
			break
	nds.hold()
	for at, _ in hooks:
		nds.hook("exec", at, None)
	names: dict[bytes, str] = {b"": "empty"}
	for held in texts.values():
		for _, text in held:
			names.setdefault(text, f"text {len(names)} of {len(text) // 2} words")
	out["lines"] = [(t, kind, [f"{at}: {names[text]}" for at, text in texts.get(k, [])], hex(string))
	                for k, (t, kind, string) in enumerate(out["lines"])]
	return out


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	nds.load(STATES / "two-wild-interp.dst")
	two = nds.read(BLOCK0 + PARTY_SECTION, PARTY_BYTES)
	alone, double = (SINGLE_TYPE, 47, 0, 0), (DOUBLE_TYPE, 55, 0, 55)
	# (name, scripts, the battle with one able to fight, with two, and the lines' kinds with each)
	cases = [
		("47 alone", {LEFT: SINGLE}, alone, alone, [(47, 0)], [(47, 0)]),
		("one half of 55 in sight", {LEFT: HALF, FAR: OTHER}, None, double, [], [(55, 3), (55, 7)]),
		("both halves of 55", {LEFT: HALF, RIGHT: OTHER}, None, double, [], [(55, 3), (55, 7)]),
		("47, then a half of 55", {LEFT: SINGLE, RIGHT: HALF, FAR: OTHER}, alone, (PAIR_TYPE, 47, 0, 55), [(47, 0)],
		 [(47, 0), (55, 0)]),
		("a half of 55, then 47", {LEFT: HALF, RIGHT: SINGLE, FAR: OTHER}, None, double, [], [(55, 3), (55, 7)]),
	]
	failed = 0
	for name, scripts, *wanted in cases:
		for able, party in ((1, None), (2, two)):
			want, lines = wanted[able - 1], wanted[able + 1]
			got = run(nds, party, scripts)
			ok = got["block"] == want and [g[:2] for g in got["lines"]] == lines
			failed += not ok
			shown = f"type {got['block'][0]:#x}, trainers {got['block'][1:]}" if got["block"] else "no battle"
			print(f"{'ok  ' if ok else 'FAIL'} {name}, {able} able: walks {got['walks']}, lines (trainer, kind, the "
			      f"string by frame, its address) "
			      f"{got['lines']}; {shown}", flush=True)
	nds.close()
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
