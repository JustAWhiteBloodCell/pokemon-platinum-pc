#!/usr/bin/env python3
"""How a trainer's next Pokémon comes in (docs/design/battle-view.md, The next Pokémon): single battles begun by 229 in
audio_battle_music.py's state, the player's level 100 Pokémon beating one of the foe's after the other. From each line
that says who fell (32) to the menu: when the battle's record is the next one's, the row's sound and what its six balls
show, line 972, the ball's opening, and that no Pokémon or HP box stands at the foe's place before it. No key pressed.
Interpreter, about 4 min for all. usage: run.sh tools/harness/view_battle_next.py ROM [CASE...]"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import view_battle_lines as v  # noqa: E402
from audio_battle_music import ENEMY, Bed  # noqa: E402
from audio_play import playing  # noqa: E402
from battle_force import battler  # noqa: E402
from script_commands import TRAINER_TEXT, words  # noqa: E402

FALLEN, SENT_OUT = 32, 972
ROW, OPENS = 0x711, 0x706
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


def ball(picture: bytes, n: int) -> str:
	left, half = FIRST_BALL - EACH * n - 4, range(TOP_HALF - 3, TOP_HALF + 2)
	dots = [picture[3 * (y * W + x):3 * (y * W + x) + 3] for y in half for x in range(left, left + 8)]
	red, gray = sum(d[0] > d[1] + 60 for d in dots), sum(max(d) < 175 for d in dots)
	return "W" if red > 8 else "F" if gray > 16 else "-"


def part(picture: bytes, place: tuple) -> bytes:
	return b"".join(picture[3 * (y * W + x):3 * (y * W + x) + 3] for y in place[1] for x in place[0])


def fall(b, bed: Bed) -> dict:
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
	return out


def main() -> None:
	bed, wrong = Bed(sys.argv[1]), []
	for name in sys.argv[2:] or CASES:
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
			got = fall(b, bed)
			spans = [got.get(to, 0) - got.get(of, 0) for of, to in (("row", "line"), ("line", "opens"), ("opens", "menu"))]
			same = got.get("balls") == balls and not got["early"] and all(
				t is None or abs(t - s) <= NEAR for t, s in zip(times, spans))
			print(f"== {name} {k + 1}: {'ok' if same else 'DIFFERS'} balls {got.get('balls')} spans {spans} "
				  f"early {got['early'][:6]}", flush=True)
			if not same:
				wrong.append(f"{name} {k + 1}")
		for hook in (handler, v.FETCH, TRAINER_TEXT):
			n.hook("exec", hook, None)
	print("== all ok" if not wrong else f"== wrong: {', '.join(wrong)}")
	sys.exit(bool(wrong))


if __name__ == "__main__":
	main()
