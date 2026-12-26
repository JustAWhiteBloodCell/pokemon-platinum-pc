#!/usr/bin/env python3
"""How long a foe's front animation keeps the next line waiting as a battle opens (docs/design/battle-view.md, The
animation as one comes in). A foe stands there with its HP box's line (964); the wild one's line (965) must follow by the longer of its movement
and its pictures, both by its record in poketool/poke_edit/pl_poke_data.narc, and the player's own line (979) after a
trainer's Pokémon 46 frames sooner than that. The player's own (p) keeps the menu waiting by the second half of its record: 44
frames longer than its animation, and never less than 95; a frame either way is taken too. An
ability that speaks first (Intimidate, Pressure) keeps the menu longer, and Unown's comes 3 frames early. One
that breaks out of a ball (b), written over the wild one of the throw's battle, has its line 21 frames and its animation after
the break's sound, and never less than 72. Text speed FAST, so that no letters are waited for. Interpreter, two at a time;
species, trainers and
the player's own as given, or one species for each movement of a foe, six trainers 22 of the player's and
19 that break out, about 10 min.
usage: run.sh tools/harness/view_battle_entrance.py ROM [SPECIES... tTRAINER... pSPECIES... bSPECIES...]"""
import multiprocessing
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
import view_battle_lines as v  # noqa: E402
import view_battle_scene as scene  # noqa: E402
import view_battle_throw as throw  # noqa: E402
from battle_turns import u16  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from view_battle_cry import BOX, GIVE, RECORD, STARTS_CRY, TRAINER, WILD  # noqa: E402

APPEARED, OWN, MENU = 965, 979, 921
FOE, STARTER = 271, 387
BACK_PART, OWN_LONGER, OWN_LEAST = 0x2B, 44, 95
OWN_SOONER = 46
THROWN, BROKE, BALL_LANDS, BREAK_TO_LINE, BREAK_LEAST = 0x70A, 0x706, 200, 21, 72
HP, MAX_HP, SEED = 0x4C, 0x50, 0x11   # of a battler; the state of the draws before the throw
LETTERS = 65   # a trainer's: at FAST the player's line waits this long for the letters before it, whatever the ball does
SPEED_BITS, FAST = 0xF, 2
STEPS, STEP_SIZE, STEP_COUNT = 3, 4, 10
END, BACK = 0xFF, 0xFE   # a step's first byte: the end, or back to step BACK - it, as often as its second says in all
# Frames by movement; one that is not here is never longer than its species' pictures.
MOVEMENTS = {0: 55, 1: 45, 2: 47, 3: 87, 4: 103, 5: 45, 6: 31, 7: 75, 8: 47, 9: 107, 10: 119, 11: 55, 12: 87, 13: 107, 14: 83,
             15: 71, 16: 87, 17: 107, 18: 47, 19: 73, 20: 47, 21: 55, 22: 107, 23: 87, 24: 53, 25: 55, 29: 55, 51: 71, 52: 71,
             55: 87, 57: 45, 61: 83, 64: 47, 67: 47, 68: 47, 69: 37, 71: 83, 72: 83, 73: 83, 77: 71, 78: 55, 79: 71, 80: 71,
             81: 55, 82: 71, 84: 103, 85: 135, 86: 67, 87: 67, 88: 97, 89: 47, 90: 47, 91: 87, 92: 71, 93: 71, 94: 55, 95: 79,
             96: 83, 97: 91, 98: 79, 104: 75, 105: 45, 106: 103, 108: 55, 109: 71, 110: 55, 125: 47, 128: 67, 129: 107,
             130: 127, 131: 71, 132: 67, 134: 31, 135: 75, 136: 107, 138: 87, 140: 107, 141: 107}
CASES = ("271", "388", "397", "334", "361", "46", "263", "1", "476", "237", "331", "55", "152", "415", "154", "373", "451", "358",
         "64", "82", "37", "442", "118", "354", "65", "195", "190", "200", "424", "352", "235", "73",
         "t195", "t320", "t261", "t500", "t400", "t4",
         "p387", "p113", "p20", "p293", "p433", "p440", "p444", "p143", "p27", "p4", "p100", "p109", "p148", "p200", "p196",
         "p388", "p60", "p84", "p157", "p302", "p361", "p420",
         "b41", "b66", "b265", "b412", "b417", "b476", "b237", "b331", "b358", "b200", "b46", "b1", "b316", "b424", "b10", "b225", "b444", "b284",
         "b49")


def pictures(record: bytes) -> int:
	at, steps, gone = 0, 0, {}
	while at < STEP_COUNT and (first := record[STEPS + STEP_SIZE * at]) != END:
		time = record[STEPS + STEP_SIZE * at + 1]
		if first > BACK - STEP_COUNT:
			gone[at] = gone.get(at, 0) + 1
			at = BACK - first if gone[at] < time else at + 1
		else:
			steps, at = steps + time + 1, at + 1
	return 2 * steps + 3


def lasts(record: bytes) -> int:
	return max(pictures(record), MOVEMENTS.get(record[1], 0) + 2 * record[2])


def records_of(path: str) -> bytes:
	rom = Rom(Path(path).read_bytes())
	member = next(k for k, name in rom.names.items() if name == "poketool/poke_edit/pl_poke_data.narc")
	return Narc(rom.file(member)).member(0)


def breaks_out(path: str, species: int) -> bool:
	"""One Great Ball at a foe of full HP that is written over with `species`; the draws are set so that it breaks out."""
	record = records_of(path)[RECORD * species:][:RECORD]
	n, foe, log = Nds(path, jit=False), throw.BATTLERS + throw.BATTLER_SIZE, []
	n.load(ROOT / ".harness" / "states" / throw.BALLS)
	n.hook("exec", throw.PLAY_SOUND, lambda a, s: log.append((n.frame, "sound", n.register("r0"))))
	n.hook("exec", throw.MESSAGE_FETCH, lambda a, s: log.append((n.frame, "line", n.register("r1"))))
	n.run(120)
	n.w16(foe, species)
	n.write(foe + HP, n.read(foe + MAX_HP, 2))
	for touch in (throw.BAG_BUTTON, throw.BALL_POCKET, throw.BALL_AT[4], throw.USE_BUTTON):
		n.touch(*touch)
		n.run(8)
		n.touch(None)
		n.run(60)
		n.w32(throw.BATTLE_RNG, SEED)
	n.run(1500)
	n.close()
	thrown = next(f for f, what, x in log if (what, x) == ("sound", THROWN))
	broke = next(f for f, what, x in log if (what, x) == ("sound", BROKE) and f > thrown + BALL_LANDS)
	got, wants = next(f for f, what, _ in log if what == "line" and f >= broke) - broke, max(lasts(record) + BREAK_TO_LINE, BREAK_LEAST)
	same = abs(got - wants) <= 1
	print(f"b{species} movement", record[1], got, "ok" if same else f"DIFFERS from {wants}", flush=True)
	return same


def run(job: tuple[str, str]) -> bool:
	path, case = job
	if case[0] == "b":
		return breaks_out(path, int(case[1:]))
	records, n = records_of(path), Nds(path, jit=False)
	lines, cries, mine = [], [], case[0] == "p"

	def before(m: Nds) -> None:
		m.write(scene.OPTIONS, u16(m.u16(scene.OPTIONS) & ~SPEED_BITS | FAST))
		m.hook("exec", v.FETCH, lambda a, s: lines.append((m.frame, m.register("r1"))))
		m.hook("exec", STARTS_CRY, lambda a, s: cries.append(m.register("r1")))

	battle = (TRAINER, int(case[1:]), 0, 2) if case[0] == "t" else (WILD, FOE if mine else int(case), 5)
	sc.patched(n, sc.words(GIVE, int(case[1:]) if mine else STARTER, 100, 0, 0x800D, *battle), before=before)
	end = n.frame + 2000
	while n.frame < end and not any(entry in ((MENU,) if mine else (APPEARED, OWN)) for _, entry in lines):
		n.run(1)
	n.close()
	species = cries[-1 if mine else 0]
	record = records[RECORD * species + (BACK_PART if mine else 0):][:RECORD]
	wants = lasts(record)
	if case[0] == "t":
		wants = max(wants, LETTERS) - OWN_SOONER
	if mine:
		wants = max(wants + OWN_LONGER, OWN_LEAST)
	boxes = [frame for frame, entry in lines if entry == BOX]
	got = lines[-1][0] - boxes[-1 if mine else 0]
	same = got == wants or (mine and abs(got - wants) == 1)
	print(case, "species", species, "movement", record[1], got, "ok" if same else f"DIFFERS from {wants}", flush=True)
	return same


def main() -> int:
	if len(sys.argv) < 2:
		print(__doc__)
		return 2
	with multiprocessing.Pool(2, maxtasksperchild=1) as pool:
		return 0 if all(pool.map(run, [(sys.argv[1], case) for case in sys.argv[2:] or CASES], chunksize=1)) else 1


if __name__ == "__main__":
	sys.exit(main())
