#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/game-scripts.md.

Three things are checked. First, the length of every command, two ways: read off the code that runs it (how many
operand bytes its handler takes from the script) and compared with the table in src/formats/gamescript.cpp. Second,
how a script number picks a file, read off the code and compared with the same source. Third, every script file of
the archive is walked from its entry points, following every jump and call, and every byte must be accounted for.

Prints ids and counts only, never the data. Usage: check_game_scripts.py ROM.nds"""
import collections
import pathlib
import re
import struct
import sys

from ndsfs import Narc, Rom

ROOT = pathlib.Path(__file__).resolve().parents[2]
SOURCE = ROOT / "src/formats/gamescript.cpp"
SCRIPTS = "fielddata/script/scr_seq.narc"
ZONE_TABLE, ZONES, ZONE_SIZE = 0x020E601C, 593, 24
COMMAND_TABLE, COMMANDS = 0x020EAC58, 840
# The overlay loaded beside the ARM9 code while scripts run: 30 handlers live in it (game-scripts.md).
FIELD_OVERLAY = 5
# Helpers that read a 2-byte and a 4-byte operand and move the script position past it.
READ16, READ32 = 0x0203E838, 0x0203E850
# The code that turns a script number into a file and an entry.
ID_MAP, ID_MAP_END = 0x0203EB20, 0x0203EF0C
ENTRY_END = 0xFD13
MOVE_END = 0xFE
END, RETURN, JUMP, IF_JUMP, CALL, IF_CALL, MOVE, START = 2, 27, 22, 28, 26, 29, 94, 461
# The one command whose handler reads in a loop (five 2-byte values between two more): 14 bytes, from the code.
LOOPED = {649: 14}
JUMPS, CALLS, ENDS, MOVES = {JUMP, IF_JUMP}, {CALL, IF_CALL, START}, {END, RETURN, JUMP}, {MOVE}


class Code:
	"""The ARM9 code and the field overlay, by RAM address."""

	def __init__(self, rom):
		h = rom.header
		self.arm9, self.base = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]], h.arm9[2]
		ov = next(o for o in rom.overlays if o.id == FIELD_OVERLAY)
		self.ov, self.ov_base = rom.file(ov.file_id), ov.ram

	def bytes(self, a, n):
		if self.base <= a and a + n <= self.base + len(self.arm9):
			return self.arm9[a - self.base:a - self.base + n]
		if self.ov_base <= a and a + n <= self.ov_base + len(self.ov):
			return self.ov[a - self.ov_base:a - self.ov_base + n]
		return None

	def h(self, a):
		b = self.bytes(a, 2)
		return struct.unpack("<H", b)[0] if b else None

	def w(self, a):
		b = self.bytes(a, 4)
		return struct.unpack("<I", b)[0] if b else None

	def call_target(self, a):
		"""Where a two-halfword Thumb call at `a` goes, or None if it is not one."""
		x, y = self.h(a), self.h(a + 2)
		if x is None or y is None or x & 0xF800 != 0xF000 or y & 0xF800 not in (0xF800, 0xE800):
			return None
		off = (x & 0x7FF) << 12 | (y & 0x7FF) << 1
		return a + 4 + (off - 0x800000 if off & 0x400000 else off)

	def operand_bytes(self, a):
		"""Operand bytes the instruction at `a` takes from the script, and its size. A call to a read helper takes 2 or
		4; an inline read adds a small constant to the script position (the word at +8 of the script context) and
		stores it back."""
		t = self.call_target(a)
		if t is not None:
			return {READ16: 2, READ32: 4}.get(t, 0), 4
		x = self.h(a)
		if x & 0xF800 == 0x6000 and (x >> 6) & 31 == 2:
			for back in (2, 4, 6, 8):
				y = self.h(a - back)
				if y & 0xFE00 == 0x1C00 and y & 7 == x & 7:
					return (y >> 6) & 7, 2
		return 0, 2

	def totals(self, start, limit=0x300):
		"""The operand bytes taken along every path from `start` to a return, a computed jump, or a loop."""
		out, stack, steps = set(), [(start, 0, frozenset())], 0
		while stack and steps < 4000:
			a, taken, seen = stack.pop()
			steps += 1
			while True:
				if a in seen or not start <= a <= start + limit or self.h(a) is None:
					out.add(taken)
					break
				seen = seen | {a}
				x = self.h(a)
				if x & 0xFF00 == 0xBD00 or x in (0x4770, 0x4487, 0x4697):
					out.add(taken)
					break
				n, size = self.operand_bytes(a)
				taken += n
				if x & 0xF000 == 0xD000 and (x >> 8) & 0xF < 14:
					off = x & 0xFF
					stack.append((a + 4 + 2 * (off - 256 if off & 0x80 else off), taken, seen))
				elif x & 0xF800 == 0xE000:
					off = x & 0x7FF
					a = a + 4 + 2 * (off - 2048 if off & 0x400 else off)
					continue
				a += size
		return out

	def id_map(self):
		"""(first number, file, message bank) for each range of script numbers, from the code that picks them: a
		chain of compares, each loading a file and a bank and subtracting the range's first number."""
		pool, a = set(), ID_MAP
		while a < ID_MAP_END:
			x = self.h(a)
			if x & 0xF800 == 0x4800:
				w = ((a + 4) & ~3) + (x & 0xFF) * 4
				pool.update(range(w, w + 4))
			a += 2
		a, r, out, cur = ID_MAP + 2, [None] * 8, [], None
		while a < ID_MAP_END:
			x, n = self.h(a), 2
			if a in pool:
				a += 2
				continue
			rd, rs = x & 7, (x >> 3) & 7
			if x & 0xF800 == 0x4800:
				r[(x >> 8) & 7] = self.w(((a + 4) & ~3) + (x & 0xFF) * 4)
			elif x & 0xF800 == 0x2000:
				r[(x >> 8) & 7] = x & 0xFF
			elif x & 0xF800 == 0x0000 and x and r[rs] is not None:
				r[rd] = r[rs] << ((x >> 6) & 31) & 0xFFFFFFFF
			elif x & 0xF800 == 0x0800 and r[rs] is not None:
				r[rd] = r[rs] >> ((x >> 6) & 31)
			elif x & 0xFE00 == 0x1C00:
				r[rd] = None if r[rs] is None else r[rs] + ((x >> 6) & 7)
			elif x & 0xFE00 == 0x1E00:
				r[rd] = None if r[rs] is None else r[rs] - ((x >> 6) & 7)
			elif x & 0xF000 == 0x3000 and r[(x >> 8) & 7] is not None:
				r[(x >> 8) & 7] += (x & 0xFF) * (1 if x & 0x0800 == 0 else -1)
			elif x & 0xFF00 == 0xD300:
				r[2] = r[3] = None
			elif self.call_target(a) is not None:
				cur = (self.call_target(a), r[2], r[3])
				n = 4
			elif x & 0xFE00 == 0x1A00 and cur is not None:
				out.append((r[0], cur[1], cur[2]))
				cur = None
			a += n
		return out


def source_tables():
	"""The command lengths and number ranges as src/formats/gamescript.cpp states them."""
	text = SOURCE.read_text()
	block = re.search(r"commandLengths\{\{(.*?)\}\}", text, re.S).group(1)
	lengths = [int(v) for v in re.findall(r"\d+", re.sub(r"//[^\n]*", "", block))]
	modes = {}
	for op, mb, default, cases in re.findall(r"\{(\d+), (\d), (\d+), \{\{([^}]*)\}\}\}", text):
		table = [int(v) for v in re.findall(r"-?\d+", cases)]
		modes[int(op)] = (int(mb), int(default), {k: v for k, v in enumerate(table) if v >= 0})
	ranges = [tuple(int(v) for v in t) for t in re.findall(r"\{(\d+), (\d+), (\d+)\},", re.search(
		r"numberRanges\{\{(.*?)\}\}", text, re.S).group(1))]
	return lengths, modes, ranges


class Script:
	"""One script file: entry points, commands reached, movement lists, and what is left."""

	def __init__(self, m, lengths, modes):
		self.m, self.lengths, self.modes = m, lengths, modes
		self.entries, o = [], 0
		while o + 2 <= len(m) and struct.unpack_from("<H", m, o)[0] != ENTRY_END:
			if o + 4 > len(m):
				raise ValueError("entry table runs off the file")
			self.entries.append(o + 4 + struct.unpack_from("<i", m, o)[0])
			o += 4
			if o >= min(self.entries):
				break
		self.marker = o + 2 <= len(m) and struct.unpack_from("<H", m, o)[0] == ENTRY_END
		self.header = o + 2 if self.marker else o
		self.commands, self.lists, self.problems = {}, set(), collections.Counter()

	def length(self, o):
		op = struct.unpack_from("<H", self.m, o)[0]
		if op >= len(self.lengths):
			return None
		if op in self.modes:
			mb, default, table = self.modes[op]
			if o + 2 + mb > len(self.m):
				return None
			mode = self.m[o + 2] if mb == 1 else struct.unpack_from("<H", self.m, o + 2)[0]
			return table.get(mode, default)
		return self.lengths[op]

	def target(self, o, n):
		return o + 2 + n + struct.unpack_from("<i", self.m, o + 2 + n - 4)[0]

	def flow(self, starts):
		todo = list(starts)
		while todo:
			o = todo.pop()
			while o not in self.commands:
				if not self.header <= o <= len(self.m) - 2:
					self.problems["a jump or entry outside the commands"] += 1
					break
				n = self.length(o)
				if n is None or o + 2 + n > len(self.m):
					self.problems["a command past the table or the file"] += 1
					break
				op = struct.unpack_from("<H", self.m, o)[0]
				self.commands[o] = (op, n)
				if op in JUMPS | CALLS:
					todo.append(self.target(o, n))
				elif op in MOVES:
					self.lists.add(self.target(o, n))
				if op in ENDS:
					break
				o += 2 + n

	def list_end(self, o, limit):
		"""End of the movement list at `o` (entries of action and count, the last FE), or None."""
		while o + 4 <= limit:
			action = struct.unpack_from("<H", self.m, o)[0]
			o += 4
			if action == MOVE_END:
				return o
		return None

	def used(self):
		u = bytearray(len(self.m))
		u[:self.header] = b"\1" * self.header
		for o, (_, n) in self.commands.items():
			for k in range(o, o + 2 + n):
				if u[k]:
					self.problems["bytes claimed twice"] += 1
				u[k] = 2
		for s in self.lists:
			e = self.list_end(s, len(self.m))
			if e is None:
				self.problems["a movement list without an end"] += 1
				continue
			for k in range(s, e):
				if u[k] == 2:
					self.problems["a movement list over commands"] += 1
				u[k] = 3
		return u

	def account(self):
		"""Walk from the entries; then explain what is left, as unreachable lists or commands, or padding."""
		self.flow(self.entries)
		dead = collections.Counter()
		while True:
			u, changed, k = self.used(), False, 0
			while k < len(self.m):
				if u[k]:
					k += 1
					continue
				e = k
				while e < len(self.m) and not u[e]:
					e += 1
				aligned = (k + 3) // 4 * 4
				if aligned < e and not any(self.m[k:aligned]):
					end = self.list_end(aligned, e)
					if end is not None and all(struct.unpack_from("<H", self.m, p)[0] <= MOVE_END
					                           for p in range(aligned, end, 4)):
						self.lists.add(aligned)
						dead["unreachable movement lists"] += end - aligned
						changed = True
						k = e
						continue
				o, ops = k, []
				while o + 2 <= e:
					n = self.length(o)
					if n is None or o + 2 + n > e or (not ops and not any(self.m[o:o + 2])):
						break
					ops.append(o)
					o += 2 + n
					if struct.unpack_from("<H", self.m, ops[-1])[0] in ENDS:
						break
				if ops and (struct.unpack_from("<H", self.m, ops[-1])[0] in ENDS or (o == e and e in self.commands)):
					self.flow(ops)
					dead["unreachable commands"] += o - k
					changed = True
				k = e
			if not changed:
				break
		u = self.used()
		left = [k for k in range(len(self.m)) if not u[k]]
		padding = [k for k in left if self.m[k] == 0]
		dead["zero bytes"] += len(padding)
		dead["unexplained"] += len(left) - len(padding)
		return dead


def level_script(m):
	"""(entries of type and value, rows of variable, value, script per table), every byte used, or raise ValueError."""
	entries, o = [], 0
	while True:
		if o >= len(m):
			raise ValueError("no end of the entry list")
		kind = m[o]
		if kind == 0:
			o += 1
			break
		if o + 5 > len(m):
			raise ValueError("entry past the end")
		entries.append((kind, struct.unpack_from("<I", m, o + 1)[0], o + 5))
		o += 5
	used, tables = o, []
	for kind, value, after in entries:
		if kind != 1:
			continue
		t, rows = after + value, []
		while True:
			if t + 2 > len(m):
				raise ValueError("table past the end")
			var = struct.unpack_from("<H", m, t)[0]
			if var == 0:
				t += 2
				break
			if t + 6 > len(m):
				raise ValueError("table row past the end")
			rows.append(struct.unpack_from("<3H", m, t))
			t += 6
		tables.append(rows)
		used = max(used, t)
	if any(m[used:]) or len(m) - used >= 4 and len(m) % 4:
		raise ValueError("bytes after the tables")
	return entries, tables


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

	code = Code(rom)
	handlers = [code.w(COMMAND_TABLE + 4 * k) for k in range(COMMANDS + 1)]
	claim(all(h & 1 and code.bytes(h & ~1, 2) for h in handlers[:COMMANDS]),
	      "command table: 840 entries, each Thumb code in the ARM9 or the field overlay")
	claim(not (handlers[COMMANDS] & 1 and code.bytes(handlers[COMMANDS] & ~1, 2)),
	      "command table: the word after the last is not a code address")
	claim(code.totals(READ16) == {2} and code.totals(READ32) == {4},
	      "read helpers: one takes 2 bytes from the script, the other 4")

	lengths, modes, ranges = source_tables()
	claim(len(lengths) == COMMANDS, "gamescript.cpp: a length for each of the 840 commands")
	for op in range(COMMANDS):
		t = code.totals(handlers[op] & ~1)
		if op in LOOPED:
			claim(lengths[op] == LOOPED[op], "the looping command: 14 bytes in gamescript.cpp")
			continue
		if op in modes:
			mb, default, table = modes[op]
			claim(min(t) >= mb, "commands with a mode: every path through the code reads the mode")
			continue
		claim(t == {lengths[op]}, "fixed-length commands: the handler takes exactly the stated operand bytes on every path")
	derived = code.id_map()
	claim(derived == ranges,
	      "script numbers: the ranges in gamescript.cpp are those the code picks")

	scripts = Narc(rom.file(ids[SCRIPTS]))
	h = rom.header
	arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
	base = ZONE_TABLE - h.arm9[2]
	zone_scripts = {struct.unpack_from("<H", arm9, base + ZONE_SIZE * z + 4)[0] for z in range(ZONES)}
	level_scripts = {struct.unpack_from("<H", arm9, base + ZONE_SIZE * z + 6)[0] for z in range(ZONES)}
	claim(not zone_scripts & level_scripts, "no file is both a zone's scripts and a zone's level scripts")
	totals, counts, ops = collections.Counter(), collections.Counter(), collections.Counter()
	for i in range(scripts.count):
		m = scripts.member(i)
		if i not in level_scripts and i not in zone_scripts and any(m):
			# Named by no zone: it is whichever kind it reads as.
			try:
				probe = Script(m, lengths, modes)
				probe.flow(probe.entries)
				as_level = bool(probe.problems)
			except ValueError:
				as_level = True
			if as_level:
				try:
					level_script(m)
					counts["unnamed level script files"] += 1
				except ValueError:
					claim(False, "files named by no zone read as commands or as level scripts")
					continue
		else:
			as_level = i in level_scripts
		if as_level:
			try:
				entries, tables = level_script(m)
			except ValueError:
				claim(False, "level scripts: entries, an end byte, tables of rows ended by 0, zero padding")
				continue
			claim(True, "level scripts: entries, an end byte, tables of rows ended by 0, zero padding")
			claim(all(1 <= k <= 4 for k, _, _ in entries), "level script entries: types 1-4")
			claim(sum(k == 1 for k, _, _ in entries) <= 1, "level scripts: at most one type 1 entry")
			counts["level script files"] += 1
			continue
		if not any(m):
			claim(len(m) in (4, 8), "empty files: one or two zero words")
			counts["empty files"] += 1
			continue
		try:
			s = Script(m, lengths, modes)
		except ValueError:
			claim(False, "script files: an entry table, then commands")
			continue
		claim(True, "script files: an entry table, then commands")
		claim(s.marker or s.header == min(s.entries, default=0),
		      "entry table: ended by FD13, or by the first entry's own position")
		claim(all(t % 4 == 0 for t in s.lists), "movement lists a command names start 4-aligned")
		dead = s.account()
		for what, n in s.problems.items():
			claim(False, f"walk: {what}")
		claim(not s.problems, "walk: no command past the table or the file, no overlap, every list ends")
		claim(dead["unexplained"] == 0, "every byte: header, commands, movement lists or zero padding")
		totals.update(dead)
		counts["script files"] += 1
		counts["entries"] += len(s.entries)
		counts["commands"] += len(s.commands)
		counts["movement lists"] += len(s.lists)
		ops.update(op for op, _ in s.commands.values())
	print(f"{scripts.count} files: {counts['script files']} of commands ({counts['entries']} entries, "
	      f"{counts['commands']} commands of {len(ops)} kinds, {counts['movement lists']} movement lists), "
	      f"{counts['level script files']} of level scripts ({counts['unnamed level script files']} named by no zone), "
	      f"{counts['empty files']} empty")
	print("  bytes not reached from an entry: " + ", ".join(f"{k} {v}" for k, v in sorted(totals.items())))
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
