#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/battle-scripts.md.

Two independent things are checked against each other. First, the code: for each of the 223 commands, the words its
handler takes from the script along every path, the arguments a message takes by its tag, and which operands are jump
offsets, all compared with the tables in src/formats/battlescript.cpp. Second, the data: every file of the three
script archives is walked with those tables, and every word must belong to exactly one command, every jump must land
on a command, and every script number a command names must exist. The archives' FAT ids are checked too.

Prints ids and counts only, never the data. Usage: check_battle_scripts.py ROM.nds"""
import collections
import pathlib
import re
import struct
import sys

from ndsfs import Narc, Rom

ROOT = pathlib.Path(__file__).resolve().parents[2]
SOURCE = ROOT / "src/formats/battlescript.cpp"
BATTLE_OVERLAY = 16
COMMAND_TABLE, COMMANDS = 0x0226E72C, 223
# Helpers: read one word and step past it; step n words (n in the second argument); read a message's number, tag and
# arguments; replace the running script by a file's script; run a file's script and come back.
READ, SKIP, MESSAGE = 0x02248AD0, 0x02248AF0, 0x0224ABEC
LOAD, CALL = 0x02248B00, 0x02248B08
# The message helper's switch on the tag: its table, and where each case's count is kept (r6).
MESSAGE_SWITCH, MESSAGE_CASES = 0x0224AC12, 61
# The game's table of archive paths, by archive number.
PATHS = 0x02100498
ARCHIVES = {0: "battle/skill/waza_seq.narc", 1: "battle/skill/sub_seq.narc", 30: "battle/skill/be_seq.narc"}
FAT_IDS = {0: 163, 1: 162, 30: 161}  # by archive number
# A handler's arguments: the battle in r0, the battle's state in r1.
STATE_REGISTER = 1
END, TO_EFFECT, LOAD_SUB, CALL_SUB, LOAD_FIXED = 222, 36, 35, 60, 37
REPEATS = {30, 218}


class Code:
	"""The ARM9 code and the battle overlay, by RAM address."""

	def __init__(self, rom):
		h = rom.header
		self.arm9, self.base = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]], h.arm9[2]
		ov = next(o for o in rom.overlays if o.id == BATTLE_OVERLAY)
		self.ov, self.ov_base = rom.file(ov.file_id), ov.ram
		self.memo = {}

	def bytes(self, a, n):
		if self.base <= a and a + n <= self.base + len(self.arm9):
			return self.arm9[a - self.base:a - self.base + n]
		if self.ov_base <= a and a + n <= self.ov_base + len(self.ov):
			return self.ov[a - self.ov_base:a - self.ov_base + n]
		return None

	def in_overlay(self, a):
		return self.ov_base <= a < self.ov_base + len(self.ov)

	def h(self, a):
		b = self.bytes(a, 2)
		return struct.unpack("<H", b)[0] if b else None

	def w(self, a):
		b = self.bytes(a, 4)
		return struct.unpack("<I", b)[0] if b else None

	def string(self, a):
		o = a - self.base
		return self.arm9[o:self.arm9.index(b"\0", o)].decode("latin-1")

	def call_target(self, a):
		x, y = self.h(a), self.h(a + 2)
		if x is None or y is None or x & 0xF800 != 0xF000 or y & 0xF800 != 0xF800:
			return None
		off = (x & 0x7FF) << 12 | (y & 0x7FF) << 1
		return a + 4 + (off - 0x800000 if off & 0x400000 else off)

	def skip_count(self, a):
		"""The constant the step helper called at `a` is given: `movs r1, #n`, or `movs r1, #n; mvns r1, r1` for
		-(n + 1). None when it is not a constant (a value read from the script)."""
		y, z = self.h(a - 2), self.h(a - 4)
		for back in (2, 4, 6, 8):
			y = self.h(a - back)
			if y == 0x43C9:
				for more in (2, 4, 6):
					z = self.h(a - back - more)
					if z & 0xFF00 == 0x2100:
						return -((z & 0xFF) + 1)
				return None
			if y & 0xFF00 == 0x2100:
				return y & 0xFF
			if self.call_target(a - back - 2) is not None or (y & 7 == 1 and y & 0xF000 != 0xD000):
				return None
		return None

	def switch(self, a):
		"""The cases of a Thumb switch ending in `add pc, rN` at `a`: the table of halfword offsets the code reads
		(`add rN, pc; ldrh rN, [rN, #k]`) and its size (`cmp rN, #max`). None when the pattern is not there."""
		n = (self.h(a) >> 3) & 7
		q = k = cases = None
		for back in range(2, 24, 2):
			y = self.h(a - back)
			if y & 0xF83F == 0x8800 | n | n << 3 and k is None:
				k = ((y >> 6) & 31) * 2
			if y == 0x4478 | n and q is None:
				q = a - back
			if y & 0xFF00 == 0x2800 | n << 8 and cases is None:
				cases = (y & 0xFF) + 1
		if None in (q, k, cases):
			return None
		out = []
		for c in range(cases):
			e = self.h(q + 4 + k + 2 * c)
			out.append(a + 4 + (e - 0x10000 if e & 0x8000 else e))
		return out

	def sub(self, t):
		if not self.in_overlay(t):
			return {(0, None, "")}
		if t not in self.memo:
			self.memo[t] = None
			self.memo[t] = self.totals(t)
		return self.memo[t] or {(0, None, "recursive")}

	def totals(self, start, limit=0xA00):
		"""(words taken, message position, how the path ended) along every path from `start`. A call to the read
		helper takes 1, to the step helper its constant (a negative constant runs the command again: nothing taken);
		a message takes 2 more and is noted with the words taken before it. Calls into the overlay are followed."""
		out, stack, steps = set(), [(start, 0, frozenset(), None)], 0
		while stack and steps < 20000:
			a, taken, seen, message = stack.pop()
			steps += 1
			while True:
				x = self.h(a)
				if a in seen or not start <= a <= start + limit or x is None:
					out.add((taken, message, "loop"))
					break
				seen = seen | {a}
				if x & 0xFF00 == 0xBD00 or x == 0x4770:
					out.add((taken, message, "return"))
					break
				t = self.call_target(a)
				if t is not None:
					if t == READ:
						taken += 1
					elif t == SKIP:
						c = self.skip_count(a)
						if c is None:
							out.add((taken, message, "jump"))
						elif c > 0:
							taken += c
						else:
							out.add((taken, message, f"repeat {c}"))
					elif t == MESSAGE:
						message, taken = taken, taken + 2
					else:
						vals = sorted({v[0] for v in self.sub(t)})
						for v in vals[1:]:
							stack.append((a + 4, taken + v, seen, message))
						taken += vals[0] if vals else 0
					a += 4
					continue
				if x & 0xF000 == 0xD000 and (x >> 8) & 0xF < 14:
					off = x & 0xFF
					stack.append((a + 4 + 2 * (off - 256 if off & 0x80 else off), taken, seen, message))
				elif x & 0xF800 == 0xE000:
					off = x & 0x7FF
					a = a + 4 + 2 * (off - 2048 if off & 0x400 else off)
					continue
				elif x & 0xFFC7 == 0x4487:
					cases = self.switch(a)
					if cases is None:
						out.add((taken, message, "computed"))
					for c in cases or []:
						stack.append((c, taken, seen, message))
					break
				elif x & 0xFF87 == 0x4700:
					lit = self.h(a - 2)
					if lit is not None and lit & 0xF800 == 0x4800 and (lit >> 8) & 7 == (x >> 3) & 7:
						t = self.w(((a - 2 + 4) & ~3) + (lit & 0xFF) * 4) & ~1
						for v in sorted({v[0] for v in self.sub(t)}):
							out.add((taken + v, message, "tail"))
					else:
						out.add((taken, message, "computed"))
					break
				a += 2
		return out

	def flow(self, start, limit=0xA00):
		"""Which read (1-based) reaches the step helper as its count, and the archive and script number given to the
		load and call helpers, followed through registers and stack slots along every path. A value loaded from the
		battle's state, or from an address the state plus a register gives, is ("state field",)."""
		state = {STATE_REGISTER: ("state",)}
		found, stack, steps = set(), [(start, 0, state, {}, frozenset())], 0
		while stack and steps < 20000:
			a, k, reg, stk, seen = stack.pop()
			steps += 1
			reg, stk = dict(reg), dict(stk)
			while True:
				x = self.h(a)
				if a in seen or not start <= a <= start + limit or x is None or x & 0xFF00 == 0xBD00 or x == 0x4770:
					break
				seen = seen | {a}
				t = self.call_target(a)
				if t is not None:
					if t == SKIP and (reg.get(1) or ("",))[0] == "read":
						found.add(("jump", reg[1][1]))
					if t in (LOAD, CALL):
						found.add(("load" if t == LOAD else "call", reg.get(1), reg.get(2)))
					k += 2 if t == MESSAGE else 1 if t == READ else 0
					for rr in (0, 1, 2, 3):
						reg.pop(rr, None)
					if t == READ:
						reg[0] = ("read", k)
					a += 4
					continue
				rd = val = None
				if x & 0xF800 == 0x2000:
					rd, val = (x >> 8) & 7, ("const", x & 0xFF)
				elif x & 0xFFC0 == 0x1C00:
					rd, val = x & 7, reg.get((x >> 3) & 7)
				elif x & 0xFF00 == 0x4600:
					rd, val = (x & 7) | ((x >> 4) & 8), reg.get((x >> 3) & 15)
				elif x & 0xF800 == 0x9000:
					stk[x & 0xFF] = reg.get((x >> 8) & 7)
				elif x & 0xF800 == 0x9800:
					rd, val = (x >> 8) & 7, stk.get(x & 0xFF)
				elif x & 0xFE00 == 0x1800:
					rd = x & 7
					if ("state",) in (reg.get((x >> 3) & 7), reg.get((x >> 6) & 7)):
						val = ("state",)
				elif x & 0xF000 == 0x5000 and (x & 0x0800 or x & 0xFE00 == 0x5600) or x & 0xF800 in (0x6800, 0x7800, 0x8800):
					rd = x & 7
					offset = reg.get((x >> 6) & 7) if x & 0xF000 == 0x5000 else None
					if ("state",) in (reg.get((x >> 3) & 7), offset):
						val = ("state field",)
				elif (x & 0xE000 == 0 or x & 0xF800 in (0x6800, 0x7800, 0x8800) or x & 0xF000 == 0x5000
				      or x & 0xFC00 == 0x4000 and x & 0x03C0 not in (0x0200, 0x0280, 0x02C0)):
					rd = x & 7
				elif x & 0xF000 == 0x3000 and x & 0xF800 != 0x2800 or x & 0xF000 == 0xA000 or x & 0xF800 == 0x4800:
					rd = (x >> 8) & 7
				if rd is not None:
					if val is None:
						reg.pop(rd, None)
					else:
						reg[rd] = val
				if x & 0xF000 == 0xD000 and (x >> 8) & 0xF < 14:
					off = x & 0xFF
					stack.append((a + 4 + 2 * (off - 256 if off & 0x80 else off), k, reg, stk, seen))
				elif x & 0xF800 == 0xE000:
					off = x & 0x7FF
					a = a + 4 + 2 * (off - 2048 if off & 0x400 else off)
					continue
				elif x & 0xFF80 == 0x4700 or x & 0xFF87 == 0x4487:
					break
				a += 2
		return found

	def message_arguments(self):
		"""Argument words by tag: each case of the helper's switch sets r6 (`movs r6, #n`) or keeps its 0, then
		reads r6 words in a loop."""
		out = []
		for c in range(MESSAGE_CASES):
			e = self.h(MESSAGE_SWITCH + 2 * c)
			a, n = MESSAGE_SWITCH + 2 + (e - 0x10000 if e & 0x8000 else e), 0
			x = self.h(a)
			if x & 0xFF00 == 0x2600:
				n = x & 0xFF
			out.append(n)
		return out


def source_tables():
	text = re.sub(r"//[^\n]*", "", SOURCE.read_text())
	def block(name):
		return re.search(name + r"\{\{(.*?)\}\};", text, re.S).group(1)
	words = [int(v) for v in re.findall(r"\d+", block("words"))]
	messages = {int(a): int(b) for a, b in re.findall(r"\{(\d+), (\d+)\}", block("messageCommands"))}
	arguments = [int(v) for v in re.findall(r"\d+", block("messageArguments"))]
	jumps = collections.defaultdict(set)
	for a, b in re.findall(r"\{(\d+), (\d+)\}", block("jumps")):
		jumps[int(a)].add(int(b))
	return words, messages, arguments, jumps


def length(w, at, words, messages, arguments):
	op = w[at]
	n = words[op]
	if op in messages:
		tag = w[at + messages[op] + 1] if at + messages[op] + 1 < len(w) else None
		if tag is None:
			raise ValueError("a message without its tag")
		n += arguments[tag] if tag < len(arguments) else 0
	if at + n > len(w):
		raise ValueError("a command past the end")
	return n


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
	claim(all(h & 1 and code.in_overlay(h & ~1) for h in handlers[:COMMANDS]),
	      "command table: 223 entries, each Thumb code in the battle overlay")
	claim(not (handlers[COMMANDS] & 1 and code.in_overlay(handlers[COMMANDS] & ~1)),
	      "command table: the word after the last is not a code address")
	for k, path in ARCHIVES.items():
		claim(code.string(code.w(PATHS + 4 * k)) == path, "archive numbers 0, 1 and 30 are the three script archives")

	read_code = [code.h(READ + 2 * k) for k in range(16)]
	claim(read_code[:8] == [0x1C01, 0x31B4, 0x6809, 0x0089, 0x1842, 0x2127, 0x0209, 0x5852],
	      "the read helper takes the word at the state's +0x2700 + 4 x (position at +0xB4)")
	loader = code.w(LOAD + 4) & ~1
	claim(code.h(loader + 0x10) == 0x2119 and code.h(loader + 0x12) == 0x0189 and code.h(loader + 0x14) == 0x4288,
	      "the script loader compares the file's size with 1,600 bytes (400 words)")

	words, messages, arguments, jumps = source_tables()
	print(f"  {len(jumps)} jump commands in battlescript.cpp")
	claim(len(words) == COMMANDS, "battlescript.cpp: a length for each of the 223 commands")
	claim(code.message_arguments() == arguments, "message arguments by tag: as the helper's switch reads them")
	# Followed once round its loop: two words, then one more each time round.
	claim({v[0] for v in code.totals(MESSAGE)} == {2, 3},
	      "the message helper reads the message number and the tag, then the arguments in a loop")
	steps_by_operand = {}
	for op in range(COMMANDS):
		h = handlers[op] & ~1
		t = code.totals(h)
		taken = {v[0] for v in t if not v[2].startswith("repeat")}
		repeats = {v[2] for v in t if v[2].startswith("repeat")}
		if op == END:
			claim(taken == {0},
			      "end (222): the handler moves no position and hands over to code outside the script")
			continue
		claim(taken - {0} == {words[op]},
		      "every command: each path that moves on takes exactly the stated words, the command word included")
		if 0 in taken:
			seen["commands that may wait: a path takes nothing, so the command runs again"] += 1
		if repeats:
			claim(op in REPEATS and repeats == {f"repeat {-words[op]}"},
			      "commands 30 and 218 step back by their own length to run again")
		mpos = {v[1] for v in t if v[1] is not None}
		claim(mpos == ({messages[op]} if op in messages else set()),
		      "message commands: the message is read at the stated operand, and only by them")
		f = code.flow(h)
		from_code = {v[1] for v in f if v[0] == "jump"}
		dynamic = any(v[2] == "jump" for v in t)
		claim(dynamic == (op in jumps), "jump commands: exactly those whose handler steps by a value from the script")
		if from_code:
			claim(from_code == jumps[op], "jump operands: those the code steps by, where it can be followed")
		elif op in jumps:
			steps_by_operand[op] = jumps[op]
		for kind, arch, number in (v for v in f if v[0] in ("load", "call")):
			if number is not None and number[0] == "read":
				claim((op, kind, arch, number[1]) in {(LOAD_SUB, "load", ("const", 1), 1), (CALL_SUB, "call", ("const", 1), 1)},
				      "script numbers from the script: only 35 (load) and 60 (call), operand 1, from archive 1")
	to_effect = {v for v in code.flow(handlers[TO_EFFECT] & ~1) if v[0] in ("load", "call")}
	claim({v[1] for v in to_effect} == {("const", 30)}, "36 loads from archive 30")
	claim({v[2] for v in to_effect} == {("state field",)}, "36 reads the script number from the battle's state")
	claim({v[0] for v in code.flow(handlers[LOAD_FIXED] & ~1)} == {"load"}, "37 replaces the running script")

	for k, p in ARCHIVES.items():
		claim(ids.get(p) == FAT_IDS[k], "the three archives' FAT ids are 163, 162 and 161")
	files = {k: Narc(rom.file(ids[p])) for k, p in ARCHIVES.items()}
	counts, used, lasts = collections.Counter(), collections.Counter(), collections.Counter()
	data_jumps = collections.defaultdict(lambda: None)
	for kind, narc in files.items():
		for i in range(narc.count):
			m = narc.member(i)
			claim(len(m) <= 1600, "every file at most 400 words")
			if len(m) % 4 or not m:
				claim(False, "files: a whole number of words")
				continue
			w = struct.unpack(f"<{len(m) // 4}I", m)
			at, starts, cmds = 0, set(), []
			try:
				while at < len(w):
					if w[at] >= COMMANDS:
						raise ValueError("a command past the table")
					starts.add(at)
					cmds.append(at)
					at += length(w, at, words, messages, arguments)
				claim(True, "every file: commands from the first word to the last, each word in one command")
			except ValueError:
				claim(False, "every file: commands from the first word to the last, each word in one command")
				continue
			starts.add(len(w))
			lasts[w[cmds[-1]]] += 1
			claim(w[cmds[-1]] in (END, TO_EFFECT, LOAD_SUB, LOAD_FIXED) or w[cmds[-1]] in jumps,
			      "every file ends with 222, 36, 35, 37 or a jump: no script runs off its end")
			for c in cmds:
				op = w[c]
				used[op] += 1
				end = c + length(w, c, words, messages, arguments)
				for p in jumps.get(op, ()):
					v = w[c + p]
					v = v - (1 << 32) if v & 0x80000000 else v
					claim(end + v in starts, "every jump lands on a command of its file or its end")
					if op in steps_by_operand:
						data_jumps[op] = (data_jumps[op] or 0) + 1
				if op in (LOAD_SUB, CALL_SUB):
					claim(w[c + 1] < files[1].count, "35 and 60 name a script of archive 1 that exists")
			counts[kind] += 1
			counts["commands"] += len(cmds)
	for op in steps_by_operand:
		seen[f"jump operands found by the data alone (command {op}: {data_jumps[op] or 0} uses)"] += 1
	print(f"{', '.join(f'archive {k}: {counts[k]} files' for k in ARCHIVES)}; {counts['commands']} commands of "
	      f"{len(used)} kinds; never used: {sorted(set(range(COMMANDS)) - set(used))}")
	print("  last commands: " + ", ".join(f"{k} {v}" for k, v in lasts.most_common()))
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
