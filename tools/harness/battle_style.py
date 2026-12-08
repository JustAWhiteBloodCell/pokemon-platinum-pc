#!/usr/bin/env python3
"""The battle style's question after a trainer sends in its next Pokémon (docs/re/battle.md, Battle style).

	run.sh battle_style.py ROM STYLE ANSWER     STYLE shift or set; ANSWER yes, no or none

From two-wild-interp.dst, command 229 starts a battle with trainer 195 (two Pokémon), the save's party of two kept,
the options word's bit 6 set for SET or cleared for SHIFT. The trainer's first Pokémon is put at 1 HP and the player's
Turtwig at 200 HP, and the battle generator is pinned. A is pressed 6 frames in every 60 until the foe faints, then B
until command 175 (the question) runs; with SET it never runs, and the run reports that after 4,000 frames. For
yes, the player touches Switch Pokémon (128, 50), the second member (190, 40) and SHIFT (128, 90); for no, Keep
battling (128, 140). Then 1,500 frames with no input. Prints the frame of the question, the draws from the pinned
value at the question and at the end, and the player's battler's HP, which tells the two Turtwigs apart (202 and 23).
Interpreter; about two minutes."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE, STATES  # noqa: E402
from battle_turns import HP, MAX_HP, u16  # noqa: E402
from nds import Nds, lcg_draws  # noqa: E402
from script_commands import patched, words  # noqa: E402

BLOCK0 = 0x0227E1B0
PARTY_SECTION, PARTY_BYTES = 0x98, 0x598
OPTIONS = BLOCK0 + 0x64
SET_BIT = 0x40
QUESTION = 0x02247BD4  # command 175's routine
TRAINER = 195
PIN = 0x12345678
TAPS = {"yes": ((128, 50, 120), (190, 40, 90), (128, 90, 0)), "no": ((128, 140, 0),), "none": ()}


def main() -> None:
	rom, style, answer = sys.argv[1], sys.argv[2], sys.argv[3]
	n = Nds(rom, jit=False)
	n.load(STATES / "two-wild-interp.dst")
	party = bytes(n.read(BLOCK0 + PARTY_SECTION, PARTY_BYTES))

	def before(m: Nds) -> None:
		m.write(BLOCK0 + PARTY_SECTION, party)
		word = m.u16(OPTIONS)
		m.write(OPTIONS, u16(word | SET_BIT if style == "set" else word & ~SET_BIT))

	patched(n, words(229, TRAINER, 0, 0), before=before)
	for _ in range(3000):
		n.run(1)
		if n.u16(BATTLERS + BATTLER_SIZE) and n.u16(BATTLERS):
			break
	n.write(BATTLERS + BATTLER_SIZE + HP, u16(1))
	for f in (HP, MAX_HP):
		n.write(BATTLERS + f, u16(200))
	n.w32(BATTLE_RNG, PIN)
	asked: list[int] = []
	n.hook("exec", QUESTION, lambda a, size: asked.append(n.frame))
	fainted = None
	for f in range(30000):
		n.hold(*((("a",) if fainted is None else ("b",)) if not asked and f % 60 < 6 else ()))
		n.run(1)
		if fainted is None and n.u16(BATTLERS + BATTLER_SIZE + HP) == 0:
			fainted = n.frame
		if asked or (fainted is not None and n.frame > fainted + 4000):
			break
	if not asked:
		print("question none", "draws", lcg_draws(PIN, n.u32(BATTLE_RNG)), "hp", n.u16(BATTLERS + HP))
		return
	n.run(200)
	at = n.u32(BATTLE_RNG)
	for x, y, wait in TAPS[answer]:
		n.touch(x, y)
		n.run(4)
		n.touch(None)
		n.run(wait)
	n.run(1500)
	print("question", asked[0], "draws", lcg_draws(PIN, at), "end draws", lcg_draws(at, n.u32(BATTLE_RNG)), "hp",
	      n.u16(BATTLERS + HP))


if __name__ == "__main__":
	main()
