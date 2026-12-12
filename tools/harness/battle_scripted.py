"""Command 701, a scripted wild battle (battle.md, A scripted wild battle), from the house state of
script_commands.py: as the test-bed script's 73 starts, the field generator (FIELD) is pinned and her script
after 73 is rewritten to `701 species level`, or another command of those operands (792, 793: Giratina's two
forms). Each write of the field generator is logged with its return address until the battle's own generator is
seeded; then the battle's two battlers (battle_force.py's layout) and that seed are printed.
About 30 s. usage: run.sh battle_scripted.py ROM [SPECIES LEVEL [SEED [COMMAND]]]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE  # noqa: E402
from nds import Nds, lcg_draws  # noqa: E402
from script_commands import words  # noqa: E402

FIELD = 0x021BFB14


def ran(nds: Nds, species: int, level: int, seed: int, command: int = 701, frames: int = 400) -> dict:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	got: dict = {"field": [], "battle": []}

	def on73(addr, size):
		nds.w32(FIELD, seed)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, words(command, species, level))
		got["pinned"] = True

	nds.hook("exec", sc.handler(nds, 73), on73)
	nds.hook("write", FIELD, lambda a, s: got["field"].append((nds.register("r14"), nds.u32(FIELD)))
	         if "pinned" in got and not got["battle"] else None, size=4)
	nds.hook("write", BATTLE_RNG, lambda a, s: got["battle"].append((nds.register("r14"), nds.u32(BATTLE_RNG))), size=4)
	nds.hold("a")
	for f in range(frames):
		if f == 4:
			nds.hold()
		nds.run(1)
	nds.hook("exec", sc.handler(nds, 73), None)
	nds.hook("write", FIELD, None, size=4)
	nds.hook("write", BATTLE_RNG, None, size=4)
	got["battlers"] = [nds.read(BATTLERS + b * BATTLER_SIZE, BATTLER_SIZE).hex() for b in range(2)]
	return got


def main() -> int:
	species, level = (int(sys.argv[2]), int(sys.argv[3])) if len(sys.argv) > 3 else (425, 15)
	seed = int(sys.argv[4], 16) if len(sys.argv) > 4 else 0x12345678
	command = int(sys.argv[5]) if len(sys.argv) > 5 else 701
	nds = Nds(sys.argv[1], jit=False)
	g = ran(nds, species, level, seed, command)
	field = [(lr, v) for lr, v in g["field"] if v != seed]
	print(f"seed {seed:08x}: {len(field)} field writes, {lcg_draws(seed, field[-1][1]) if field else 0} draws from the seed")
	for lr, v in field[:40]:
		print(f"  field {lr:08x} {v:08x} ({lcg_draws(seed, v)})")
	for lr, v in g["battle"][:8]:
		print(f"  battle {lr:08x} {v:08x}")
	for b, h in enumerate(g["battlers"]):
		print(f"battler {b} {h}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
