"""Command 763, the scene of an app of its own (script-commands/700-799.md, Command 763), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `40 0x800C 7`, 763 and a
cry, and the app launcher (0x0203CD84) is watched for its template. Checked, each from a fresh load:
- no key: the launcher starts template 0x020F680C (overlay 100) 15 frames after 763, and no cry comes in 1,500 frames;
  pages of text show over a stone floor (read off the screen);
- A for 2 frames every 30 from frame 100: the cry comes, the script going on once the app is left.
Frames count from the command, which runs at frame 1. The explainer named the routines and the overlay. About 3 min.
usage: run.sh script_legend_scene.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LAUNCH, TEMPLATE, APP_AFTER = 0x0203CD84, 0x020F680C, 15
WAIT, PRESS_FROM, PRESS_EVERY, LONGEST = 1500, 100, 30, 3000


def ran(nds: Nds, press: bool) -> dict:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, got = [0], {}

	def on73(addr, size):
		nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x800C, 7, 763, 76, 0x800C, 0, 2))

	def launched(addr, size):
		got.setdefault("app", (frame[0], nds.register("r1")))

	hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 763): lambda a, n: got.setdefault("cmd", frame[0]),
	         LAUNCH: launched, sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	for f in range(LONGEST if press else WAIT):
		frame[0] = f
		if f == 4:
			nds.hold()
		if press and f >= PRESS_FROM and f % PRESS_EVERY == 0:
			nds.hold("a")
		if press and f >= PRESS_FROM and f % PRESS_EVERY == 2:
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

	still = ran(nds, False)
	app = still.get("app")
	check("no key: app 0x020F680C, no cry", app is not None and app[1] == TEMPLATE and "cmd" in still
	      and app[0] - still["cmd"] == APP_AFTER and "cry" not in still,
	      {k: (hex(v[1]), v[0]) if k == "app" else v for k, v in still.items()})
	pressed = ran(nds, True)
	check("A every 30 frames: the cry", "cry" in pressed, pressed.get("cry"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
