"""The Hall of Fame's chunk (docs/re/saves.md, The Hall of Fame) as command 655 reads it (script-commands/600-699.md,
Command 655), from the house state of script_commands.py. A save state brings back its own backup memory, so the
chunk is put in the game's buffer instead: the card read (0x02025AC0) is watched for its card offset (r0), and as the
footer check (0x020253E0, r1 the buffer) and the count reader (0x0202E174, r0 the buffer) start, the case's copy for
the last offset read is written over the buffer, 0x2AB0 bytes and the 16-byte footer (magic 0x20060623, the counter,
0x2AB0, id 0, CRC-16/CCITT over the 0x2ABE bytes before it). As the test-bed script's 73 starts, the script after it is
rewritten to set flag 0x964, `40 0x800C 77`, `655 0x800C` and a cry of 0x800C. Checked, each from a fresh load:
- copy A only, count 7: the reader runs and 655 gives 7;
- A with counter 1 and count 7, B with counter 2 and count 9: 9;
- A with counter 0, B with counter 0xFFFFFFFF: 7, 0 coming after 0xFFFFFFFF;
- A and B with counter 5, counts 7 and 9: 7;
- A only with a CRC one off: the reader does not run and 655 gives 0;
- no copy written: the same.
The explainer named the routines and the layout. About 2 min. usage: run.sh script_fame_chunk.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SIZE, COPY_A, COPY_B, MAGIC = 0x2AB0, 0x20000, 0x60000, 0x20060623
RING_AT, COUNT_AT, RING = 0x2AA8, 0x2AAC, 3
CARD_READ, CHECK, READER = 0x02025AC0, 0x020253E0, 0x0202E174
FAME_FLAG, SET_FLAG = 0x964, 30


def crc16(data: bytes) -> int:
	c = 0xFFFF
	for x in data:
		c ^= x << 8
		for _ in range(8):
			c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
	return c


def chunk(count: int, counter: int, bad_crc: bool = False) -> bytes:
	data = bytearray(SIZE)
	struct.pack_into("<II", data, RING_AT, RING, count)
	footer = struct.pack("<IIIH", MAGIC, counter, SIZE, 0)
	return bytes(data) + footer + struct.pack("<H", (crc16(bytes(data) + footer) + bad_crc) & 0xFFFF)


def ran(nds: Nds, copies: dict) -> dict:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, got, last = [0], {}, [None]

	def on73(addr, n):
		run = words(SET_FLAG, FAME_FLAG) + words(40, 0x800C, 77) + words(655, 0x800C)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(76, 0x800C, 0, 2))

	def put(register):
		def write(addr, n):
			if last[0] in copies:
				nds.write(nds.register(register), copies[last[0]])
			if addr == READER:
				got.setdefault("reader", frame[0])
		return write

	hooks = {sc.handler(nds, 73): on73, CARD_READ: lambda a, n: last.__setitem__(0, nds.register("r0")),
	         CHECK: put("r1"), READER: put("r0"), sc.CRY: lambda a, n: got.setdefault("cry", nds.register("r0"))}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	for f in range(300):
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

	cases = (("copy A only, count 7", {COPY_A: chunk(7, 1)}, 7, True),
	         ("B newer: 9", {COPY_A: chunk(7, 1), COPY_B: chunk(9, 2)}, 9, True),
	         ("A at 0 after B at 0xFFFFFFFF: 7", {COPY_A: chunk(7, 0), COPY_B: chunk(9, 0xFFFFFFFF)}, 7, True),
	         ("a tie keeps A: 7", {COPY_A: chunk(7, 5), COPY_B: chunk(9, 5)}, 7, True),
	         ("A's CRC one off: 0, no reader", {COPY_A: chunk(7, 1, bad_crc=True)}, 0, False),
	         ("no copy: 0, no reader", {}, 0, False))
	for name, copies, answer, reads in cases:
		g = ran(nds, copies)
		check(name, g.get("cry") == answer and ("reader" in g) == reads, g)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
