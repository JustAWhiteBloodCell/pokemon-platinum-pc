"""Command 187, a party member's nickname from the naming screen (script-commands/100-199.md, Command 187), from the
house state
of script_commands.py, as script_egg.py: the test-bed script's 73 is followed by `150 175 5 0 0x800C` (a gift in slot
0), `187 0 0x800C`, then a cry of 0x800C and 2. Keys go to the screen from frame 160. Party entry 0 is decoded as
script_egg.py does. Checked, each from a fresh load:
- Start then A (OK with nothing typed): 0x800C is 1, the nickname and the has-nickname bit (bit 31 of the IV word)
  stay the gift's;
- A, A, Start, A (the first A only shows the cursor; the second types the letter under it; then OK): 0x800C is 0, the nickname is that one code and 0xFFFF, and the
  bit is set;
- no key: 187 waits, and no cry comes by frame 600.
About 1 min. usage: run.sh script_naming.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_egg as se  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

NICKNAMED = 1 << 31
SCREEN_OPEN = 160  # frames from the start; the screen is drawn by frame 49 and takes keys from about 130
FRAMES = 600


def ran(nds: Nds, keys: list[str]) -> dict:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, got = [0], {}

	def on73(addr, size):
		nds.write(nds.u32(nds.register("r0") + 8) + 2,
		          words(150, 175, 5, 0, 0x800C, 187, 0, 0x800C, 76, 0x800C, 0, 2))

	def on187(addr, size):
		if "187" not in got:
			got["187"] = frame[0]
			got["before"] = se.entry(nds)

	def oncry(addr, size):
		got.setdefault("cry", (frame[0], nds.register("r0")))

	hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 187): on187, sc.CRY: oncry}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	plan = {SCREEN_OPEN + 20 * i: k for i, k in enumerate(keys)}
	for f in range(FRAMES):
		frame[0] = f
		if f == 4:
			nds.hold()
		if f in plan:
			nds.hold(plan[f])
		elif f - 4 in plan:
			nds.hold()
		nds.run(1)
		if "cry" in got:
			break
	for a in hooks:
		nds.hook("exec", a, None)
	got["after"] = se.entry(nds)
	return got


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	failed = 0

	def check(name, ok, got):
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	def bit(e):
		return bool(se.u32(e["B"], 8) & NICKNAMED)

	kept = ran(nds, ["start", "a"])
	b, a = kept["before"], kept["after"]
	check("OK with nothing typed", kept.get("cry", (0, -1))[1] == 1 and a["C"][:11] == b["C"][:11] and not bit(a),
	      {"cry": kept.get("cry"), "name": [hex(w) for w in a["C"][:4]], "bit": bit(a)})
	named = ran(nds, ["a", "a", "start", "a"])
	c = named["after"]["C"]
	check("one letter", named.get("cry", (0, -1))[1] == 0 and c[1] == 0xFFFF and c[0] not in (0, 0xFFFF)
	      and c[0] != named["before"]["C"][0] and bit(named["after"]),
	      {"cry": named.get("cry"), "name": [hex(w) for w in c[:3]], "bit": bit(named["after"])})
	waits = ran(nds, [])
	check("waits for the screen", "cry" not in waits and waits.get("187") is not None, waits.get("187"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
