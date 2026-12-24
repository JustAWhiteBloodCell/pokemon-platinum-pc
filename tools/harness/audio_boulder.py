#!/usr/bin/env python3
"""A pushed boulder's sounds (boulder-holes.md; field-movement.md, Strength), by the sounds asked for (0x02005748)
during the runs of field_strength.py (four pushes in zone 245) and field_holes.py (one push into a pit of zone 579).
Checked, the frames counted from a boulder's tile change T:
- each push asks 0x627 once, 31 frames before T (30 when it follows another push), and nothing asks 0x623 where there is no hole;
- the pit's boulder asks 0x623 once, at T + 57, as its height reaches the pit's floor.
About 1 min. usage: run.sh tools/harness/audio_boulder.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_holes  # noqa: E402
import field_strength  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

SOUND, PUSH, FALL = 0x02005748, 0x627, 0x623
HELD_FROM = 1200  # field_strength.pushed's frame that holds down first
heard = []


class Listening(Nds):
	def __init__(self, *args, **options):
		super().__init__(*args, **options)
		self.hook("exec", SOUND, self.asked)

	def asked(self, addr, size):
		n = self.register("r0")
		if n in (PUSH, FALL):
			heard.append((self.frame, n))


def main() -> int:
	nds = Listening(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	_, boulder, _, drawn = field_strength.pushed(nds, True)
	last = nds.frame - 1 - drawn[-1][0]  # the emulator's frame at the run's frame 0
	pushes = [(f - last, n) for f, n in heard]
	starts = [f - (30 if k else 31) for k, (f, _) in enumerate(boulder)]
	plain = pushes == [(f, PUSH) for f in starts] and len(starts) == 4
	print(f"{'ok  ' if plain else 'FAIL'} four pushes: tiles {boulder}, sounds {pushes}", flush=True)
	heard.clear()
	field_holes.Nds = lambda *args, **options: nds  # a process holds one emulator
	failed = field_holes.main()
	gap = field_holes.REACHED + field_holes.LANDED
	pit = [n for _, n in heard] == [PUSH, FALL] and heard[1][0] - heard[0][0] == gap
	print(f"{'ok  ' if pit else 'FAIL'} the pit: sounds {heard}, {gap} frames apart", flush=True)
	return 0 if plain and pit and not failed else 1


if __name__ == "__main__":
	sys.exit(main())
