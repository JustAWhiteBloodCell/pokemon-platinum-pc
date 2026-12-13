"""Commands 678, 681, 680 and 640, the coin prize counter's (script-commands/600-699.md, Commands 640, 678, 680 and
681), from the house state of script_commands.py: as the test-bed script's 73 starts, the coins (save section 1
+ 0x24, the section found from the table as script_slots.py does) may be written, and the script after 73 is
rewritten to the case's commands, a cry of 0x800C and 2; the coins and the cry's species are read as the cry
comes. Checked, each from a fresh load:
- `678 I 0x800C 0x8001` and `678 I 0x8001 0x800C` give the two halfwords of entry I of the ARM9 table at 0x020EC018
  (4 bytes each), first and second, for I 0 and 18 and for I in 0x8005 (7);
- `681 0x800C 0x8001` with 0x8001 100: coins 99 give 0, 100 give 1;
- `680 0x8001` with 0x8001 300: coins 1,000 become 700; coins 100 stay 100;
- `640 1 0x8001 1 5` with 0x8001 1234 puts 1234 after a space in buffer 1, as 757 with style 1 and 5 digits would;
- each in the command's frame, the cry in the same frame;
- the coins are at block 0 + 0x88 (section 1 starts at block 0 + 0x64).
The explainer named the routines and the table. About 1 min. usage: run.sh script_coins.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_number as sn  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PRIZES, PRIZE_COUNT = 0x020EC018, 19
LOOKUP, BUFFER, TAKE, HAS = 678, 640, 680, 681
SAVE = 0x0227E1B0 - 0x14
COINS_AT = 0x24
SPACE = 0x1E2


def coins_address(nds: Nds) -> int:
	return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 1) + COINS_AT


def ran(nds: Nds, patch: bytes, coins: int | None = None) -> dict:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, got = [0], {}
	at = coins_address(nds)

	def on73(addr, size):
		if coins is not None:
			nds.w16(at, coins)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 0x800C, 0, 2))

	def cry(addr, size):
		if "cry" not in got:
			got["cry"] = frame[0]
			got["coins"] = nds.u16(at)
			got["vars"] = (None, None, nds.register("r0"))

	command = struct.unpack_from("<H", patch, 0)[0]
	for p in range(0, len(patch) - 1, 2):
		if struct.unpack_from("<H", patch, p)[0] in (LOOKUP, TAKE, HAS):
			command = struct.unpack_from("<H", patch, p)[0]
	hooks = {sc.handler(nds, 73): on73, sc.CRY: cry, sc.handler(nds, command): lambda a, n: got.setdefault("cmd", frame[0])}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	for f in range(10):
		frame[0] = f
		if f == 4:
			nds.hold()
		nds.run(1)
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

	nds.load(str(sc.HOUSE))  # the section table is read from the loaded state
	at = coins_address(nds)
	check("the coins at block 0 + 0x88", at == SAVE + 0x14 + 0x88, hex(at))

	def same(g):
		return "cry" in g and g["cry"] == g.get("cmd")

	for index, given in ((0, words()), (18, words()), (7, words(40, 0x8005, 7))):
		operand = 0x8005 if given else index
		want = struct.unpack("<HH", nds.read(PRIZES + 4 * index, 4))
		first = ran(nds, given + words(LOOKUP, operand, 0x800C, 0x8001))
		second = ran(nds, given + words(LOOKUP, operand, 0x8001, 0x800C))
		check(f"678 entry {index}: {want}", same(first) and same(second) and
		      (first["vars"][2], second["vars"][2]) == want, (first, second))
	for coins, answer in ((99, 0), (100, 1)):
		g = ran(nds, words(40, 0x8001, 100) + words(HAS, 0x800C, 0x8001), coins)
		check(f"681 100 with coins {coins}: {answer}", same(g) and g["vars"][2] == answer, g)
	for coins, left in ((1000, 700), (100, 100)):
		g = ran(nds, words(40, 0x8001, 300) + words(TAKE, 0x8001), coins)
		check(f"680 300 from coins {coins}: {left}", same(g) and g["coins"] == left, g)
	put = sn.ran(nds, words(40, 0x8001, 1234) + words(BUFFER)[:2] + bytes([1]) + words(0x8001) + bytes([1, 5]))
	puts = [e for e in put if e[0] != "cry"]
	cry = [e[1] for e in put if e[0] == "cry"]
	want = [SPACE] + sn.digits(1234)
	check("640 1 0x8001 1 5 with 1234: a space, then 1234, in buffer 1",
	      len(puts) == 1 and puts[0][1:] == (1, want) or (puts and puts[-1][2] == want and cry and cry[0] == puts[-1][0]),
	      put)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
