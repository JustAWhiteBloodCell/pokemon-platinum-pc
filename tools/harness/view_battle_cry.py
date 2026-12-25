#!/usr/bin/env python3
"""The delay before a cry as a battle opens (docs/design/battle-view.md, The delay before a cry): wild battles begun by
292 and trainers' by 229 from the test-bed script, with a given Pokémon for the player. A Pokémon's cry must start
2 x its delay - 1 frames after one whose delay is 0 would, by the byte of its record in
poketool/poke_edit/pl_poke_data.narc: + 0 for the foe's side, + 0x2B for the player's. The frames are counted from the
fetch of the line before it. Interpreter, about 4 min. usage: run.sh tools/harness/view_battle_cry.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
import view_battle_lines as v  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

STARTS_CRY = 0x020059D0  # every cry that starts passes here, its species in r1
RECORD, FRONT, BACK = 0x59, 0, 0x2B
BOX, SENT_OUT = 964, 972  # an HP box's line, fetched as it comes; a trainer's line about their Pokémon
GIVE, WILD, TRAINER = 150, 292, 229
# Frames from the line to a cry with no delay: a wild foe's and the player's from their box's, a trainer's from 972.
WILD_AT, OWN_AT = -2, 14
WILDS = ((41, 387), (66, 393), (415, 41), (397, 66), (403, 25), (15, 415), (25, 403), (390, 57))  # the foe, the player's
TRAINERS = (4, 201, 247, 261, 607, 195)


def main() -> int:
	rom = Rom(Path(sys.argv[1]).read_bytes())
	at = {name: k for k, name in rom.names.items()}
	records = Narc(rom.file(at["poketool/poke_edit/pl_poke_data.narc"])).member(0)
	nds, wrong, trainers = Nds(sys.argv[1], jit=False), 0, []

	def waits(species: int, side: int) -> int:
		return max(0, 2 * records[RECORD * species + side] - 1)

	def opened(own: int, *battle: int) -> tuple[list, list]:
		lines, cries = [], []

		def hooks(n):
			n.hook("exec", v.FETCH, lambda a, s: lines.append((n.frame, n.register("r1"))))
			n.hook("exec", STARTS_CRY, lambda a, s: cries.append((n.frame, n.register("r1"))))
		sc.patched(nds, sc.words(GIVE, own, 100, 0, 0x800D, *battle), before=hooks)
		end = nds.frame + 2000
		while nds.frame < end and len(cries) < 2:
			nds.run(1)
		for hook in (v.FETCH, STARTS_CRY):
			nds.hook("exec", hook, None)
		return lines, cries

	for foe, own in WILDS:
		lines, cries = opened(own, WILD, foe, 5)
		boxes = [f for f, e in lines if e == BOX]
		got = [cry - box for (cry, _), box in zip(cries, boxes)]
		want = [WILD_AT + waits(foe, FRONT), OWN_AT + waits(own, BACK)]
		same = [s for _, s in cries] == [foe, own] and all(abs(a - b) <= 1 for a, b in zip(got, want)) and len(got) == 2
		wrong += not same
		print(f"== wild {foe}, own {own}: {'ok' if same else 'DIFFERS'} {got}, by the bytes {want}", flush=True)
	for trainer in TRAINERS:
		lines, cries = opened(387, TRAINER, trainer, 0, 2)
		said = next((f for f, e in lines if e == SENT_OUT), None)
		if said is None or not cries:
			print(f"== trainer {trainer}: no line or no cry", flush=True)
			wrong += 1
			continue
		species = cries[0][1]
		trainers.append(cries[0][0] - said - waits(species, FRONT))
		print(f"== trainer {trainer}'s {species}: cry {cries[0][0] - said} after the line, less its delay {trainers[-1]}", flush=True)
	if trainers and max(trainers) - min(trainers) > 1:
		wrong += 1
	print("== all ok" if not wrong else f"== {wrong} wrong")
	return bool(wrong)


if __name__ == "__main__":
	sys.exit(main())
