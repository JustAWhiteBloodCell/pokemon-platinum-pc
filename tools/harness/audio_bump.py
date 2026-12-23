#!/usr/bin/env python3
"""The bump's sound (docs/design/play-audio.md, Field), from the house state of script_commands.py: the player walks
into a wall, left and then up, and keeps pushing 400 frames. An exec hook on the sequence start (0x02005748) logs each
sequence; the player's motion counter (0x022A1B12) goes up as each step or bump begins.
Checked: every bump plays 1537 as it begins (0-2 frames before its counter shows), so the second comes 33 frames after
the first and each later one 34 after the last, for as long as the key is held.
Interpreter, about 5 s. usage: run.sh tools/harness/audio_bump.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

SEQUENCE, COUNTER, BUMP = 0x02005748, 0x022A1B12, 1537
FIRST_GAP, GAP = 33, 34


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	nds.load(str(sc.HOUSE))
	log, begins = [], []
	nds.hook("exec", SEQUENCE, lambda a, n: log.append((nds.frame, nds.register("r0"))))
	failed = False
	for key in ("left", "up"):
		log.clear()
		begins.clear()
		last = nds.u16(COUNTER)
		for _ in range(400):
			nds.hold(key)
			nds.run(1)
			now = nds.u16(COUNTER)
			if now > last:
				begins.append(nds.frame)
			last = now
		at = [f for f, s in log]
		gaps = [b - a for a, b in zip(at, at[1:])]
		bumps = [b for b in begins if b >= at[0]] if at else []
		ok = (len(at) > 5 and all(s == BUMP for _, s in log) and gaps == [FIRST_GAP] + [GAP] * (len(gaps) - 1)
			  and len(bumps) == len(at) and all(0 < b - a <= 2 for a, b in zip(at, bumps)))
		failed = failed or not ok
		print("ok  " if ok else "FAIL", f"{key}: {BUMP} {len(at)} times, gaps {gaps}", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
