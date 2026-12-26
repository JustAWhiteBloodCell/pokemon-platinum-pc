#!/usr/bin/env python3
"""What a multi battle shows as a trainer switches out before a turn's moves (docs/design/battle-view.md, In a double
battle): the partner's, from battle_doubles.py's barry-out case; the second foe's, from its veilstone battle with the
player slowest and Brick Break at that foe, whose trainer has a member that resists it; the first foe's, whose moves touch
neither opponent there and its next one's do; and foe 3 and the partner in one turn, either one the faster. Plays on, A
pressed, to the first turn with a switch, then with no key to its moves. Checked: the lines and the balls' and the row's sounds in their order,
and the frames from each to the one before it. Interpreter, about 6 min for all.
usage: run.sh tools/harness/view_battle_trainer_switch.py ROM [partner|foe|first|foe-partner|partner-foe]"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_doubles as d  # noqa: E402
from audio_play import playing  # noqa: E402
from nds import Nds  # noqa: E402

FETCH, MENU, TURN_BEGINS = 0x0200B1EC, 921, 0x0224C6D5
ROW, BALL = 0x711, 0x706
MUD_SLAP, MUD_SHOT = 189, 341
BRICK_BREAK, SPLASH, TACKLE, PSYCHIC, GHOST, FLYING, SPEED = 280, 150, 33, 14, 7, 2, 0x06
STANDS = {(b, f): d.u16(900) for b in (1, 2, 3) for f in (d.HP, d.MAX_HP)}


def both(partner: int, foe: int) -> dict:
	"""Foe 1's Brick Break at the partner and the player's at foe 3, each after its target has acted, at these speeds."""
	return {**d.moves(0, BRICK_BREAK), (0, d.TYPES): bytes([PSYCHIC, GHOST]), **d.moves(1, BRICK_BREAK), **d.moves(2, SPLASH),
			**d.moves(3, TACKLE), **{(b, SPEED): d.u16(v) for b, v in enumerate((1, 200, partner, foe))}, **STANDS}


# Per case: the recorded case it starts from, what is added to that one's seed, what it writes besides, the battler that
# switches, and the steps with the frames since the one before.
CASES = {
	"partner": ("barry-out-after2", 0, {}, 2, [("line 985", None), ("ball", 91), ("line 979", 95), ("ball", 134)]),
	"foe": ("veilstone0", 0, {**d.moves(0, BRICK_BREAK), (0, d.TYPES): bytes([PSYCHIC, GHOST]), (0, SPEED): d.u16(1),
						   **d.moves(1, TACKLE), **d.moves(2, SPLASH), **d.moves(3, TACKLE), **STANDS}, 3,
			[("line 989", None), ("ball", 129), ("row", 86), ("line 972", 24), ("ball", 229)]),
	"first": ("veilstone0", 0, {**d.moves(0, SPLASH), **d.moves(1, MUD_SLAP, MUD_SHOT), **d.moves(2, SPLASH), **d.moves(3, TACKLE),
								**{(b, d.TYPES): bytes([FLYING, FLYING]) for b in (0, 2)}, **STANDS}, 1,
			  [("line 989", None), ("ball", 129), ("row", 86), ("line 972", 24), ("ball", 221)]),
	"foe-partner": ("veilstone0", 4, both(300, 400), 3,
					[("line 989", None), ("ball", 129), ("row", 86), ("line 972", 24), ("ball", 229), ("line 964", 26),
					 ("line 985", 67), ("ball", 92), ("line 979", 95), ("ball", 126)]),
	"partner-foe": ("veilstone0", 4, both(400, 300), 2,
					[("line 985", None), ("ball", 91), ("line 979", 95), ("ball", 126), ("line 964", 8),
					 ("line 989", 116), ("ball", 129), ("row", 86), ("line 972", 24), ("ball", 229)]),
}
NEAR, TURNS = 3, 8


def species(n, b: int) -> int:
	return n.u16(d.BATTLERS + d.BATTLER_SIZE * b)


def turn(n, began: list, lines: list) -> list:
	"""Chooses with A, then the turn's steps until the menu, no key pressed."""
	had, end = len(began), n.frame + 4000
	while len(began) == had and n.frame < end:
		n.hold(*(("a",) if (end - n.frame) % 60 < 4 else ()))
		n.run(1)
	n.hold()
	steps, heard, seen, end = [], {q for q, _ in playing(n)}, len(lines), n.frame + 4000
	while n.frame < end and not any(e == MENU for _, e in lines[seen:]):
		n.run(1)
		now = {q for q, _ in playing(n)}
		steps += [(n.frame, name) for name, q in (("ball", BALL), ("row", ROW)) if q in now - heard]
		heard = now
	return sorted(steps + [(f, f"line {e}") for f, e in lines[seen:]])


def one(n, name: str) -> bool:
	start, seed, edits, who, want = CASES[name]
	case, began, lines = d.CASES[start], [], []
	n.load(d.STATES / (d.STATEB if case.barry else d.fight_state(case.fight)))
	for (b, offset), data in {**case.edits, **edits}.items():
		n.write(d.BATTLERS + d.BATTLER_SIZE * b + offset, data)
	d.party_match(n, 0, whole=case.whole_hp)
	n.w32(d.BATTLE_RNG, case.seed + seed)
	n.hook("write", d.BATTLE_RNG, lambda a, s: began.append(n.frame) if n.register("r14") == TURN_BEGINS else None, size=4)
	n.hook("exec", FETCH, lambda a, s: lines.append((n.frame, n.register("r1"))))
	got, first = [], species(n, who)
	for _ in range(TURNS):
		steps = turn(n, began, lines)
		if species(n, who) != first and steps:
			got = [(w, f - steps[k - 1][0] if k else None) for k, (f, w) in enumerate(steps)][:len(want)]
			break
	n.hook("write", d.BATTLE_RNG, None)
	n.hook("exec", FETCH, None)
	same = [w for w, _ in got] == [w for w, _ in want] and all(b is None or abs(a - b) <= NEAR
															   for (_, a), (_, b) in zip(got, want))
	print(f"== {name}: {'ok' if same else 'DIFFERS'} {got}", flush=True)
	return same


def main() -> None:
	d.MULTI = True
	n = Nds(sys.argv[1], jit=False)
	wrong = [name for name in sys.argv[2:] or CASES if not one(n, name)]
	print("== all ok" if not wrong else f"== wrong: {', '.join(wrong)}")
	sys.exit(bool(wrong))


if __name__ == "__main__":
	main()
