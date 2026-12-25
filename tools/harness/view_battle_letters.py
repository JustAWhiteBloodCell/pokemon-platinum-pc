#!/usr/bin/env python3
"""When a battle line's letters come out at each text speed (docs/design/battle-view.md, Letters).

	run.sh view_battle_letters.py ROM [CASE...]     two cases at a time; about two minutes for each

view_battle_scene.py's battle with the scene OFF and the options word's text speed set. The player uses the first move,
and each frame from its line's reading the bottom rows of the top screen are drawn and their dark dots counted: a count
that changes is a letter. Checked: the frame of the first count, of the last letter before the next line, that every
change falls where the field's rule puts a letter, with one line break, and when the next line is read; in `held`, with
A held from frame 20, a letter each frame. Prints numbers only."""
import multiprocessing
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
import view_battle_scene as scene  # noqa: E402
from battle_force import BATTLE_RNG, STATES  # noqa: E402
from battle_turns import u16  # noqa: E402
from nds import SCREEN_W, Nds  # noqa: E402
from script_commands import patched, words  # noqa: E402

SPEED_BITS = 0xF
ROWS, COLUMNS = range(150, 188), (12, 244)   # inside the message box
DARK = (0x70, 0x70, 0x78)
SENT_OUT, SENDS_OUT = 972, 979   # the foe's trainer's line and the player's, as the battle opens
PRESS = 20


class Case(NamedTuple):
	speed: int      # as the options word has it
	each: int       # frames a letter
	last: int       # the last letter, from the first count's frame
	following: int  # the next line's reading, from there
	opening: int    # from the foe's trainer's line to the player's
	held: bool = False


CASES = {
	"slow": Case(0, 8, 150, 235, 244), "mid": Case(1, 4, 74, 155, 162), "fast": Case(2, 1, 17, 95, 162),
	"held": Case(1, 4, 34, 113, 162, held=True),
}


def ink(n: Nds) -> int:
	shot = n.screens()
	box = b"".join(shot[(y * SCREEN_W + COLUMNS[0]) * 3:(y * SCREEN_W + COLUMNS[1]) * 3] for y in ROWS)
	return sum(1 for i in range(0, len(box), 3) if all(box[i + c] < DARK[c] for c in range(3)))


def run(rom: str, name: str) -> bool:
	case = CASES[name]
	n = Nds(rom, jit=False)
	n.load(STATES / "two-wild-interp.dst")
	party = bytes(n.read(scene.BLOCK0 + scene.PARTY_SECTION, scene.PARTY_BYTES))

	def before(m: Nds) -> None:
		m.write(scene.BLOCK0 + scene.PARTY_SECTION, party)
		m.write(scene.OPTIONS, u16(m.u16(scene.OPTIONS) & ~SPEED_BITS | case.speed | scene.SCENE_OFF_BIT))

	patched(n, words(229, scene.TRAINER, 0, 0), before=before)
	log: list[tuple[int, int]] = []
	n.hook("exec", scene.MESSAGE_FETCH, lambda a, s: log.append((n.frame, n.register("r1"))))
	for _ in range(9000):
		n.run(1)
		if any(entry == scene.WHAT_WILL for _, entry in log):
			break
	read = {entry: frame for frame, entry in reversed(log)}
	opening = read[SENDS_OUT] - read[SENT_OUT]
	n.run(scene.MENU_SETTLES)
	n.w32(BATTLE_RNG, 0x12345678)
	for spot, after in ((scene.FIGHT, 40), (scene.FIRST_MOVE, 1)):
		n.touch(*spot)
		n.run(6)
		n.touch(None)
		n.run(after)
	line = len(log)
	while len(log) == line:
		n.run(1)
	start, shown, changes = n.frame, None, []
	while len(log) == line + 1 and n.frame < start + 400:
		n.hold(*(("a",) if case.held and n.frame - start >= PRESS else ()))
		n.run(1, render=1)
		if (now := ink(n)) != shown:
			changes.append(n.frame - start)
			shown = now
	first = changes[0]
	at = [f - first for f in changes[1:]]
	following = log[line + 1][0] - start - first
	# Each letter `each` after the one before, the second and the first after the line break a frame sooner.
	sooner = [(f + 1) % case.each for f in at if not case.held or f < PRESS]
	placed = case.each == 1 or sooner == sorted(sooner, key=lambda left: left != 0) and set(sooner) <= {0, case.each - 1}
	ok = placed and (at[-1], following, opening) == (case.last, case.following, case.opening)
	print(name, "ok" if ok else "DIFFERS", "last", at[-1], "next line", following, "opening", opening, "letters", *at, flush=True)
	n.close()
	return ok


def one(job: tuple[str, str]) -> bool:
	return run(*job)


def main() -> int:
	names = sys.argv[2:] or list(CASES)
	if len(sys.argv) < 2 or any(name not in CASES for name in names):
		print(__doc__)
		return 2
	with multiprocessing.Pool(2, maxtasksperchild=1) as pool:
		return 0 if all(pool.map(one, [(sys.argv[1], name) for name in names], chunksize=1)) else 1


if __name__ == "__main__":
	sys.exit(main())
