#!/usr/bin/env python3
"""The forms' cries (docs/re/sound.md, Cries), from the state of audio_battle_music.py: the script starts a cry by 76,
and an exec hook on the cry routine (0x02005844; r0 the species, r1 the form) writes the form there; the frames that
the cry's sequence (2) plays tell the cries apart.
Checked: Shaymin's form 1 plays another cry than its form 0, the one that number 494 plays; the forms of Unown,
Deoxys, Wormadam, Burmy, Rotom and Giratina play their species' cry; and a battle with Giratina's Origin form (793)
gives the routine form 1, one with 701 form 0.
Interpreter, about 3 min. usage: run.sh tools/harness/audio_form_cry.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from audio_battle_music import GIFT, Bed  # noqa: E402
from audio_play import playing  # noqa: E402
from script_commands import words  # noqa: E402

CRY_ROUTINE, CRY = 0x02005844, 2
SHAYMIN, SKY_CRY, GIRATINA = 492, 494, 487
OTHERS = (201, 386, 412, 413, 479, GIRATINA)
LIMIT = 700


def cry(bed: Bed, script: bytes, number=None, form=None) -> tuple:
	"""The routine's form as asked, and the frames the cry plays, with `number` and `form` written over the asked."""
	nds, asked, done = bed.nds, [], []
	nds.load(str(bed.state))
	handler = sc.handler(nds, 73)

	def replace(a, n):
		if not done:
			done.append(nds.frame)
			nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

	def routine(a, n):
		asked.append(nds.register("r1"))
		if number is not None:
			nds.set_register("r0", number)
			nds.set_register("r1", form)

	nds.hook("exec", handler, replace)
	nds.hook("exec", CRY_ROUTINE, routine)
	nds.hold("a")
	nds.run(4)
	nds.hold()
	began = None
	for _ in range(LIMIT):
		nds.run(1)
		on = CRY in [s for s, v in playing(nds)]
		began = nds.frame if on and began is None else began
		if began is not None and not on:
			break
	nds.hook("exec", handler, None)
	nds.hook("exec", CRY_ROUTINE, None)
	return asked[0] if asked else None, None if began is None else nds.frame - began


def main() -> int:
	bed = Bed(sys.argv[1])
	failed = False

	def claim(ok: bool, text: str) -> None:
		nonlocal failed
		failed = failed or not ok
		print("ok  " if ok else "FAIL", text, flush=True)

	def frames(number: int, form: int) -> int:
		return cry(bed, words(76, SHAYMIN, 0, 2), number, form)[1]

	land, sky, own = frames(SHAYMIN, 0), frames(SHAYMIN, 1), frames(SKY_CRY, 0)
	claim(land != sky == own, f"Shaymin: form 0 {land} frames, form 1 {sky}, number {SKY_CRY} {own}")
	for species in OTHERS:
		plain, form = frames(species, 0), frames(species, 1)
		claim(plain == form, f"{species}: form 0 {plain} frames, form 1 {form}")
	for command, want in ((793, 1), (701, 0)):
		form = cry(bed, GIFT + words(command, GIRATINA, 30, 2))[0]
		claim(form == want, f"{command}'s Giratina cries with form {form}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
