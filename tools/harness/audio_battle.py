#!/usr/bin/env python3
"""The cries and sounds of a wild battle against frames (docs/design/play-audio.md, Battles).

From grass-jit.dst with the wild seed of battle_force.py (the player's Turtwig against a Starly), pressing A for 6
frames of every 40 once the Starly is in the battle state, an exec hook logs:
- every cry started (0x020059D0, the explainer's reading): its mode (r0), species (r1), pan (r2) and volume (r3);
- every sequence started (0x02005748): its number (r0) and whether it was called from the move animations' overlay
  (12, at 0x0221FC20 up to 0x02238800) or from elsewhere;
- every sequence started with a pan (0x02005728): its number (r0) and pan (r1).

Six runs: `full`, the Starly at its own HP (16), the enemy made to use slot 1 (Growl) each turn, 1500 frames; `low`, the
Starly's HP set to 1 as it appears, 1300 frames, so the player's first Tackle makes it faint; `half` and `over`, its HP
set to half its maximum and one more, 400 frames; `rock`, the Starly's types made Rock, so the player's Tackle is not
very effective, and `rocks`, the player's first move made Rock Throw (88), super effective against Flying, 1100 frames each.

Each run is a process of its own (the emulator opens once a process). Prints each log line (run, frame from the second
step, kind, numbers) and one line a claim; exits 1 if one fails. Interpreter, about two minutes.
usage: run.sh tools/harness/audio_battle.py ROM"""
import ast
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLER_SIZE, BATTLERS, ENEMY, STATES, WILD_SEED, battler, force_enemy, step  # noqa: E402
from nds import Nds  # noqa: E402

CRY = 0x020059D0
SEQUENCE = 0x02005748
ANIMATIONS = range(0x0221FC20, 0x02238800)   # overlay 12 in RAM
STARLY, TURTWIG = 396, 387
HP = 0x4C
PANNED = 0x02005728
TYPES, MOVES, ROCK, ROCK_THROW = 0x24, 0x0C, 5, 88
TACKLE_SOUND, GROWL = 1833, 1
HIT, NOT_VERY, SUPER = 1790, 1789, 1788   # the hit sounds (the explainer's reading)
RUNS = {"full": 1500, "low": 1300, "half": 400, "over": 400, "rock": 1100, "rocks": 1100}   # frames each


def signed(v: int) -> int:
	return v - (1 << 32) if v >> 31 else v


def record(rom: str, run: str, frames: int) -> list[tuple]:
	n = Nds(rom, jit=False)
	n.load(STATES / "grass-jit.dst")
	step(n)
	n.pin_rng(WILD_SEED)
	start = n.frame
	log = []
	n.hook("exec", CRY, lambda a, _: log.append((n.frame - start, "cry", n.register("r0"), n.register("r1"),
	                                               signed(n.register("r2")), n.register("r3"))))
	n.hook("exec", SEQUENCE, lambda a, _: log.append((n.frame - start, "sequence", n.register("r0"),
	                                                    "animation" if n.register("r14") in ANIMATIONS else "other")))
	n.hook("exec", PANNED, lambda a, _: log.append((n.frame - start, "panned", n.register("r0"), signed(n.register("r1")))))
	step(n)
	seen = False
	for f in range(frames):
		foe = battler(n, ENEMY)
		if not seen and foe["species"] == STARLY and foe["hp"] > 1:
			seen = True
			hp = {"low": 1, "half": foe["max_hp"] // 2, "over": foe["max_hp"] // 2 + 1}.get(run)
			if hp is not None:
				n.w16(BATTLERS + BATTLER_SIZE * ENEMY + HP, hp)
			if run == "rock":
				n.write(BATTLERS + BATTLER_SIZE * ENEMY + TYPES, bytes([ROCK, ROCK]))
			if run == "rocks":
				n.w16(BATTLERS + MOVES, ROCK_THROW)
		if seen and run == "full":
			force_enemy(n, move=GROWL)
		n.hold(*(("a",) if seen and f % 40 < 6 else ()))
		n.run(1)
	return log


def recorded(rom: str, run: str) -> list[tuple]:
	out = subprocess.run([sys.executable, "-I", __file__, rom, run], capture_output=True, text=True, check=True).stdout
	return [ast.literal_eval(line) for line in out.splitlines() if line.startswith("(")]


def main() -> int:
	if len(sys.argv) == 3 and sys.argv[2] in RUNS:
		for line in record(sys.argv[1], sys.argv[2], RUNS[sys.argv[2]]):
			print(line)
		return 0
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	logs = {run: recorded(sys.argv[1], run) for run in RUNS}
	full, low = logs["full"], logs["low"]
	for name, log in logs.items():
		for line in log:
			print(name, *line)
	cries = lambda log: [line[2:5] for line in log if line[1] == "cry"]
	animated = [line[2] for line in full if line[1] == "sequence" and line[3] == "animation"]
	hits = lambda log: [(line[2], line[3]) for line in log if line[1] == "panned" and line[2] in (HIT, NOT_VERY, SUPER)]

	def after(log):
		tackle = next(line[0] for line in log if line[1] == "sequence" and line[2] == TACKLE_SOUND)
		return next(line[0] for line in log if line[1] == "panned" and line[2] in (HIT, NOT_VERY, SUPER)) - tackle

	claims = {
		"the Starly appears with mode 0 at pan 117, the Turtwig is sent out with mode 0 at pan -117":
			cries(full)[:2] == [(0, STARLY, 117), (0, TURTWIG, -117)],
		"Growl plays the attacker's cry with mode 9": (9, STARLY, 117) in cries(full),
		"Tackle's animation plays sequence 1833": TACKLE_SOUND in animated,
		"at HP 1 the Starly appears with mode 11": cries(low)[:1] == [(11, STARLY, 117)],
		"the fainting Starly's cry has mode 5": (5, STARLY, 117) in cries(low),
		"at half its HP the Starly appears with mode 11, at one more with mode 0":
			cries(logs["half"])[:1] == [(11, STARLY, 117)] and cries(logs["over"])[:1] == [(0, STARLY, 117)],
		"the player's hit on the Starly plays 1790 at pan 117 65 frames after Tackle's 1833, 1789 when not very "
		"effective, 1788 when super effective":
			hits(full)[:1] == [(HIT, 117)] and after(full) == 65 and hits(logs["rock"])[:1] == [(NOT_VERY, 117)]
			and hits(logs["rocks"])[:1] == [(SUPER, 117)],
	}
	failed = False
	for claim, ok in claims.items():
		print("ok  " if ok else "FAIL", claim)
		failed = failed or not ok
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
