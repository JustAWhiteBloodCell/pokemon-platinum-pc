#!/usr/bin/env python3
"""How a double battle opens (docs/design/battle-view.md, Opening, In a double battle): battles begun by 229 from the
test-bed script against two trainers and against one of battle kind 2, the player's two Pokémon given. Checked by frame
from the battle's first call: the rows' sounds; from each side's line, its two balls' opening, both cries, each after its
species' delay (view_battle_cry.py), and the lines of the HP boxes; the menu, by the animations; and the foes' balls' sounds, which follow the player's
row, and what the foes' row shows: one trainer's party from the first place on, two trainers' in three places each, the
second's from the fourth on. The sounds and the row in three single battles too. Interpreter, about 7 min. usage: run.sh tools/harness/view_battle_double_opening.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
import view_battle_cry as vc  # noqa: E402
import view_battle_entrance as ve  # noqa: E402
import view_battle_lines as v  # noqa: E402
import view_battle_opening as vo  # noqa: E402
from battle_force import BATTLER_SIZE, BATTLERS  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

CHALLENGE, SENT, GO, BOX = {2: 992, 1: 969}, {2: 991, 1: 973}, 978, 964  # by the number of trainers
ROW, WELL, EMPTY, OPENS = 0x711, 0x712, 0x713, 0x706
# The player's Pokémon, and the trainers.
CASES = (((387, 41), (201, 204)), ((403, 66), (112, 0)), ((66, 415), (1, 2)), ((393, 25), (15, 0)), ((387, 41, 403), (1, 24)),
         ((387, 41), (4, 261)), ((387, 41), (36, 13)))
# Single battles, for the row and its sounds only.
SINGLE = (((387,), (18, 0)), ((387, 41, 403), (1, 0)), ((387, 41, 403, 66), (4, 0)))
# Frames from the line of a side to its first ball's opening, from that to the second's, from the ball to the cry of each
# with no delay, and to the boxes' lines from the ball named by its place.
SIDES = {"foes'": {"opens": 48, "second": 25, "cries": (18, 18), "box": (1, 44)},
         "player's": {"opens": 98, "second": 25, "cries": (22, 19), "box": (0, 4)}}
NEAR = 2
# From the player's line to the menu, less the first one's animation and the second's (view_battle_entrance.py).
TO_MENU, NEAR_MENU = (171, 192), 7
# The foes' row stands this long after its sound. A Poké Ball is red at the top of its place, an empty place is not; the
# first place is the right one.
ROW_STANDS, PLACES_Y, PLACES_X, PLACE_EACH = 120, 45, (93, 77, 61, 45, 29, 13), 3
SCREEN_WIDTH, PARTY_SIZE = 256, 3  # the party's size in a trainer's record


def balls_shown(nds: Nds) -> list[bool]:
	screen = nds.screens()
	red, green = ([screen[(PLACES_Y * SCREEN_WIDTH + x) * 3 + part] for x in PLACES_X] for part in (0, 1))
	return [r > g + 64 for r, g in zip(red, green)]


def balls_due(sizes: list[int]) -> list[bool]:
	each = PLACE_EACH if len(sizes) == 2 else len(PLACES_X)
	return [place < size for size in sizes for place in range(each)]


def main() -> int:
	rom = Rom(Path(sys.argv[1]).read_bytes())
	at = {name: k for k, name in rom.names.items()}
	records = Narc(rom.file(at["poketool/poke_edit/pl_poke_data.narc"])).member(0)
	trainers_of = Narc(rom.file(at["poketool/trainer/trdata.narc"]))
	nds, wrong = Nds(sys.argv[1], jit=False), 0

	def check(what: str, got, want, near: int = 0) -> None:
		nonlocal wrong
		same = len(got) == len(want) and all(abs(a - b) <= near for a, b in zip(got, want))
		wrong += not same
		print(f"   {'ok' if same else 'DIFFERS'} {what} {list(got)}" + ("" if same else f", predicted {list(want)}"), flush=True)

	for own, foes in CASES + SINGLE:
		log = []

		def hooks(n):
			see = lambda what, read: lambda _a, _s: log.append((n.frame, what, read()))  # noqa: E731
			n.hook("exec", v.FETCH, see("line", lambda: n.register("r1")))
			n.hook("exec", vc.STARTS_CRY, see("cry", lambda: n.register("r1")))
			for address in vo.SOUNDS:
				n.hook("exec", address, see("sound", lambda: n.register("r0")))
			for address in vo.OPENING:
				n.hook("exec", address, see("opening", lambda: 0))
		given = [word for species in own for word in (vc.GIVE, species, 100, 0, 0x800D)]
		sc.patched(nds, sc.words(*given, vc.TRAINER, *foes, 0), before=hooks)
		end, row = nds.frame + 3500, None
		while nds.frame < end and not any(w == "line" and x == v.MENU for _, w, x in log):
			nds.run(1)
			if row is None and any(w == "sound" and x == ROW and nds.frame >= f + ROW_STANDS for f, w, x in log):
				nds.run(6, render=6)
				row = balls_shown(nds)
		for hook in (v.FETCH, vc.STARTS_CRY, *vo.SOUNDS, *vo.OPENING):
			nds.hook("exec", hook, None)
		start = next((f for f, w, _ in log if w == "opening"), None)
		print(f"== {own} against {foes}", flush=True)
		if start is None:
			print("   DIFFERS no battle", flush=True)
			wrong += 1
			continue
		# A sound's two routines may both be passed on a frame: once is enough.
		seen = lambda what, number=None, after=0: list(dict.fromkeys(  # noqa: E731
			f - start for f, w, x in log if w == what and number in (None, x) and f - start >= after))
		trainers = 2 if foes[1] else 1
		check("the rows' sound", seen("sound", ROW)[:1], [97], 1)  # one battle of the first seven had 98
		check("the challenge after it", [f - seen("sound", ROW)[0] for f in seen("line", CHALLENGE[trainers])[:1]], [3])
		check("Pokémon and empty places heard", [len(seen("sound", WELL)), len(seen("sound", EMPTY))], [2 * len(own), 12 - 2 * len(own)])
		due = balls_due([trainers_of.member(foe)[PARTY_SIZE] for foe in foes if foe])
		check("the foes' row, by place", row or [], due)
		if (own, foes) in SINGLE:
			continue
		species = [nds.u16(BATTLERS + BATTLER_SIZE * b) for b in range(4)]
		for name, line, battlers, byte in (("foes'", SENT[trainers], (1, 3), vc.FRONT), ("player's", GO, (0, 2), vc.BACK)):
			side = SIDES[name]
			said = seen("line", line)[0]
			balls = seen("sound", OPENS, said)[:2]
			check(f"the {name} balls open", [f - said for f in balls], [side["opens"], side["opens"] + side["second"]])
			if len(balls) != 2:
				continue
			waits = [max(0, 2 * records[vc.RECORD * species[b] + byte] - 1) for b in battlers]
			due = sorted(ball + cry + late for ball, cry, late in zip(balls, side["cries"], waits))
			check(f"the {name} cries", seen("cry", None, said)[:2], due, NEAR)
			place, later = side["box"]
			if line == GO:
				lasts = [ve.lasts(records[vc.RECORD * species[b] + byte:]) for b in battlers]
				check("the menu", [seen("line", v.MENU, said)[0] - said], [max(a + b for a, b in zip(TO_MENU, lasts))], NEAR_MENU)
			check(f"the {name} boxes", seen("line", BOX, said)[:1], [balls[place] + later], 1)
	print("== all ok" if not wrong else f"== {wrong} wrong")
	return bool(wrong)


if __name__ == "__main__":
	sys.exit(main())
