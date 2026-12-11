"""Commands 582, 93, 396 and 794, which Spear Pillar's scripts use (game-scripts.md, those Commands), from the house
state of script_commands.py: as the test-bed script's 73 starts, the save's blocks are read and the script after 73 is
rewritten to `40 0x800C 7`, the case's commands and a cry of 0x800C; at the cry the blocks are read again, with the
player's and the test-bed person's facings. Printed for each case: the cry's argument, the frames from the case's
first command to the cry, the facings, the sound-scene calls (0x02004550, its first argument) and the changed bytes
of the blocks (as offsets in save section 7, the Pokédex, where they fall there). Checked, each from a fresh load:
- `582 0x800C`: the argument is 12, in its frame, no byte changed;
- `93`: one call with 0x3F, the cry one frame later, no byte changed;
- `396 0xFF 2` turns the player left and `396 0 3` the person right, in its frame;
- `794 483` and `794 484`: only Pokédex bytes change (listed), in its frame.
The explainer named the routines. About 1 min. usage: run.sh script_spear_pillar.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCKS, SPAN = 0x0227E1B0, 0x20000  # block 0 in RAM and both blocks (saves.md)
DEX, DEX_SIZE = 0x1328, 0x340  # section 7 in block 0 (saves.md, pokedex.md)
SCENE = 0x02004550
ANSWER, SCENE_ID = 12, 0x3F
PLAYER_ID, PERSON_ID, LEFT, RIGHT = 0xFF, 0, 2, 3


def run(nds: Nds, patch: bytes, command: int) -> dict | None:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, got = [0], {"scenes": []}

	def on73(addr, n):
		nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x800C, 7) + patch + words(76, 0x800C, 0, 2))
		got["before"] = nds.read(BLOCKS, SPAN)
		got["faced"] = (nds.u32(sc.PLAYER), nds.u32(sc.HER))

	def oncry(addr, n):
		if "after" not in got:
			got["after"] = nds.read(BLOCKS, SPAN)
			got["cry"], got["arg"] = frame[0], nds.register("r0")
			got["facing"] = (nds.u32(sc.PLAYER), nds.u32(sc.HER))

	hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry,
	         sc.handler(nds, command): lambda a, n: got.setdefault("start", frame[0]),
	         SCENE: lambda a, n: got["scenes"].append(nds.register("r0"))}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	for f in range(60):
		frame[0] = f
		if f == 4:
			nds.hold()
		nds.run(1)
		if "after" in got:
			break
	for a in hooks:
		nds.hook("exec", a, None)
	if "after" not in got or "start" not in got:
		return None
	before, after = got.pop("before"), got.pop("after")
	got["changed"] = {(f"dex+{i - DEX:#x}" if DEX <= i < DEX + DEX_SIZE else hex(i)): (before[i], after[i])
	                  for i in range(SPAN) if before[i] != after[i]}
	got["frames"] = got["cry"] - got["start"]
	return got


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	failed = 0

	def check(name, ok, got):
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	g = run(nds, words(582, 0x800C), 582)
	check("582 gives 12", g and g["arg"] == ANSWER and g["frames"] == 0 and not g["changed"], g)
	g = run(nds, words(93), 93)
	check("93 asks scene 0x3F, one frame", g and g["scenes"][:1] == [SCENE_ID] and g["frames"] == 1 and not g["changed"],
	      g)
	g = run(nds, words(396, PLAYER_ID, LEFT), 396)
	check("396 0xFF 2 turns the player left", g and g["facing"][0] == LEFT and g["frames"] == 0, g)
	g = run(nds, words(396, PERSON_ID, RIGHT), 396)
	check("396 0 3 turns the person right", g and g["facing"][1] == RIGHT and g["frames"] == 0, g)
	for species in (483, 484):
		g = run(nds, words(794, species), 794)
		check(f"794 {species} changes only the Pokédex", g and g["frames"] == 0 and g["changed"]
		      and all(k.startswith("dex+") for k in g["changed"]), g and {k: g[k] for k in ("changed", "frames")})
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
