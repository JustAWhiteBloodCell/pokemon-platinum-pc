"""Command 522, the Vs. Seeker's check (script-commands/500-599.md, Command 522), from the house state of
script_commands.py: as
the test-bed script's 73 starts, variable 0x4033 (the charge) is set to the case's value and the script after 73 is
rewritten to `40 0x800C 7`, `522 0x800C` and a cry of 0x800C. Checked, each from a fresh load:
- charge 0 and 99: the cry's argument is 1, the charge is as set, and the frames from 522 to the cry;
- charge 100, in the house (no trainer near): the argument is 2, the charge stays 100, and the frames.
About 30 s. usage: run.sh script_vs_seeker.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

CHARGE, FULL = 0x4033, 100
NOT_CHARGED, NOBODY = 1, 2
FRAMES = 7


def ran(nds: Nds, charge: int) -> tuple:
	"""The cry's argument, the charge as the cry comes, and the frames from 522 to the cry."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, log = [0], []

	def on73(addr, size):
		patch = words(40, CHARGE, charge, 40, 0x800C, 7, 522, 0x800C, 76, 0x800C, 0, 2)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

	def cried(addr, size):
		if not any(e[0] == "cry" for e in log):
			log.append(("cry", frame[0], nds.register("r0"), nds.u16(sc.variable(CHARGE))))

	hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 522): lambda a, n: log.append(("522", frame[0])),
	         sc.CRY: cried}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	for f in range(80):
		frame[0] = f
		if f == 4:
			nds.hold()
		nds.run(1)
		if any(e[0] == "cry" for e in log):
			break
	for a in hooks:
		nds.hook("exec", a, None)
	start = next((e[1] for e in log if e[0] == "522"), None)
	cry = next((e for e in log if e[0] == "cry"), None)
	if start is None or cry is None:
		return None, None, None
	return cry[2], cry[3], cry[1] - start


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	failed = 0
	for charge, want in ((0, NOT_CHARGED), (99, NOT_CHARGED), (FULL, NOBODY)):
		got = ran(nds, charge)
		ok = got == (want, charge, FRAMES)
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} charge {charge}: (answer, charge, frames) {got}", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
