#!/usr/bin/env python3
"""Check the claims marked confirmed in docs/re/move-animations.md about the move animations' scripts
(wazaeffect/we.arc, one member a move, and wazaeffect/we_sub.narc): each member is whole 32-bit words, and from its
first word every path through it, following the flow commands, reads only commands of the table, with their operands
inside the member, jumps that land inside it, and ends at command 4. Prints counts only, never the data.
Usage: check_move_animation.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import Narc, Rom

ARCHIVES = ("wazaeffect/we.arc", "wazaeffect/we_sub.narc")
# Operand words after each command word (move-animations.md, Commands); None for a command no script may reach.
OPERANDS = {
	0: 1, 1: 0, 2: 1, 3: 0, 4: 0, 5: 1, 8: 2, 10: 1, 11: 0, 12: 2, 13: 2, 14: 2, 15: 1, 16: 2, 17: 2, 18: 2, 19: 0,
	20: 0, 21: 1, 22: 2, 23: 1, 24: 5, 25: 4, 26: 3, 29: 0, 31: 2, 32: 1, 34: 3, 35: 5, 36: 5, 44: 1, 46: 3, 47: 4,
	48: 8, 49: 6, 50: 0, 51: 2, 52: 2, 53: 1, 56: 0, 57: 1, 58: 4, 59: 0, 60: 1, 61: 1, 62: 2, 63: 2, 64: 3, 65: 3,
	66: 1, 67: 0, 68: 1, 69: 1, 70: 5, 71: 1, 72: 1, 73: 2, 74: 2, 75: 3, 76: 2, 77: 2, 79: 2, 80: 1, 81: 2, 82: 3,
	83: 1, 84: 0,
}
END, CALL, RETURN, JUMP, BLOCK = 4, 10, 11, 15, 55
LIST, LONG_LIST = 45, 78          # 2 + n and 9 + n operands, n the word at operand 2 and 9
BRANCHES = {13: (1, 2), 14: (2,), 64: (2, 3), 70: (1, 2, 3, 4, 5), 71: (1,), 72: (1,)}  # operands holding offsets
FALLS_THROUGH = {14, 71, 72}
SOUNDS = {5, 22, 23, 24, 35, 36, 44, 65, 66}


def walk(words):
	"""Every command reached from word 0: their positions, or an error."""
	seen, todo = set(), [0]
	while todo:
		at = todo.pop()
		if at in seen:
			continue
		if not 0 <= at < len(words):
			return None, "a jump outside the member"
		seen.add(at)
		command = words[at]
		if command == BLOCK:
			if at + 1 >= len(words):
				return None, "an argument block that runs off the end"
			todo.append(at + 2 + words[at + 1])
			continue
		if command == LIST and at + 2 < len(words):
			size = 2 + words[at + 2]
		elif command == LONG_LIST and at + 9 < len(words):
			size = 9 + words[at + 9]
		elif command in OPERANDS:
			size = OPERANDS[command]
		else:
			return None, f"command {command}, not in the table"
		if at + size >= len(words):
			return None, f"command {command}'s operands run off the end"
		after = at + 1 + size
		if command == END or command == RETURN:
			continue
		if command in BRANCHES or command in (CALL, JUMP):
			for k in BRANCHES.get(command, (1,)):
				offset = words[at + k] - (1 << 32) if words[at + k] >> 31 else words[at + k]
				todo.append(at + k + offset)
			if command in FALLS_THROUGH or command == CALL:
				todo.append(after)
			continue
		todo.append(after)
	return seen, None


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	ids = {p: i for i, p in rom.names.items()}
	failed = False
	for name in ARCHIVES:
		narc = Narc(rom.file(ids[name]))
		counts, sounds, empty, bad = collections.Counter(), collections.Counter(), 0, []
		for m in range(narc.count):
			data = narc.member(m)
			if not data:
				empty += 1
				continue
			if len(data) % 4:
				bad.append((m, "not whole words"))
				continue
			words = list(struct.unpack(f"<{len(data) // 4}I", data))
			seen, error = walk(words)
			if error:
				bad.append((m, error))
				continue
			for at in seen:
				counts[words[at]] += 1
				if words[at] in SOUNDS:
					sounds[words[at]] += 1
		print(f"{name}: {narc.count} members, {empty} empty, {narc.count - empty - len(bad)} walked to their ends, "
		      f"{sum(counts.values())} commands reached, sound commands {dict(sorted(sounds.items()))}")
		for m, error in bad:
			print(f"  member {m}: {error}")
		failed = failed or bool(bad)
	print("FAIL" if failed else "ok")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
