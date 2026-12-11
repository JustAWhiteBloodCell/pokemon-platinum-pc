"""Commands 512 and 284, the previous zone and the floor of the return zone (script-commands/500-599.md, Commands 512
and 284),
from the house state of script_commands.py: the test-bed script after 73 is rewritten to the case's commands, then the
command into 0x800C, a cry of 0x800C and 2; the cry's species is the answer. Save section 6's five location records
(block 0 + 0x1280, 0x14 bytes each: zone, warp, x, z, facing) are read before and after.
Checked, each from a fresh load:
- in the house, entered by Twinleaf's door, record 2 is (411, 1, 105, 875) and 512 gives 411;
- after `190 411 0 105 876 1` record 2 is the house left, (412, 0, 4, 7), record 0 the arrival, and 512 gives 412;
  records 1, 3 and 4 do not change;
- with 0x1234 written over record 2's zone, 512 gives 0x1234;
- 284 with record 3's zone written: 139 gives 2, 566 5, 1 1, 11 3, 103 1, 164 0, 141 0 and 461 1.
About 1 min. usage: run.sh script_zones.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SECTION6, RECORD, FIELDS = 0x0227E1B0 + 0x1280, 0x14, 5
PREVIOUS, RETURN = SECTION6 + 2 * RECORD, SECTION6 + 3 * RECORD
FLOORS = {139: 2, 566: 5, 1: 1, 11: 3, 103: 1, 164: 0, 141: 0, 461: 1}


def records(nds: Nds) -> list[tuple[int, ...]]:
	return [tuple(nds.u32(SECTION6 + RECORD * k + 4 * i) for i in range(FIELDS)) for k in range(FIELDS)]


def ran(nds: Nds, script: bytes, writes=(), frames: int = 20) -> dict:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	got = {"before": records(nds)}

	def on73(addr, size):
		for at, value in writes:
			nds.w32(at, value)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

	hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", nds.register("r0"))}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	for f in range(frames):
		if f == 4:
			nds.hold()
		nds.run(1)
	for a in hooks:
		nds.hook("exec", a, None)
	got["after"] = records(nds)
	return got


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	failed = 0

	def check(name: str, ok: bool, got) -> None:
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	def asked(command: int) -> bytes:
		return words(command, 0x800C, 76, 0x800C, 0, 2)

	plain = ran(nds, asked(512))
	check("512 in the house", plain["cry"] == 411 and plain["before"][2] == (411, 1, 105, 875, 0), plain)
	warped = ran(nds, words(190, 411, 0, 105, 876, 1) + asked(512), frames=300)
	before, after = warped["before"], warped["after"]
	check("512 after 190", warped["cry"] == 412 and after[2] == (412, 0, 4, 7, 0) and after[0][0] == 411 and
	      [after[k] for k in (1, 3, 4)] == [before[k] for k in (1, 3, 4)], warped)
	written = ran(nds, asked(512), [(PREVIOUS, 0x1234)])
	check("512 with 0x1234 written", written["cry"] == 0x1234, written["cry"])
	for zone, floor in FLOORS.items():
		got = ran(nds, asked(284), [(RETURN, zone)])["cry"]
		check(f"284 with zone {zone}", got == floor, got)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
