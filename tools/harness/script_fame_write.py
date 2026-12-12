"""Command 176's Hall of Fame entry (script-commands/100-199.md, Command 176; saves.md, The Hall of Fame), from the
house state of script_commands.py, whose party is empty: as the test-bed script's 73 starts, the script after it is
rewritten to give the party a Pokémon of 387 at level 5, an egg of 390, and 390 at level 7 (`150 387 5 0 0x800C`,
`151 390 11`, `150 390 7 0 0x800C`), maybe set flag 0x964 (an earlier clear), then 176. A is pressed every 30 frames
from frame 400 to end the Hall of Fame scene. As script_fame_chunk.py does, a case's copy is written over the game's
buffer as the footer check (0x020253E0) starts during the load, and again as the add (0x0202DFA8, r0 the block)
starts unless it is a first clear, as the loader reads the chosen copy from the card once more after the checks
(and on a first clear the block is cleared before the add); the check's buffer (r1) is
kept, and once the write (0x02024458) starts the copies are no longer written. The buffer is read as the write starts (the entry added), and
its footer 60 frames later (the copies written). Checked, each from a fresh load:
- first clear (flag 0x964 clear), with a copy of count 7 at ring position 3 given: the block was cleared, so entry 0
  holds 387 (level 5) and then 390 (level 7), the egg left out and the other four records 0; position 1, count 1;
- flag 0x964 set, the copy of count 7 at position 3 and counter 4: entry 3 is the party's, position 4, count 8, and
  the footer's counter 5 (the loaded copy's and 1), its magic, size, id 0 and CRC as script_fame_chunk.py makes them;
- flag 0x964 set, position 29 and count 40: entry 29 is written and position wraps to 0, count 41;
- flag 0x964 set, count 9,999: no entry is written, and the position and count stay.
The explainer named the routines and the layout. About 4 min. usage: run.sh script_fame_write.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_fame_chunk as fc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GAME_CLEAR, FAME_FLAG, SET_FLAG = 176, 0x964, 30
WRITE, ADD = 0x02024458, 0x0202DFA8
ENTRY, RECORD = 0x16C, 0x3C
PRESS_FROM, PRESS_EVERY, LONGEST, AFTER = 400, 30, 4000, 60


def chunk(count: int, counter: int, ring: int) -> bytes:
	data = bytearray(fc.SIZE)
	struct.pack_into("<II", data, fc.RING_AT, ring, count)
	footer = struct.pack("<IIIH", fc.MAGIC, counter, fc.SIZE, 0)
	return bytes(data) + footer + struct.pack("<H", fc.crc16(bytes(data) + footer))


def ran(nds: Nds, flag: bool, copy: bytes | None) -> dict:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, got = [0], {}

	def on73(addr, n):
		party = words(150, 387, 5, 0, 0x800C) + words(151, 390, 11) + words(150, 390, 7, 0, 0x800C)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, party + (words(SET_FLAG, FAME_FLAG) if flag else b"") +
		          words(GAME_CLEAR) + words(2))

	def check(addr, n):
		if "write" in got:
			return
		got["buffer"] = nds.register("r1")
		if copy is not None:
			nds.write(got["buffer"], copy)

	def add(addr, n):
		# The loader reads the chosen copy from the card once more after the checks; the add (r0 the block) gets the
		# case's copy again, but for a first clear, whose block the caller has cleared by then.
		if copy is not None and flag and "write" not in got:
			nds.write(nds.register("r0"), copy[:fc.SIZE])

	def write(addr, n):
		if "write" not in got and "buffer" in got:
			got["write"] = frame[0]
			got["block"] = nds.read(got["buffer"], fc.SIZE)

	hooks = {sc.handler(nds, 73): on73, fc.CHECK: check, ADD: add, WRITE: write}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	for f in range(LONGEST):
		frame[0] = f
		if f == 4:
			nds.hold()
		if f >= PRESS_FROM and f % PRESS_EVERY == 0:
			nds.hold("a")
		if f >= PRESS_FROM and f % PRESS_EVERY == 2:
			nds.hold()
		nds.run(1)
		if "write" in got and f == got["write"] + AFTER:
			got["footer"] = nds.read(got["buffer"] + fc.SIZE, 16)
			break
	for a in hooks:
		nds.hook("exec", a, None)
	return got


def records(block: bytes, entry: int) -> list[tuple[int, int]]:
	base = ENTRY * entry
	return [struct.unpack_from("<HB", block, base + RECORD * k) for k in range(6)]


def ring(block: bytes) -> tuple[int, int]:
	return struct.unpack_from("<II", block, fc.RING_AT)


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	failed = 0

	def check(name, ok, got):
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	party = [(387, 5), (390, 7)] + [(0, 0)] * 4
	g = ran(nds, False, chunk(7, 4, 3))
	b = g.get("block", bytes(fc.SIZE))
	check("first clear: cleared, entry 0 the party without the egg", records(b, 0) == party and ring(b) == (1, 1),
	      (records(b, 0), ring(b), records(b, 3)[0]))
	g = ran(nds, True, chunk(7, 4, 3))
	b, foot = g.get("block", bytes(fc.SIZE)), g.get("footer", bytes(16))
	magic, counter, size, block_id, crc = struct.unpack("<IIIHH", foot)
	whole = b + foot[:14]
	check("count 7 at 3: entry 3, position 4, count 8", records(b, 3) == party and ring(b) == (4, 8),
	      (records(b, 3), ring(b)))
	check("footer: counter 5, magic, size, id 0, CRC", (magic, counter, size, block_id) == (fc.MAGIC, 5, fc.SIZE, 0)
	      and crc == fc.crc16(whole), (hex(magic), counter, hex(size), block_id, hex(crc), hex(fc.crc16(whole))))
	g = ran(nds, True, chunk(40, 4, 29))
	b = g.get("block", bytes(fc.SIZE))
	check("position 29: entry 29, wraps to 0, count 41", records(b, 29) == party and ring(b) == (0, 41),
	      (records(b, 29), ring(b)))
	g = ran(nds, True, chunk(9999, 4, 3))
	b = g.get("block", bytes(fc.SIZE))
	check("count 9,999: nothing added", records(b, 3)[0] == (0, 0) and ring(b) == (3, 9999), (records(b, 3), ring(b)))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
