#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/frontier-scripts.md.

The Battle Frontier's scripts (frontier/script/fr_script.narc) are walked from every entry, following every jump and
call, with the operand table of src/formats/frontier_script.cpp: every command reached must be in the table, no two
commands and no command and movement list may share bytes, every movement list must end, a command after a movement
list must start right after its end and a movement list after another at the next multiple of 4, and the bytes left over
are counted: list bodies, zero padding, code after an end that no entry reaches, and the rest (not checked). The command table and the scene table are read from overlay 104.

Prints ids and counts only, never the data. Usage: check_frontier_scripts.py ROM.nds"""
import collections
import pathlib
import re
import struct
import sys

from ndsfs import Narc, Rom

ROOT = pathlib.Path(__file__).resolve().parents[2]
SOURCE = ROOT / "src/formats/frontier_script.cpp"
SCRIPTS = "frontier/script/fr_script.narc"
MESSAGES = "msgdata/pl_msg.narc"
OVERLAY = 104
COMMAND_TABLE, COMMAND_COUNT_WORD, COMMANDS = 0x0223F674, 0x0223F63C, 204
SCENE_TABLE, SCENES, SCENE_STRIDE, SCENE_FILE, SCENE_MESSAGES = 0x0223F394, 17, 0x28, 0x0C, 0x0E
ENTRY_END = MOVE_END = LIST_END = 0xFD13
SIZES = {"h": 2, "w": 4, "b": 1, "x": 2, "v": 2, "W": 4}
END, CLOSE, SCENE_END, JUMP, BACK, MOVE = 1, 2, 4, 10, 13, 40
ENDS = {END, CLOSE, SCENE_END, JUMP, BACK}
LISTS = {34, 36, 42, 44}


def source_operands():
	text = SOURCE.read_text()
	block = text[text.index("kOperands{{"):text.index("}};", text.index("kOperands{{"))]
	return re.findall(r'"([hwbxvW]*)"', block)


def walk(f, operands, dead=False):
	"""Returns (commands by offset, list starts, movement lists by start, owner bytes) or raises ValueError. With
	`dead`, the code after each unreached end command is walked too, as it lies, so the lists it names are found."""
	o, entries = 0, []
	while o + 2 <= len(f) and struct.unpack_from("<H", f, o)[0] != ENTRY_END:
		if o + 4 > len(f):
			raise ValueError("entry table past the end")
		t = o + 4 + struct.unpack_from("<i", f, o)[0]
		if not 0 <= t < len(f):
			raise ValueError("entry outside the file")
		entries.append(t)
		o += 4
	if o + 2 > len(f) or not entries:
		raise ValueError("no entries, or no end of the entry table")
	owner = bytearray(len(f))
	owner[:o + 2] = b"H" * (o + 2)

	def take(a, b, what):
		for k in range(a, b):
			if owner[k]:
				raise ValueError(f"bytes at {k:#x} belong to two things")
			owner[k] = ord(what)

	commands, lists, moves, todo = {}, set(), {}, list(entries)
	while todo:
		pc = todo.pop()
		while pc not in commands:
			if pc + 2 > len(f):
				raise ValueError("a jump past the end")
			cid = struct.unpack_from("<H", f, pc)[0]
			if cid >= len(operands):
				raise ValueError(f"command {cid} past the table")
			n = sum(SIZES[k] for k in operands[cid])
			nxt = pc + 2 + n
			if nxt > len(f):
				raise ValueError("a command past the end")
			take(pc, nxt, "C")
			commands[pc] = cid
			q = pc + 2
			for k in operands[cid]:
				q += SIZES[k]
				if k == "W":
					t = q + struct.unpack_from("<i", f, q - 4)[0]
					if not 0 <= t < len(f):
						raise ValueError("a target outside the file")
					(lists.add(t) if cid in LISTS else todo.append(t))
				elif k == "w" and cid == MOVE:
					t = nxt + struct.unpack_from("<i", f, q - 4)[0]
					if not 0 <= t < len(f):
						raise ValueError("a movement outside the file")
					moves[t] = None
			if cid in ENDS:
				break
			pc = nxt
	while dead:
		dead = False
		for at in range(owner.index(0) if 0 in owner else len(f), len(f) - 3):
			if owner[at] or (at and not owner[at - 1]) or struct.unpack_from("<H", f, at)[0] not in ENDS:
				continue
			pc = at
			try:
				while pc + 2 <= len(f) and not owner[pc]:
					cid = struct.unpack_from("<H", f, pc)[0]
					if cid >= len(operands):
						break
					nxt = pc + 2 + sum(SIZES[k] for k in operands[cid])
					if nxt > len(f) or any(owner[pc:nxt]):
						break
					take(pc, nxt, "D")
					q = pc + 2
					for k in operands[cid]:
						q += SIZES[k]
						if k == "W" and cid in LISTS:
							lists.add(q + struct.unpack_from("<i", f, q - 4)[0])
						elif k == "w" and cid == MOVE:
							moves.setdefault(nxt + struct.unpack_from("<i", f, q - 4)[0], None)
					pc = nxt
			except ValueError:
				pass
			dead = True
			break
	for s in moves:
		if moves[s] is not None:
			continue
		q, steps = s, 0
		while True:
			if q + 2 > len(f):
				raise ValueError("a movement without its end")
			if struct.unpack_from("<H", f, q)[0] == MOVE_END:
				take(q, q + 2, "M")
				break
			if q + 4 > len(f):
				raise ValueError("a movement without its end")
			take(q, q + 4, "M")
			q, steps = q + 4, steps + 1
		moves[s] = steps
	return commands, lists, moves, owner


def after_movements(f, commands, moves, owner):
	"""For each movement list followed, past zero bytes only, by a reached command or another movement list, yields
	(what follows, whether it starts where the page says): a command right after the 0xFD13, a list at the next
	multiple of 4. Lists followed by bytes nothing owns are skipped."""
	for s, steps in sorted(moves.items()):
		end = s + 4 * steps + 2
		at = end
		while at < len(f) and not owner[at]:
			at += 1
		if at == len(f) or any(f[end:at]):
			continue
		if at in moves:
			yield "movement", at == (end + 3) & ~3
		elif at in commands:
			yield "command", at == end


def leftovers(f, lists, owner):
	"""Marks list bodies (from a list start to its 0xFD13) and counts the runs left: zero padding, and the rest."""
	kinds = collections.Counter()
	for s in sorted(lists):
		q = s
		while q + 2 <= len(f) and not owner[q] and struct.unpack_from("<H", f, q)[0] != LIST_END:
			owner[q] = ord("L")
			q += 1
		if q + 2 <= len(f) and not owner[q]:
			owner[q] = owner[q + 1] = ord("L")
	i = 0
	while i < len(f):
		if owner[i]:
			i += 1
			continue
		j = i
		while j < len(f) and not owner[j]:
			j += 1
		run = f[i:j]
		if not any(run):
			kinds["zero padding"] += 1
		else:
			kinds["unexplained"] += 1
		i = j
	return kinds


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	ids = {path: i for i, path in rom.names.items()}
	seen, bad = collections.Counter(), collections.Counter()

	def claim(ok, what):
		seen[what] += 1
		if not ok:
			bad[what] += 1

	ov = next(o for o in rom.overlays if o.id == OVERLAY)
	code, base = rom.file(ov.file_id), ov.ram

	def word(a):
		return struct.unpack_from("<I", code, a - base)[0]

	claim(not ov.compressed, "overlay 104 is stored uncompressed")
	claim(word(COMMAND_COUNT_WORD) == COMMANDS, "the engine's command count is 204")
	handlers = [word(COMMAND_TABLE + 4 * k) for k in range(COMMANDS)]
	claim(all(h & 1 and base <= (h & ~1) < base + len(code) for h in handlers),
	      "command table: 204 entries, each Thumb code in overlay 104")

	operands = source_operands()
	claim(len(operands) == COMMANDS, "frontier_script.cpp: operands for each of the 204 commands")

	narc = Narc(rom.file(ids[SCRIPTS]))
	claim(narc.count == 11, "fr_script.narc has 11 files")
	totals, used, left = collections.Counter(), set(), collections.Counter()
	for i in range(narc.count):
		f = narc.member(i)
		try:
			commands, lists, moves, owner = walk(f, operands, dead=True)
		except ValueError as e:
			claim(False, "every file walks: ids in the table, nothing shared, every movement ended")
			print(f"file {i}: {e}")
			continue
		claim(True, "every file walks: ids in the table, nothing shared, every movement ended")
		totals["commands"] += len(commands)
		totals["lists"] += len(lists)
		totals["movements"] += len(moves)
		used |= set(commands.values())
		for follows, ok in after_movements(f, commands, moves, owner):
			if follows == "command":
				claim(ok, "a command after a movement list starts right after its 0xFD13")
			else:
				claim(ok, "a movement list that another follows is padded to 4 bytes")
		kinds = leftovers(f, lists, owner)
		left += kinds

	claim(seen["a command after a movement list starts right after its 0xFD13"] > 0,
	      "some movement list is followed at once by a command")
	messages = Narc(rom.file(ids[MESSAGES]))
	for k in range(SCENES):
		row = SCENE_TABLE + SCENE_STRIDE * k - base
		file, bank = struct.unpack_from("<HH", code, row + SCENE_FILE)
		claim(file < narc.count and bank < messages.count, "each of the 17 scenes names a script file and a message bank")
	claim(struct.unpack_from("<HH", code, SCENE_TABLE + SCENE_STRIDE * 3 - base + SCENE_FILE)[0] == 1,
	      "scene 3 (the Battle Factory) runs file 1")

	print(f"walked: {totals['commands']} commands, {totals['lists']} lists, {totals['movements']} movement lists; "
	      f"{len(used)} of 204 ids used")
	print("left over: " + ", ".join(f"{n} runs of {k}" for k, n in sorted(left.items())))
	for what in seen:
		print(f"{'ok  ' if not bad[what] else 'FAIL'} {what}: {seen[what] - bad[what]} of {seen[what]}")
	return 1 if any(bad.values()) else 0


if __name__ == "__main__":
	sys.exit(main())
