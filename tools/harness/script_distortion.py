"""Commands 801 and 802, which the Distortion World's level script uses (script-commands/800-899.md, Commands 801 and
802), from the house state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten
to a warp (190) to zone 573's warp tile (31, 53), the case's commands and a cry of 0x800C. Logged each frame: the
handlers of 190, 754, 801 and 802, the cry, and overlay 9's routines the explainer named (0x0224E884 and 0x0224E91C
for 801, 0x0224E988 for 802), which run only while the Distortion World's map kind is loaded. Checked, each from a
fresh load:
- the zone's type 2 level script runs 754 at the warp, and section 10's special slot (+ 0x700) holds 9 after it;
- `801 0` then `802`: 801 runs 0x0224E884 and 0x0224E91C in its frame, 802 comes one frame later and runs 0x0224E988,
  and the cry comes in 802's frame;
- `802` alone: 0x0224E988 runs, and the cry comes in its frame.
Seen, not checked: after the test-bed script ends, the zone's type 1 script (variable 0x4055 at 0) starts, and waits
for good on its third movement list, of person 0x80, before it reaches its own 801. About 1 min.
usage: run.sh script_distortion.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
ZONE, WARP_X, WARP_Z, UP = 573, 31, 53, 0
KIND = 9  # the special slot's tag while the Distortion World is loaded (script-commands/700-799.md, Command 754)
STARTS, RECORD, ENDS = 0x0224E884, 0x0224E91C, 0x0224E988  # overlay 9's routines for 801 and 802


def run(nds: Nds, patch: bytes) -> dict:
	"""The frame each logged event first came, and the special slot's tag at 801 (or at the cry)."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, got = [0], {}

	def section(n):
		return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n)

	def on73(addr, n):
		nds.write(nds.u32(nds.register("r0") + 8) + 2,
		          words(190, ZONE, 0, WARP_X, WARP_Z, UP) + patch + words(76, 0x800C, 0, 2))

	def seen(name):
		def log(addr, n):
			got.setdefault(name, frame[0])
			if name in ("801", "cry"):
				got.setdefault("tag", nds.u32(section(10) + 0x700))
		return log

	hooks = {sc.handler(nds, 73): on73, sc.CRY: seen("cry"), STARTS: seen("starts"), RECORD: seen("record"),
	         ENDS: seen("ends")}
	for command in (754, 801, 802):
		hooks[sc.handler(nds, command)] = seen(str(command))
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	for f in range(200):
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

	g = run(nds, words(801, 0) + words(802))
	check("the warp runs 754, and the slot holds 9", "754" in g and g.get("tag") == KIND, g)
	check("801 0 runs 0x0224E884 and 0x0224E91C in its frame", "801" in g and g.get("starts") == g["801"]
	      and g.get("record") == g["801"], g)
	check("802 a frame after 801 runs 0x0224E988, the cry in its frame", "802" in g and g["802"] == g.get("801", -9) + 1
	      and g.get("ends") == g["802"] and g.get("cry") == g["802"], g)
	g = run(nds, words(802))
	check("802 alone runs 0x0224E988, the cry in its frame", "802" in g and g.get("ends") == g["802"]
	      and g.get("cry") == g["802"] and "starts" not in g, g)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
