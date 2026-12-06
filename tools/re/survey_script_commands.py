#!/usr/bin/env python3
"""Static evidence for what a script command does, for commands whose meaning is not yet run in the harness.

For each command asked for: the routines its handler calls (with how many of the 840 handlers call the same one),
the width of each operand in the order the handler reads them, each operand's range over every use in the ROM's
command files, and the commands that come right before and after it. Then the checks that game-scripts.md quotes:
every command 44 names a message below its file's bank's count, and every command 20 names an existing script of
number 2000 or more. Prints ids, counts and ranges only, never the data.

Usage: survey_script_commands.py ROM.nds [COMMAND,COMMAND,...]"""
import collections
import pathlib
import struct
import sys

from ndsfs import Narc, Rom
import check_game_scripts as g

QUEUE = [96, 104, 52, 97, 44, 49, 75, 76, 54, 55, 56, 188, 189, 20, 105, 645, 568, 394]
RETURNS = (0x4770,)


def straight_operands(code, a):
	"""Operand widths along the path that takes no conditional branch, in the order the handler reads them."""
	out, seen = [], set()
	while a not in seen and code.h(a) is not None and len(seen) < 300:
		seen.add(a)
		x = code.h(a)
		if x & 0xFF00 == 0xBD00 or x in RETURNS:
			break
		n, size = code.operand_bytes(a)
		if n:
			out.append(n)
		if x & 0xF800 == 0xE000:
			off = x & 0x7FF
			a = a + 4 + 2 * (off - 2048 if off & 0x400 else off)
			continue
		a += size
	return out


def callees(code, start, limit=0x300):
	"""Routines called directly by the handler at `start`, along every path."""
	out, stack, seen = [], [start], set()
	while stack:
		a = stack.pop()
		while a not in seen and start <= a <= start + limit and code.h(a) is not None:
			seen.add(a)
			x, t = code.h(a), code.call_target(a)
			if t is not None:
				if t not in out:
					out.append(t)
				a += 4
				continue
			if x & 0xFF00 == 0xBD00 or x in RETURNS:
				break
			if x & 0xF000 == 0xD000 and (x >> 8) & 0xF < 14:
				off = x & 0xFF
				stack.append(a + 4 + 2 * (off - 256 if off & 0x80 else off))
			elif x & 0xF800 == 0xE000:
				off = x & 0x7FF
				a = a + 4 + 2 * (off - 2048 if off & 0x400 else off)
				continue
			a += 2
	return out


def main():
	if len(sys.argv) not in (2, 3):
		print(__doc__)
		return 2
	want = [int(v) for v in sys.argv[2].split(",")] if len(sys.argv) == 3 else QUEUE
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	ids = {path: i for i, path in rom.names.items()}
	code = g.Code(rom)
	lengths, modes, ranges = g.source_tables()
	handlers = [code.w(g.COMMAND_TABLE + 4 * k) & ~1 for k in range(g.COMMANDS)]
	calls = {op: callees(code, handlers[op]) for op in range(g.COMMANDS)}
	callers = collections.defaultdict(set)
	for op, ts in calls.items():
		for t in ts:
			callers[t].add(op)

	narc = Narc(rom.file(ids[g.SCRIPTS]))
	scripts = {}
	for i in range(narc.count):
		try:
			s = g.Script(narc.member(i), lengths, modes)
			s.account()
		except ValueError:
			continue
		scripts[i] = s

	uses, operands = collections.Counter(), collections.defaultdict(list)
	before, after = collections.defaultdict(collections.Counter), collections.defaultdict(collections.Counter)
	for s in scripts.values():
		order = sorted(s.commands)
		for j, o in enumerate(order):
			op, n = s.commands[o]
			if op not in want:
				continue
			uses[op] += 1
			operands[op].append(bytes(s.m[o + 2:o + 2 + n]))
			if j:
				before[op][s.commands[order[j - 1]][0]] += 1
			if j + 1 < len(order):
				after[op][s.commands[order[j + 1]][0]] += 1

	for op in want:
		widths = straight_operands(code, handlers[op])
		print(f"command {op}: handler {handlers[op]:#x}, {uses[op]} uses, {lengths[op]} operand bytes")
		print("  calls:", ", ".join(f"{t:#x} (by {len(callers[t])})" for t in calls[op]) or "nothing")
		if widths and sum(widths) == lengths[op]:
			p = 0
			for w in widths:
				vs = [int.from_bytes(v[p:p + w], "little") for v in operands[op]]
				p += w
				numbers = [v for v in vs if v < 0x4000]
				span = f"{min(numbers)}-{max(numbers)}" if numbers else "none"
				print(f"  {w}-byte operand: {len(set(vs))} values; numbers {span}; {len(vs) - len(numbers)} at 0x4000 or more")
		print("  before:", ", ".join(f"{k} ({v})" for k, v in before[op].most_common(4)))
		print("  after:", ", ".join(f"{k} ({v})" for k, v in after[op].most_common(4)))

	# The message bank of each file: from the zone table, and from the ranges of script numbers.
	h = rom.header
	arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
	base = g.ZONE_TABLE - h.arm9[2]
	banks = collections.defaultdict(set)
	for z in range(g.ZONES):
		banks[struct.unpack_from("<H", arm9, base + g.ZONE_SIZE * z + 4)[0]].add(
			struct.unpack_from("<H", arm9, base + g.ZONE_SIZE * z + 8)[0])
	for _, f, b in ranges:
		banks[f].add(b)
	messages = Narc(rom.file(ids["msgdata/pl_msg.narc"]))
	count = {b: struct.unpack_from("<H", messages.member(b), 0)[0] for bs in banks.values() for b in bs}

	def common(number):
		for first, f, _ in sorted(ranges, reverse=True):
			if number >= first:
				return f in scripts and number - first < len(scripts[f].entries)
		return False

	checks = collections.Counter()
	for i, s in scripts.items():
		for o, (op, _) in s.commands.items():
			if op == 44:
				k = s.m[o + 2]
				checks["44: file with no bank" if not banks[i] else "44: below its bank's count" if all(
					k < count[b] for b in banks[i]) else "44: past its bank's count"] += 1
			elif op == 20:
				number = struct.unpack_from("<H", s.m, o + 2)[0]
				checks["20: an existing script of number 2000 or more" if number >= 2000 and common(number)
				       else "20: anything else"] += 1
	for k, v in sorted(checks.items()):
		print(f"{k}: {v}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
