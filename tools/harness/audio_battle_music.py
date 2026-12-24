#!/usr/bin/env python3
"""The battles' music (docs/design/play-audio.md, The battles' music), from the house state of script_commands.py: the
script of the woman there is replaced by one that gives a level 100 Turtwig and starts a battle, a wild one by 701 (793
for Giratina's Origin form) or a trainer's by 229, and the sequence players are read each few frames.
Checked: each wild species' music and each trainer class's, by the first trainer of the class; each class with music of
its own beside a second trainer, by 229 and by 672 with a partner; then, with the enemy's HP
held at 1, the Turtwig's at its most, its first move made Surf and A pressed, the victory's music of a case of each kind, and that the field's comes back after it.
Interpreter, about 10 min; `start` alone checks the battles' starts, `win` the victories; `all` every species (15 min).
Classes after `win` check only theirs.
usage: run.sh tools/harness/audio_battle_music.py ROM [start|win|all] [CLASS...]"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "re"))
import script_commands as sc  # noqa: E402
from audio_play import playing  # noqa: E402
from battle_force import BATTLER_SIZE, BATTLERS, ENEMY, battler  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from script_commands import words  # noqa: E402

TRAINERS, TRAINER_COUNT = "poketool/trainer/trdata.narc", 928
MUSIC, HP, MOVES, PP = range(1000, 1300), 0x4C, 0x0C, 0x2C
SURF, SURF_PP = 57, 15
WILD, WILD_WON, ORIGIN = 1116, 1127, 1201
SPECIES = {**dict.fromkeys((144, 145, 146, 479, 485, 486, 491), 1126), **dict.fromkeys((377, 378, 379), 1204),
		   **dict.fromkeys((480, 481, 482), 1118), **dict.fromkeys((483, 484), 1121), 487: 1201, 493: 1125}
ORDINARY = (1, 150, 243, 249, 384, 396, 488, 489, 490, 492)
CLASS, CLASS_WON = 1119, 1128
CLASSES = {**dict.fromkeys((0x3E, 0x40, *range(0x4A, 0x50)), 1117), 0x3F: 1124, **dict.fromkeys(range(0x41, 0x45), 1136),
		   0x45: 1122, **dict.fromkeys((0x48, 0x57, 0x58), 1134), **dict.fromkeys((0x49, 0x59), 1123), 0x56: 1120,
		   **dict.fromkeys((0x61, *range(0x63, 0x67)), 1202)}
CLASSES_WON = {0x3E: 1129, 0x41: 1133, 0x45: 1130, 0x48: 1131, 0x49: 1131, 0x56: 1132, 0x61: 1203, 0x3F: 1128, 0x02: 1128}
# The classes that keep their music against two trainers; the first trainer's counts
KEPT_WITH_TWO = (0x48, 0x49, 0x4F, 0x56, 0x57, 0x58, 0x59)
PARTNER, SECOND = 613, 14
GIFT = words(150, 387, 100, 0, 0x800D)  # level 100: no experience to show


def firsts(rom: bytes) -> dict:
	"""The first trainer of each class."""
	files = Rom(rom)
	records = Narc(files.file(next(i for i, p in files.names.items() if p == TRAINERS)))
	out = {}
	for trainer in range(1, TRAINER_COUNT):
		out.setdefault(records.member(trainer)[1], trainer)
	return out


class Bed:
	def __init__(self, path: str):
		self.nds = Nds(path, jit=False)
		self.state = self.nds.checkpoint("audio-battle-music", self.reach)

	@staticmethod
	def reach(nds: Nds) -> None:
		nds.load(str(sc.HOUSE))
		sc.keys(nds, sc.TO_HER)

	def play(self, script: bytes, limit: int, won: bool = False) -> list:
		"""The battle's music, or with `won` every music in turn until the field's comes back."""
		nds, done, order = self.nds, [], []
		nds.load(str(self.state))
		handler = sc.handler(nds, 73)

		def replace(a, n):
			if not done:
				done.append(nds.frame)
				nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

		nds.hook("exec", handler, replace)
		nds.hold("a")
		nds.run(4)
		nds.hold()
		for k in range(limit // 5):
			if won and order:
				if battler(nds, ENEMY)["hp"] > 1:
					nds.w16(BATTLERS + BATTLER_SIZE + HP, 1)
				nds.w16(BATTLERS + MOVES, SURF)
				nds.write(BATTLERS + PP, bytes([SURF_PP]))
				nds.w16(BATTLERS + HP, battler(nds, 0)["max_hp"])
				nds.hold(*(("a",) if k % 8 == 0 else ()))
			nds.run(5)
			on = [s for s, v in playing(nds) if s in MUSIC]
			battle = [s for s in on if s >= 1100]
			order += [s for s in battle if s not in order]
			if order and (not won or (on and not battle)):
				break
		nds.hook("exec", handler, None)
		return order + (on if won and not battle else [])


def main() -> int:
	what = sys.argv[2] if len(sys.argv) > 2 else ""
	bed = Bed(sys.argv[1])
	trainers = firsts(Path(sys.argv[1]).read_bytes())
	failed = False

	def claim(ok: bool, text: str) -> None:
		nonlocal failed
		failed = failed or not ok
		print("ok  " if ok else "FAIL", text, flush=True)

	def wild(species: int, command: int = 701) -> bytes:
		return GIFT + words(command, species, 30, 2)

	def trainer(number: int, party: int = 2) -> bytes:
		return GIFT * party + words(229, number, 0, 2)

	field = bed.play(words(2), 5) or [1004]
	if what != "win":
		for species in range(1, 494) if what == "all" else sorted({*SPECIES, *ORDINARY}):
			want = SPECIES.get(species, WILD)
			got = bed.play(wild(species), 300)
			claim(got == [want], f"wild {species}: {want}, heard {got}")
		got = bed.play(wild(487, 793), 300)
		claim(got == [ORIGIN], f"793's Giratina: {ORIGIN}, heard {got}")
		for number, first in sorted(trainers.items()):
			want = CLASSES.get(number, CLASS)
			got = bed.play(trainer(first), 300)
			claim(got == [want], f"class {number:#x}, trainer {first}: {want}, heard {got}")
		for number in sorted(CLASSES):
			want = CLASSES[number] if number in KEPT_WITH_TWO else CLASS
			for script in (words(229, trainers[number], SECOND, 2), words(672, PARTNER, trainers[number], SECOND, 2)):
				got = bed.play(GIFT * 2 + script, 3000)
				claim(got == [want], f"class {number:#x} first of two trainers: {want}, heard {got}")
		got = bed.play(GIFT * 2 + words(229, SECOND, trainers[0x56], 2), 3000)
		claim(got == [CLASS], f"class 0x56 second of two trainers: {CLASS}, heard {got}")
	if what in ("", "win"):
		for species in (396, 144, 377, 480, 483, 487, 493) if len(sys.argv) < 4 else ():
			got = bed.play(wild(species), 6000, won=True)
			want = [SPECIES.get(species, WILD), WILD_WON, *field]
			claim(got == want, f"wild {species} beaten: {want}, heard {got}")
		for number, music in CLASSES_WON.items():
			if len(sys.argv) > 3 and number not in [int(a, 0) for a in sys.argv[3:]]:
				continue
			got = bed.play(trainer(trainers[number], 1), 20000, won=True)  # one: no question of switching
			want = [CLASSES.get(number, CLASS), music, *field]
			claim(got == want, f"class {number:#x} beaten: {want}, heard {got}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
