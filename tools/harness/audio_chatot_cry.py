#!/usr/bin/env python3
"""Chatot's recorded cry (docs/re/sound.md, Cries), from the state of audio_battle_music.py with save section 22 written
in RAM (a u32 1, then 1000 bytes). The cry's sequence (2) in the sound players, and the calls of the main LCRNG's draw
(0x0201D2E8) from the recording's routine (return address 0x020062D9) show which cry plays.
Checked: 76 of species 441 with a recording plays no sequence and draws once, and 77 goes on 61 to 63 frames later;
without one, or for species 396, sequence 2 plays with no draw. In a wild battle the player's Chatot with a recording
draws once and plays no sequence; without one it plays sequence 2, and so does a foe's Chatot, with no draw.
Interpreter, about 3 min. usage: run.sh tools/harness/audio_chatot_cry.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from audio_battle_music import Bed  # noqa: E402
from audio_play import playing  # noqa: E402
from script_commands import words  # noqa: E402

RECORDING = 0x0227E1B0 + 0x64EC  # section 22 in block 0's copy
SAMPLES = bytes([0x0F, 0xF0] * 500)
DRAW, FROM_RECORDING, CRY = 0x0201D2E8, 0x020062D9, 2
CHATOT, STARLY, TURTWIG = 441, 396, 387


def run(bed: Bed, recorded: int, script: bytes, frames: int, battle: bool = False) -> tuple:
	"""The draws for a recording, how often sequence 2 starts, and the frame command 2 ends the script."""
	nds, began, draws, ended, starts, on = bed.nds, [], [], [], 0, False
	nds.load(str(bed.state))
	nds.write(RECORDING, bytes([recorded, 0, 0, 0]) + SAMPLES)
	handler, end = sc.handler(nds, 73), sc.handler(nds, 2)

	def replace(a, n):
		if not began:
			began.append(nds.frame)
			nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

	nds.hook("exec", handler, replace)
	nds.hook("exec", DRAW, lambda a, n: draws.append(nds.frame) if nds.register("r14") == FROM_RECORDING else None)
	nds.hook("exec", end, lambda a, n: ended.append(nds.frame - began[0]) if began else None)
	nds.hold("a")
	for k in range(frames):
		if k == 4:
			nds.hold()
		if battle and k > 300:
			nds.hold(*(("a",) if k % 30 < 4 else ()))
		nds.run(1)
		now = CRY in [s for s, _ in playing(nds)]
		starts += now and not on
		on = now
	for address in (handler, DRAW, end):
		nds.hook("exec", address, None)
	return len(draws), starts, ended[0] if ended else None


def main() -> int:
	bed, failed = Bed(sys.argv[1]), False

	def claim(ok: bool, text: str) -> None:
		nonlocal failed
		failed = failed or not ok
		print("ok  " if ok else "FAIL", text, flush=True)

	def cry(species: int) -> bytes:
		return words(76, species, 0, 77, 2)

	def battle(mine: int, foe: int) -> bytes:
		return words(150, mine, 50, 0, 0x800D, 701, foe, 5, 2)

	draws, starts, end = run(bed, 1, cry(CHATOT), 140)
	claim((draws, starts) == (1, 0) and 61 <= (end or 0) <= 63, f"recorded: {draws} draw, {starts} sequences, on at {end}")
	for recorded, species in ((0, CHATOT), (1, STARLY)):
		got = run(bed, recorded, cry(species), 140)
		claim(got[:2] == (0, 1), f"species {species}, flag {recorded}: draws and sequences {got[:2]}")
	for recorded, mine, foe, want in ((1, CHATOT, STARLY, (1, 1)), (0, CHATOT, STARLY, (0, 2)), (1, TURTWIG, CHATOT, (0, 2))):
		got = run(bed, recorded, battle(mine, foe), 900, battle=True)
		claim(got[:2] == want, f"battle, {mine} against {foe}, flag {recorded}: draws and sequences {got[:2]}, not {want}"
			  if got[:2] != want else f"battle, {mine} against {foe}, flag {recorded}: draws and sequences {want}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
