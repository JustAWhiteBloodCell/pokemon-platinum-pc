#!/usr/bin/env python3
"""The last battle's result after a catch and after running (script-commands/700-799.md, Command 700; O126), from
balls-wild-interp.dst (battle_turns.py state, a wild battle met in the field). Cases: a Master Ball thrown as
view_battle_throw.py throws one, and Run touched. Then A (the catch) or B (the run) is tapped every 32 frames until the
battle is over. Prints (frame, result, environment): each change of the battle's result (the low 6 bits of
the battle's word + 0x2420), environment -1; and each time the routine that copies a battle's result out as the battle
ends (RAM 0x02050B04, the explainer named it) runs, the battle setup's result word (the u32 at [[r0 + 0x10] + 0x14])
and the word at [r0], the event environment to copy it to (0 for a battle met in the field). With SHOTS, a folder,
both screens at each case's end as ended-N.png. Seen: the result 4 after the catch (A taps through the Pokédex page)
and 5 after Run, each then 32 about 25 frames on; 0x02050B04 did not run in either. Interpreter; about 4 minutes.

	view_battle_caught.py ROM [SHOTS]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG  # noqa: E402
from battle_turns import BAG_BUTTON, BALL_AT, BALL_POCKET, BALLS, RUN_BUTTON, USE_BUTTON  # noqa: E402
from nds import ROOT, Nds, write_png  # noqa: E402

RESULT_COPY = 0x02050B04
BATTLE = BATTLE_RNG - 0x2448  # the battle's own state (battle.md, the AI's work area)
OUTCOME = BATTLE + 0x2420  # its low 6 bits the battle's result (the explainer's reading)
OUTCOME_BITS = 0x3F
SETUP, SETUP_RESULT = 0x10, 0x14
MASTER_BALL, SEED = 1, 0
SETTLE, TOUCH_FRAMES, TOUCH_WAIT, TAP_EVERY, TAPS = 120, 8, 60, 30, 100


def ended(n: Nds, touches: list[tuple[int, int]], key: str) -> list[tuple[int, int, int]]:
	n.load(ROOT / ".harness" / "states" / BALLS)
	seen = []

	def copy(a: int, s: int) -> None:
		r0 = n.register("r0")
		seen.append((n.frame, n.u32(n.u32(r0 + SETUP) + SETUP_RESULT), n.u32(r0)))

	n.hook("exec", RESULT_COPY, copy)
	n.run(SETTLE)
	n.w32(BATTLE_RNG, SEED)
	word = [n.u32(OUTCOME) & OUTCOME_BITS]
	seen.append((0, word[0], -1))

	def frames(count: int, key: str | None = None, touch: tuple[int, int] | None = None, held: int = 2) -> None:
		for f in range(count):
			n.hold(*([key] if key and f < held else []))
			if touch:
				n.touch(*touch) if f < TOUCH_FRAMES else n.touch(None)
			n.run(1)
			if n.u32(OUTCOME) & OUTCOME_BITS != word[0]:
				word[0] = n.u32(OUTCOME) & OUTCOME_BITS
				seen.append((n.frame, word[0], -1))

	for at in touches:
		frames(TOUCH_FRAMES + TOUCH_WAIT, touch=at)
	for _ in range(TAPS):
		if any(env >= 0 for _, _, env in seen):
			break
		frames(TAP_EVERY + 2, key)
	n.hook("exec", RESULT_COPY, None)
	if len(sys.argv) > 2:
		n.run(1, render=1)
		shot = Path(sys.argv[2]) / f"ended-{len(touches)}.png"
		write_png(shot, 256, 384, bytes(n.screens()[:256 * 384 * 3]))
	return seen


def main() -> int:
	n = Nds(sys.argv[1], jit=False)
	throw = [BAG_BUTTON, BALL_POCKET, BALL_AT[MASTER_BALL], USE_BUTTON]
	print("caught (frame, result, environment):", ended(n, throw, "a"), flush=True)
	print("ran (frame, result, environment):", ended(n, [RUN_BUTTON], "b"), flush=True)
	return 0


if __name__ == "__main__":
	sys.exit(main())
