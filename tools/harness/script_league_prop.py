"""Command 602, the Pokémon League's prop animation (script-commands/600-699.md, Command 602), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to (a warp (190) to zone 187,
the room of the League's level script, at (8, 14) for most cases) `602 V` and a cry. Logged: 602's handler, overlay
6's routine the explainer named (0x02247D30, r1 the value) and the first step of the task it starts (0x02247DAC), and
the cry. Checked, each from a fresh load:
- in the house, with no such prop: 0x02247D30 runs with r1 3, no task step runs, and the cry comes a frame after 602;
- in zone 187 with V 0, 1, 2, 3 and 6: 0x02247D30 runs with r1 V in 602's frame, the task steps from 2 frames after,
  and the cry comes 140 + 34 V frames after 602, V 0 counted as 1.
The explainer named the routines. About 3 min. usage: run.sh script_league_prop.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ZONE, AT_X, AT_Z, UP = 187, 8, 14, 0
START, TASK = 0x02247D30, 0x02247DAC
BASE_FRAMES, BALL_FRAMES = 140, 34


def ran(nds: Nds, value: int, warp: bool) -> dict:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, got = [0], {}

	def on73(addr, n):
		go = words(190, ZONE, 0, AT_X, AT_Z, UP) if warp else b""
		nds.write(nds.u32(nds.register("r0") + 8) + 2, go + words(602, value) + words(76, 0x800C, 0, 2))

	hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 602): lambda a, n: got.setdefault("602", frame[0]),
	         START: lambda a, n: got.setdefault("start", (frame[0], nds.register("r1"))),
	         TASK: lambda a, n: got.setdefault("task", frame[0]),
	         sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	for f in range(700):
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

	g = ran(nds, 3, False)
	check("the house: no task, the cry a frame on", g.get("start") == (g.get("602"), 3) and "task" not in g
	      and g.get("cry") == g.get("602", -9) + 1, g)
	for value in (0, 1, 2, 3, 6):
		g = ran(nds, value, True)
		at = g.get("602", -999)
		check(f"zone 187, V {value}: the cry {BASE_FRAMES} + {BALL_FRAMES} V frames on, 0 as 1",
		      g.get("start") == (at, value) and g.get("task") == at + 2
		      and g.get("cry") == at + BASE_FRAMES + BALL_FRAMES * max(value, 1), g)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
