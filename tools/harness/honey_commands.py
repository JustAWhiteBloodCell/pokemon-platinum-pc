"""Commands 295-297, the honey trees (docs/re/script-commands/200-299.md, Commands 295-298), from the house state of
script_commands.py with the player's zone word set to a tree's as the command runs. Checked:
- 296: 1 at 0 minutes, 3 for 1-1080, 2 from 1081;
- 295, RUNS random cases (default 60) of tree, last tree, record and generator: the record, the last tree and the draws
  against `slathered` below, a third of them with first draws at the edges of the tables;
- 297: the foe's species is the u32 at slot x 4 of member 2 + list of arc/encdata_ex.narc, its level draw / 0x1746 + 5;
  with a first member of ability 46, 55 or 72 a second draw with its top bit set makes it 15; the minutes become 0.
usage: run.sh honey_commands.py ROM [RUNS]
"""
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "re"))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds, lcg_draws, lcg_next  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK = 0x0227E1B0
TREES, COUNT = BLOCK + 0x7F34, 21
TRAINER_ID, ZONE, ZONE_TABLE = BLOCK + 0x78, 0x0227F430, 0x021FF5B4
WHOLE_DAY = 1440
RAISING = {46, 55, 72}  # Pressure, Hustle and Vital Spirit
TURTWIG, ARTICUNO, DELIBIRD = 387, 144, 225  # Overgrow; Pressure; Vital Spirit or Hustle, by its personality
FOE, LEVEL = bt.BATTLERS + bt.BATTLER_SIZE, 0x34
CRY = words(76, 25, 0, 2)
GROUPS = ((10, 0), (30, 2), (100, 1))
SPECIAL_GROUPS = ((1, 3), (10, 0), (30, 1), (100, 2))
SLOTS = ((5, 5), (10, 4), (20, 3), (40, 2), (60, 1), (100, 0))
SHAKES = (((1, 2), (19, 1), (99, 0), (100, 3)), ((19, 2), (79, 1), (99, 0), (100, 3)),
          ((75, 2), (95, 1), (96, 0), (100, 3)), ((5, 2), (6, 1), (7, 0), (100, 3)))
EDGES = (0, 1, 9, 10, 29, 30, 89, 90, 99)


def special_trees(trainer: int) -> list[int]:
	out: list[int] = []
	for shift in (24, 16, 8, 0):
		tree = (trainer >> shift & 0xFF) % COUNT
		while tree in out:
			tree = (tree + 1) % COUNT
		out.append(tree)
	return out


def slathered(seed: int, tree: int, last: int, record: tuple, special: list[int]) -> tuple[tuple, int, int]:
	"""The record, the last tree and the number of draws after 295."""
	state, draws = seed, 0

	def pick(rows):
		nonlocal state, draws
		state, draws = lcg_next(state), draws + 1
		drawn = (state >> 16) // 0x290
		return next(v for below, v in rows if drawn < below)

	_, slot, which, group, _ = record
	minutes = WHOLE_DAY
	if tree == last and pick(((90, True), (100, False))):
		slot = pick(SLOTS)
	else:
		last, group = tree, pick(SPECIAL_GROUPS if tree in special else GROUPS)
		minutes, slot, which = (WHOLE_DAY, pick(SLOTS), group - 1) if group else (0, 0, 0)
	return (minutes, slot, which, group, pick(SHAKES[group])), last, draws


def ran(nds: Nds, program: bytes, command: int, setup, frames: int, gift: int | None = None) -> dict:
	"""`program` after 73, `setup` as `command` starts; `gift` seeds the generator before the program."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	got: dict = {}

	def on73(a, n):
		if "at" not in got:
			got["at"] = 1
			nds.write(nds.u32(nds.register("r0") + 8) + 2, program)
			if gift is not None:
				nds.pin_rng(gift)

	def on_command(a, n):
		if "zone" not in got:
			got["zone"] = nds.u32(ZONE)
			setup()

	def on_cry(a, n):
		if "after" not in got:
			got["after"], got["rng"] = nds.read(TREES, 4 + 8 * COUNT), nds.rng()

	hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): on_command, sc.CRY: on_cry}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	nds.run(4)
	nds.hold()
	for _ in range(frames):
		nds.run(1)
		if "after" in got:
			break
	for a in hooks:
		nds.hook("exec", a, None)
	return got


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	runs = int(sys.argv[2]) if len(sys.argv) > 2 else 60
	nds.load(str(sc.HOUSE))
	zones = [nds.u32(ZONE_TABLE + 4 * i) for i in range(COUNT)]
	special = special_trees(nds.u32(TRAINER_ID))
	failed = 0

	def place(tree: int, record: tuple, last: int = 0, seed: int | None = None) -> None:
		nds.w32(ZONE, zones[tree])
		nds.write(TREES, bytes([last]))
		nds.write(TREES + 4 + 8 * tree, struct.pack("<i4B", *record))
		if seed is not None:
			nds.pin_rng(seed)

	def check(what: str, ok: bool, got) -> None:
		nonlocal failed
		failed += not ok
		if not ok or not what.startswith("295 "):
			print(f"\n== {'ok' if ok else 'FAILED'}: {what}: {got}", flush=True)

	for tree in (0, 20):
		for minutes, want in ((0, 1), (1, 3), (1080, 3), (1081, 2), (WHOLE_DAY, 2)):
			ran(nds, words(296, 0x4001) + CRY, 296, lambda: place(tree, (minutes, 0, 0, 1, 0)), 60)
			value = nds.u16(sc.variable(0x4001))
			check(f"296, tree {tree}, {minutes} minutes", value == want, value)
	pick = random.Random(295)
	for n in range(runs):
		tree = pick.choice([pick.randrange(COUNT), *special])
		last, group = pick.choice([tree, (tree + 3) % COUNT]), pick.randrange(4)
		record = (pick.randrange(1500), pick.randrange(6), max(group - 1, 0), group, pick.randrange(4))
		seed = pick.getrandbits(32)
		while n % 3 == 0 and (lcg_next(seed) >> 16) // 0x290 not in EDGES:
			seed = pick.getrandbits(32)
		got = ran(nds, words(295) + CRY, 295, lambda: place(tree, record, last, seed), 60)
		want = slathered(seed, tree, last, record, special)
		after = got.get("after", bytes(4 + 8 * COUNT))
		seen = (struct.unpack_from("<i4B", after, 4 + 8 * tree), after[0], lcg_draws(seed, got.get("rng", seed)))
		check(f"295 of tree {tree}, last {last}, {record}, seed {seed:#x}", seen == want, (seen, want))
	print(f"\n== 295: {runs} runs", flush=True)
	rom = Rom(Path(sys.argv[1]).read_bytes())
	lists = Narc(rom.file({p: i for i, p in rom.names.items()}["arc/encdata_ex.narc"]))
	raised = set()
	for n, (which, slot, member) in enumerate(((0, 0, TURTWIG), (1, 5, ARTICUNO), (2, 3, DELIBIRD), (0, 4, DELIBIRD),
	                                           (1, 1, DELIBIRD), (2, 0, DELIBIRD), (0, 2, ARTICUNO), (0, 3, TURTWIG))):
		seed = n + 1
		while lcg_next(seed, 2) >> 31 != (n != 1):  # the second draw's top bit: set but in the second case
			seed += 16
		got = ran(nds, words(150, member, 20, 0, 0x8004, 297, 2), 297,
		          lambda: place(0, (500, slot, which, which + 1, 1), 0, seed), 60, n)
		nds.w32(ZONE, got["zone"])
		nds.run(900)
		species = struct.unpack_from("<I", lists.member(2 + which), 4 * slot)[0]
		ability, top = nds.u8(bt.BATTLERS + 0x27), lcg_next(seed, 2) >> 31
		level = 15 if ability in RAISING and top else (lcg_next(seed) >> 16) // 0x1746 + 5
		raised |= {ability} if top else set()
		seen = (nds.u16(FOE), nds.u8(FOE + LEVEL), nds.u32(TREES + 4))
		check(f"297, list {which}, slot {slot}, ability {ability}, top bit {top}", seen == (species, level, 0),
		      (seen, (species, level, 0)))
	check(f"297 with each ability of {RAISING}", raised >= RAISING, raised)
	nds.close()
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
