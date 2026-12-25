#!/usr/bin/env python3
"""How a trainer's next Pokémon comes in (docs/design/battle-view.md, The next Pokémon): single battles begun by 229 in
audio_battle_music.py's state, the player's level 100 Pokémon beating one of the foe's after the other. From each line
that says who fell (32) to the menu: when the battle's record is the next one's, the row's sound and what its six balls
show, line 972, the ball's opening, the cry at its species' delay after it, and that no Pokémon or HP box stands at the foe's place before it. No key pressed.
In a double battle (In a double battle): two trainers' next ones after one or both fall, and a member of the player's
sent in beside a foe's next: the order, the frames from each step to the one before it, and what each row shows.
Interpreter, about 10 min for all. usage: run.sh tools/harness/view_battle_next.py ROM [CASE...]"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import view_battle_lines as v  # noqa: E402
import battle_doubles as d  # noqa: E402
from audio_battle_music import BATTLERS, BATTLER_SIZE, ENEMY, GIFT, HP, MOVES, PP, Bed  # noqa: E402
from audio_play import playing  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from battle_force import MOVE_IDS, MOVE_SLOTS, battler  # noqa: E402
from battle_turns import AI_FLAGS_AT, TRAINER_ITEMS  # noqa: E402
from script_commands import TRAINER_TEXT, words  # noqa: E402
from view_battle_cry import BACK, FRONT, RECORD, STARTS_CRY  # noqa: E402

FALLEN, SENT_OUT = 32, 972
ROW, OPENS = 0x711, 0x706
FAINT_CRY = 5  # the mode of a cry in r0
W, H = 256, 192
FIRST_BALL, EACH, TOP_HALF = 94, 16, 47  # the row at rest: ball n's middle at 94 - 16 n; a line in the balls' upper half
PLACE, BOX = (range(160, 224, 4), range(20, 74, 4)), (range(0, 118, 4), range(18, 38, 4))
ROW_STANDS = 22  # frames from its sound
# Per case: the trainer; for each fall the row (W well, F fallen, - empty) and the frames from the row's sound to line
# 972, from it to the ball's opening, and from that to the menu (None: not checked, as this trainer speaks).
CASES = {
	"one": (4, [("WF----", 24, 228, 86)]),
	"several": (261, [("WWFWW-", 24, 240, None), ("WFFWW-", 24, 228, None)]),
}
NEAR = 3
OPEN_TO_CRY = {True: 19, False: 20}  # frames from the ball's opening to a cry with no delay, a foe's and the player's side's
# A double battle's: what happens until the menu, each with the frames since what was before it, a row with its balls.
ROWS_UP = {1: 36, 3: 0}  # by foe, the dots its row is above a single battle's
SWIFT, SPLASH = 129, 150
OWN_LINE, MEMBERS = 979, 16  # lines read: the player's or a partner's next one, and the party screen
PAIR = (201, 261)  # trainers with three and five Pokémon
# The foes' HP at each turn's start. The second foe outlives its first turn at 1 HP, which is not looked at (None).
PAIR_TURNS = {
	"pair, the first's": ((1, 1000), [("row WFWWWW", None), ("line", 24), ("opens", 233), ("menu", 91)]),
	"pair, the second's first": ((1000, 1), None),
	"pair, both": ((1, 1), [("row WFFFWW", None), ("line", 24), ("opens", 241), ("row WFFWWF", 114), ("line", 26),
							("opens", 241), ("menu", None)]),  # its ability has a line first
}
# From battle_doubles.py's state of two trainers: which of the player's two falls beside foe 1.
BESIDE = {
	"the player's second and a foe": (2, [("row WFWW--", None), ("line", 24), ("opens", 233), ("own line", 78), ("opens", 126),
										  ("menu", 113)]),
	"the player's first and a foe": (0, [("own line", None), ("opens", 126), ("row WFWW--", 102), ("line", 26), ("opens", 233),
										 ("menu", 89)]),
}


def ball(picture: bytes, n: int, up: int = 0) -> str:
	left, half = FIRST_BALL - EACH * n - 4, range(TOP_HALF - 3 - up, TOP_HALF + 2 - up)
	dots = [picture[3 * (y * W + x):3 * (y * W + x) + 3] for y in half for x in range(left, left + 8)]
	red, gray = sum(d[0] > d[1] + 60 for d in dots), sum(max(d) < 175 for d in dots)
	return "W" if red > 8 else "F" if gray > 16 else "-"


def part(picture: bytes, place: tuple) -> bytes:
	return b"".join(picture[3 * (y * W + x):3 * (y * W + x) + 3] for y in place[1] for x in place[0])


def fall(b, bed: Bed, waits) -> dict:
	"""From the line that says who fell to the menu: the frames of what happens, and what the row shows."""
	n, seen = b.nds, len(b.log)
	fell = lambda: next((f for f, e in b.log[seen:] if e == FALLEN), None)  # noqa: E731
	for k in range(4000):
		if fell():
			break
		if b.armed and 0 < battler(n, 0)["pp"][0] < v.FULL_PP:
			b.used = True
		n.hold(*(("a",) if k % 8 == 0 else ()))
		n.run(5)
	n.hold()
	zero, seen, was = fell(), len(b.log), battler(n, ENEMY)["species"]
	cries = []
	n.hook("exec", STARTS_CRY, lambda a, s: cries.append((n.frame, n.register("r1"), n.register("r0"))))
	out, empty, heard = {"early": []}, None, {q for q, _ in playing(n)}
	while n.frame < zero + 2500 and "menu" not in out:
		n.run(1, render=1)
		f, now = n.frame, {q for q, _ in playing(n)}
		picture = n.screens()[:W * H * 3]
		if battler(n, ENEMY)["species"] != was and "next" not in out:
			out["next"], empty = f, [part(picture, p) for p in (PLACE, BOX)]
		if "next" in out:
			for name, q in (("row", ROW), ("opens", OPENS)):
				if q in now - heard:
					out.setdefault(name, f)
			for name, entry in (("line", SENT_OUT), ("menu", v.MENU)):
				at = next((g for g, e in b.log[seen:] if e == entry), None)
				if at:
					out[name] = at
			if "opens" not in out and part(picture, BOX) != empty[1]:
				out["early"].append(f - zero)
		if out.get("row") == f - ROW_STANDS:
			out["balls"] = "".join(ball(picture, k) for k in range(6))
		heard = now
	n.hook("exec", STARTS_CRY, None)
	out["cry"] = opens(cries, out.get("opens", 0), True, waits) == "opens"
	return out


def cry_waits(rom: str):
	"""The frames before the cry of a species, from the front or not (view_battle_cry.py)."""
	files = Rom(Path(rom).read_bytes())
	at = next(k for k, name in files.names.items() if name == "poketool/poke_edit/pl_poke_data.narc")
	records = Narc(files.file(at)).member(0)
	return lambda species, front: max(0, 2 * records[RECORD * species + (FRONT if front else BACK)] - 1)


def opens(cries: list, frame: int, foe: bool, waits) -> str:
	"""The step's name for a ball that opened on `frame`: another when its Pokémon's cry was not at its own delay."""
	cry = next(((f, s) for f, s, mode in cries if f > frame and mode != FAINT_CRY), None)
	late = cry and cry[0] - frame - OPEN_TO_CRY[foe] - waits(cry[1], foe)
	return "opens" if cry and abs(late) <= NEAR else f"opens, its cry {late} late"


def comers(n, log: list, waits, member=None) -> list:
	"""From the first Pokémon that falls to the menu: the steps of who comes in. `member` picks the player's."""
	cries = []
	n.hook("exec", STARTS_CRY, lambda a, s: cries.append((n.frame, n.register("r1"), n.register("r0"))))
	down = lambda b: n.u16(BATTLERS + BATTLER_SIZE * b + HP) == 0  # noqa: E731
	names = {SENT_OUT: "line", OWN_LINE: "own line", v.MENU: "menu"}
	end, steps, heard, rows, seen, picked = n.frame + 9000, [], {q for q, _ in playing(n)}, [], len(log), False
	while n.frame < end and not (steps and steps[-1][0] == "menu"):
		if member and not picked and any(e == MEMBERS and n.frame > f + 80 for f, e in log[seen:]) and not n.frame % 8:
			picked = True
			member()
		n.run(1, render=1 if rows and rows[-1] is None else 0)
		now = {q for q, _ in playing(n)}
		if ROW in now - heard:
			steps.append(["row", n.frame])
			rows.append(None)
		if OPENS in now - heard:
			steps.append(["opens", n.frame])
		heard = now
		if rows and rows[-1] is None and n.frame - next(f for w, f in reversed(steps) if w == "row") >= ROW_STANDS:
			picture = n.screens()[:W * H * 3]
			by_foe = {foe: "".join(ball(picture, k, up) for k in range(6)) for foe, up in ROWS_UP.items()}
			rows[-1] = by_foe[3] if down(1) is False and len(rows) > 1 else by_foe[1]
		steps += [[names[e], f] for f, e in log[seen:] if e in names and [names[e], f] not in steps]
		steps.sort(key=lambda s: s[1])
	n.hook("exec", STARTS_CRY, None)
	for k, step in enumerate(steps):
		if step[0] == "opens":
			step[0] = opens(cries, step[1], steps[k - 1][0] == "line", waits)
	shown = iter(rows)
	return [(f"row {next(shown)}" if w == "row" else w, f - steps[k - 1][1] if k else None) for k, (w, f) in enumerate(steps)]


def matches(name: str, got: list, want: list) -> bool:
	same = [w for w, _ in got] == [w for w, _ in want] and all(b is None or abs(a - b) <= NEAR for (_, a), (_, b) in zip(got, want))
	print(f"== {name}: {'ok' if same else 'DIFFERS'} {got}", flush=True)
	return same


def pair(bed: Bed, waits) -> list:
	"""Two trainers against two level 100 Pokémon that use Swift, the foes Splash."""
	n, log, started = bed.nds, [], []
	n.load(str(bed.state))

	def replace(a, s):
		if not started:
			started.append(n.frame)
			n.write(n.u32(n.register("r0") + 8) + 2, GIFT * 2 + words(229, *PAIR, 2))
	handler = v.sc.handler(n, 73)
	n.hook("exec", handler, replace)
	n.hook("exec", v.FETCH, lambda a, s: log.append((n.frame, n.register("r1"))))

	def splash() -> None:
		for b in (1, 3):
			at = BATTLERS + BATTLER_SIZE * b
			for k in range(4):
				n.w16(at + MOVES + 2 * k, SPLASH)
			n.write(at + PP, bytes([v.FULL_PP] * 4))
			n.w16(MOVE_SLOTS + 2 * b, 0)
			n.w16(MOVE_IDS + 2 * b, SPLASH)

	def until(entry: int, wait: int) -> None:
		begun, seen = n.frame, len(log)
		while n.frame < begun + 6000 and not any(e == entry and n.frame > f + wait for f, e in log[seen:]):
			n.hold(*(("a",) if (n.frame - begun) % 40 < 4 else ()))
			if entry != v.MENU:
				splash()
			n.run(1)
		n.hold()
	until(v.MENU, 40)
	wrong = []
	for name, (foes, want) in PAIR_TURNS.items():
		n.write(n.u32(AI_FLAGS_AT[0]) + TRAINER_ITEMS, bytes(8))
		for b in range(4):
			at = BATTLERS + BATTLER_SIZE * b
			if b % 2 == 0:
				for k in range(4):
					n.w16(at + MOVES + 2 * k, SWIFT)
				n.write(at + PP, bytes([v.FULL_PP] * 4))
			n.w16(at + HP, foes[b // 2] if b % 2 else battler(n, b)["max_hp"])
			if b % 2:
				n.w16(at + v.MAX_HP, 1000)
		until(3 * SWIFT, 0)
		if want is None:
			until(v.MENU, 0)
		elif not matches(name, comers(n, log, waits), want):
			wrong.append(name)
		n.run(40)
	for hook in (handler, v.FETCH):
		n.hook("exec", hook, None)
	return wrong


def beside(bed: Bed, name: str, waits) -> bool:
	n, log = bed.nds, []
	falls, want = BESIDE[name]
	case = d.CASES["pair-mine0"]
	n.load(d.STATES / d.STATEP)
	edits = {**case.edits, **{key: data for b in range(4) for key, data in d.moves(b, SWIFT).items()}, (1, d.HP): d.u16(1),
			 (1, d.LEVEL): bytes([2]), (3, d.HP): d.u16(200), (2, d.HP): d.u16(30), (falls, d.HP): d.u16(1)}
	for (b, offset), data in edits.items():
		n.write(d.BATTLERS + d.BATTLER_SIZE * b + offset, data)
	d.MULTI = False
	d.party_match(n, 2, slot=2)
	for b in (0, 2):
		d.party_match(n, b)
	n.w32(d.BATTLE_RNG, case.seed)
	n.hook("exec", v.FETCH, lambda a, s: log.append((n.frame, n.register("r1"))))
	begun = n.frame
	while n.frame < begun + 3000 and all(n.u16(BATTLERS + BATTLER_SIZE * b + HP) for b in range(4)):
		n.hold(*(("a",) if (n.frame - begun) % 60 < 4 else ()))
		n.run(1)
	n.hold()

	def member() -> None:
		for spot in (d.THIRD_PANEL, d.SHIFT):
			n.touch(*spot)
			n.run(4)
			n.touch(None)
			n.run(60 if spot == d.THIRD_PANEL else 0)
	got = comers(n, log, waits, member)
	n.hook("exec", v.FETCH, None)
	return matches(name, got, want)


def main() -> None:
	bed, wrong, waits = Bed(sys.argv[1]), [], cry_waits(sys.argv[1])
	cases = sys.argv[2:] or [*CASES, "pair", *BESIDE]
	for name in cases:
		if name == "pair":
			wrong += pair(bed, waits)
			continue
		if name in BESIDE:
			wrong += [] if beside(bed, name, waits) else [name]
			continue
		trainer, falls = CASES[name]
		b, n, started = v.Battle(bed, trainer, [v.KILL] * len(falls) + [v.IDLE]), bed.nds, []
		n.load(str(b.state))

		def replace(a, s):
			if not started:
				started.append(n.frame)
				n.write(n.u32(n.register("r0") + 8) + 2, v.GIFT + words(229, trainer, 0, 2))
		handler = v.sc.handler(n, 73)
		n.hook("exec", handler, replace)
		n.hook("exec", v.FETCH, lambda a, s: b.fetched(n.register("r1")))
		n.hook("exec", TRAINER_TEXT, lambda a, s: b.said(n.register("r0"), n.register("r1")))
		n.hold("a")
		n.run(4)
		for k, (balls, *times) in enumerate(falls):
			got = fall(b, bed, waits)
			spans = [got.get(to, 0) - got.get(of, 0) for of, to in (("row", "line"), ("line", "opens"), ("opens", "menu"))]
			same = got.get("balls") == balls and not got["early"] and got["cry"] and all(
				t is None or abs(t - s) <= NEAR for t, s in zip(times, spans))
			print(f"== {name} {k + 1}: {'ok' if same else 'DIFFERS'} balls {got.get('balls')} spans {spans} "
				  f"early {got['early'][:6]} cry {got['cry']}", flush=True)
			if not same:
				wrong.append(f"{name} {k + 1}")
		for hook in (handler, v.FETCH, TRAINER_TEXT):
			n.hook("exec", hook, None)
	print("== all ok" if not wrong else f"== wrong: {', '.join(wrong)}")
	sys.exit(bool(wrong))


if __name__ == "__main__":
	main()
