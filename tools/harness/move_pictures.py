#!/usr/bin/env python3
"""The numbers the pictures of the moves stand on (docs/design/move-pictures.md, docs/re/particles.md). The player's
Turtwig uses each move on a wild Starly (audio_move_sounds.py's state).
Checked: the frames from a script's first command of its own to its last, by the command words it fetches; where its
emitters stand, by the record each running emitter points at; and with Tackle's effect made one still dot, where the
game draws a place, at two depths.
Interpreter, about 5 min.
usage: run.sh tools/harness/move_pictures.py ROM [dot]   (dot: the last part alone)"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "re")]
from audio_move_sounds import START, START_PANNED, make_state  # noqa: E402
from audio_move_waits import fetched, use  # noqa: E402
from check_particles import BLOCKS  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

MAIN, MAIN_SIZE, HEAP = 0x02000000, 0x400000, 0x200000
START_EMITTER = 0x020146F4  # its second argument is the emitter's number
OPENING, OWN_WORDS = 150, 46  # frames of the battle's own emitters; the words every script begins with
HEAD, RECORD, PLACE = 32, 88, -12  # the emitter's place, from its pointer to its record
# move: the script's end as tests/move_pictures_test.cpp has it, less the tasks command 4 still waits for
ENDS = {33: 52, 43: 76, 52: 38, 84: 118, 123: 100}
ATTACKER, TARGET = (-10240, -6400, 64), (10240, 3072, -5248)
# move: where one of its emitters stands. Leer's has -4128 added across.
PLACES = {33: TARGET, 52: TARGET, 45: ATTACKER, 43: (ATTACKER[0] + 4128, *ATTACKER[1:])}
DOT, MIDDLE = 172, (128, 96)
TACKLE, TACKLE_SOUND = 33, 1833


def record_ends(memory: bytes, at: int) -> int:
	bits, = struct.unpack_from("<I", memory, at)
	return at + RECORD + sum(size for _, bit, size in BLOCKS if bits >> bit & 1)


def running(nds: Nds, state: str, move: int) -> list[tuple[int, tuple]]:
	"""(the record's place in memory, where it stands) of each emitter that runs as the move's first one starts."""
	nds.load(state)
	start, started = nds.frame, []
	nds.hook("exec", START_EMITTER, lambda a, n: started.append(nds.frame))
	use(nds, move, False, lambda: any(f > start + OPENING for f in started))
	nds.hook("exec", START_EMITTER, None)
	nds.run(3)
	memory, out, at = nds.read(MAIN, MAIN_SIZE), [], -1
	while (at := memory.find(b" APS12_1", at + 1)) >= 0:
		record = at + HEAD
		for _ in range(struct.unpack_from("<H", memory, at + 8)[0]):
			pointer = struct.pack("<I", MAIN + record)
			p = memory.find(pointer, HEAP)
			while p >= 0:
				out.append((record, struct.unpack_from("<3i", memory, p + PLACE)))
				p = memory.find(pointer, p + 1)
			record = record_ends(memory, record)
	return out


def still_dot(offset: tuple[int, int, int]) -> bytes:
	"""An emitter's record: one magenta particle for 60 steps, with no speed and no blocks."""
	record = bytearray(RECORD)
	struct.pack_into("<I4i", record, 0, 1 << 14, *offset, 4096)
	struct.pack_into("<H", record, 34, 0x7C1F)
	struct.pack_into("<3ih", record, 36, 0, 0, 8 * DOT, 4096)
	struct.pack_into("<2H", record, 60, 1, 60)
	record[68:71] = bytes([1, 31, 128])
	return bytes(record)


def drawn(nds: Nds, state: str, offset: tuple[int, int, int]) -> tuple[int, int] | None:
	"""The right and the lower edge of the dot, whose quarter picture fills its lower right."""
	nds.load(state)
	nds.write(MAIN + FILE[0] + HEAD, still_dot(offset))
	nds.write(MAIN + FILE[1] + 16, bytes(4))  # and the other emitter bears none
	nds.run(20, render=6)  # the 3D picture needs the frames before it
	picture = bytes(nds.screens())
	dots = [(x, y) for y in range(192) for x in range(256)
			if (p := picture[(y * 256 + x) * 3:][:3]) and p[0] > 150 and p[2] > 150 and p[1] < 110]
	return (max(x for x, _ in dots), max(y for _, y in dots)) if dots else None


FILE: list[int] = []


def main() -> int:
	rom = Rom(Path(sys.argv[1]).read_bytes())
	archive = Narc(rom.file({p: i for i, p in rom.names.items()}["wazaeffect/we.arc"]))
	nds = Nds(sys.argv[1], jit=False)
	state = make_state(nds)
	failed = 0

	def check(name: str, right: bool, seen) -> None:
		nonlocal failed
		failed += not right
		print(f"{'ok  ' if right else 'FAIL'} {name}: {seen}", flush=True)

	alone = "dot" in sys.argv[2:]
	for move, end in () if alone else ENDS.items():
		script = archive.member(move)
		words = struct.unpack(f"<{len(script) // 4}I", script)
		run = [r for r in fetched(nds, state, move, False, script) if r[0] >= OWN_WORDS]
		last = next((f for w, f in run if words[w] == 4), None)
		check(f"move {move} ends after {end} frames", last is not None and abs(last - run[0][1] - end) <= 1,
			  last is not None and last - run[0][1])
	for move, place in () if alone else PLACES.items():
		seen = running(nds, state, move)
		check(f"move {move} has an emitter at {place}", any(p == place for _, p in seen), [p for _, p in seen])

	nds.load(state)
	# Tackle's sound comes 8 frames before its emitters, with its effect's file already in memory.
	heard: list = []
	for address in (START, START_PANNED):
		nds.hook("exec", address, lambda a, n: heard.append(nds.register("r0")))
	use(nds, TACKLE, False, lambda: TACKLE_SOUND in heard)
	for address in (START, START_PANNED):
		nds.hook("exec", address, None)
	memory = nds.read(MAIN, MAIN_SIZE)
	first = memory.find(b" APS12_1")
	FILE[:] = [first, record_ends(memory, first + HEAD)]
	here = str(Path(state).with_name("move-pictures-dot.dst"))
	nds.save(here)
	rest = drawn(nds, here, (0, 0, 0))
	check("the dot is drawn", rest is not None, rest)
	check("its depth moves nothing", drawn(nds, here, (0, 0, 10496)) == rest, rest)
	left = drawn(nds, here, (-TARGET[0], 0, 0))
	wide = TARGET[0] / DOT
	check(f"{TARGET[0]} units are {wide:.1f} dots across", bool(rest and left) and abs(rest[0] - left[0] - wide) <= 1, left)
	check("the screen's middle is the origin", left is not None and abs(left[0] - MIDDLE[0] - 7) <= 1, left)
	return failed != 0


if __name__ == "__main__":
	sys.exit(main())
