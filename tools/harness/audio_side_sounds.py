#!/usr/bin/env python3
"""Sounds of the contest's flashes (273; script-commands/200-299.md) and of the Villa's performance (760 and 761;
700-799.md), from the house state of script_commands.py, the test-bed script's 73 rewritten to the case's commands and
a cry. Printed: each sequence, music start and music fade asked for, and each change of the sequences that play, in
frames from 273 or 760. Checked: a flash's sound comes after each delay of the entrant's list, as FLASHES has it; the
performance's music replaces the field's, and 761's is back after it. About 1 min.
usage: run.sh tools/harness/audio_side_sounds.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from audio_play import playing  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SEQUENCE, MUSIC, FADE = 0x02005748, 0x0200549C, 0x0200564C
FLASH, PERFORMANCE, HOUSE_MUSIC, ANSWER = 0x5F8, 0x4C2, 1004, 0x8004
PLAYER = 3
# By rank, the frames of the player's flashes' sounds.
FLASHES = {0: [39, 91], 1: [19, 51, 123], 2: [19, 47, 99, 167], 3: [16, 44, 72, 100, 172]}


def heard(nds: Nds, script: bytes, start: int, frames: int) -> list:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, begun, log, ended = 0, [], [], []

	def note(what):
		if begun:
			log.append((frame - begun[0], what))

	hooks = {
		sc.handler(nds, 73): lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, script + words(76, 1, 0, 2)),
		sc.handler(nds, start): lambda a, n: begun.append(frame),
		sc.CRY: lambda a, n: (note("cry"), ended.append(frame)),
		SEQUENCE: lambda a, n: note(("sound", nds.register("r0"))),
		MUSIC: lambda a, n: note(("music", nds.register("r0"))),
		FADE: lambda a, n: note(("fade", nds.register("r0"), nds.register("r1"))),
	}
	for at, hook in hooks.items():
		nds.hook("exec", at, hook)
	last = None
	for frame in range(frames):
		nds.hold(*(("a",) if frame < 4 else ()))
		nds.run(1)
		now = [s for s, _ in playing(nds)]
		if now != last:
			note(("plays", now))
			last = now
		if ended:
			break
	for at in hooks:
		nds.hook("exec", at, None)
	return log


def main() -> int:
	nds, failed = Nds(sys.argv[1], jit=False), False

	def check(ok: bool, what: str) -> None:
		nonlocal failed
		failed |= not ok
		print("ok  " if ok else "FAIL", what, flush=True)

	for rank, want in FLASHES.items():
		log = heard(nds, words(250, rank, 0, 0, 0, 273, PLAYER, 274), 273, 600)
		got = [f for f, what in log if what == ("sound", FLASH)]
		check(got == want, f"rank {rank}: a flash's sound at {got}, expected {want}")
	wait = words(3, 200, ANSWER)
	log = heard(nds, words(760) + wait + words(761, HOUSE_MUSIC) + wait, 760, 900)
	started = [what for _, what in log if what[0] == "music"]
	check(started == [("music", PERFORMANCE), ("music", HOUSE_MUSIC)], f"760, a wait and 761: {log}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
