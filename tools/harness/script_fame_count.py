"""Command 655, the Hall of Fame's entry count (script-commands/600-699.md, Command 655), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `40 0x800C 7`, (726 first
for one case) `655 0x800C` and a cry of 0x800C. Logged: 655's handler, the extra save loader (0x0202444C, r1 the chunk)
and the reader the explainer named for the count (0x0202E174). Checked, each from a fresh load, with flag 0x964 (the
Hall of Fame entered) clear as found:
- as found: chunk 0x20 is loaded in 655's frame, the reader is not called, and 0 is written; the cry comes 4 frames
  after 655;
- after 726 made the extra save data: the same, but the cry comes 5 frames after 655.
The explainer named the routines. About 1 min. usage: run.sh script_fame_count.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

COUNT, MAKE, SET_NUMBER, CRY, ANSWER = 655, 726, 40, 76, 0x800C
LOAD, READ, CHUNK = 0x0202444C, 0x0202E174, 0x20


def ran(nds: Nds, make: bool) -> dict:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, got = [0], {}

	def on73(addr, n):
		run = words(SET_NUMBER, ANSWER, 7) + (words(MAKE) if make else b"") + words(COUNT, ANSWER)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(CRY, ANSWER, 0, 2))

	hooks = {sc.handler(nds, 73): on73, sc.handler(nds, COUNT): lambda a, n: got.setdefault("655", frame[0]),
	         LOAD: lambda a, n: got.setdefault("load", (frame[0], nds.register("r1"))),
	         READ: lambda a, n: got.setdefault("read", frame[0]),
	         sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0")))}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	for f in range(900):
		frame[0] = f
		if f == 4:
			nds.hold()
		nds.run(1)
		if "cry" in got:
			break
	for a in hooks:
		nds.hook("exec", a, None)
	return got


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	failed = 0

	def check(name, ok, got):
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	for make, frames in ((False, 4), (True, 5)):
		g = ran(nds, make)
		start = g.get("655", -99)
		check(f"{'after 726' if make else 'as found'}: chunk 0x20 in 655's frame, 0, {frames} frames on",
		      g.get("load") == (start, CHUNK) and "read" not in g and g.get("cry") == (start + frames, 0), g)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
