#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/sound.md: the sound archive's tables, and every sequence, bank and
wave archive in it, each read to the last byte. Prints ids and counts only, never names or data.
Usage: check_sound.py ROM.nds [ARCHIVE]   (ARCHIVE: the path in the ROM; data/sound/pl_sound_data.sdat by default)"""
import collections
import pathlib
import struct
import sys

from ndsfs import Rom

ARCHIVE = "data/sound/pl_sound_data.sdat"
KINDS = ("sequences", "sequence archives", "banks", "wave archives", "players", "groups", "stream players", "streams")
RECORD = {0: 12, 2: 12, 3: 4, 4: 8}  # fixed record sizes of INFO lists; groups are 4 + 8 a member
CLOCK = 16756991  # the timer rate a wave's timer is counted against (guess: the console's 33.5 MHz / 2)

# Sequence commands: how many argument bytes follow the command byte. Notes (below 0x80) and 0x80, 0x81 take
# variable-length numbers; see arguments().
FIXED = {0x93: 4, 0x94: 3, 0x95: 3, 0xA2: 0, 0xE0: 2, 0xE1: 2, 0xE3: 2, 0xFC: 0, 0xFD: 0, 0xFE: 2, 0xFF: 0}
FIXED.update({x: 3 for x in range(0xB0, 0xBE)})
FIXED.update({x: 1 for x in range(0xC0, 0xD8)})
OPEN, JUMP, CALL, RETURN, END, RANDOM, VARIABLE, IF = 0x93, 0x94, 0x95, 0xFD, 0xFF, 0xA0, 0xA1, 0xA2


class Bad(Exception):
	pass


def need(ok, what):
	if not ok:
		raise Bad(what)


def u8(b, o):
	need(0 <= o < len(b), "read past the end")
	return b[o]


def u16(b, o):
	need(0 <= o and o + 2 <= len(b), "read past the end")
	return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
	need(0 <= o and o + 4 <= len(b), "read past the end")
	return struct.unpack_from("<I", b, o)[0]


class Cover:
	"""Byte ranges of one file, each claimed once; at the end every byte must be claimed."""

	def __init__(self, data):
		self.data, self.marks = data, bytearray(len(data))

	def take(self, start, end, what):
		need(0 <= start <= end <= len(self.data), f"{what} outside the file")
		need(not any(self.marks[start:end]), f"{what} overlaps")
		self.marks[start:end] = b"\1" * (end - start)

	def zeros(self, start, end, what):
		need(not any(self.data[start:end]), f"{what}: not zero")
		self.take(start, end, what)

	def done(self, what):
		missing = [k for k, m in enumerate(self.marks) if not m]
		need(not missing, f"{what}: {len(missing)} bytes no part claims")


def header(f, tag, blocks, cov):
	"""The common 16-byte header of the files inside the archive: tag, FF FE, 1.0, size, 16, block count."""
	need(f[:4] == tag and f[4:6] == b"\xff\xfe" and u16(f, 6) == 0x0100 and u32(f, 8) == len(f), f"{tag}: header")
	need(u16(f, 12) == 16 and u16(f, 14) == blocks, f"{tag}: header size and block count")
	cov.take(0, 16, "header")


# --- sequences -------------------------------------------------------------------------------------------------------

def varlen(f, o):
	"""A number of up to four bytes, seven bits each, high bit set on all but the last. Returns its length."""
	for k in range(4):
		if u8(f, o + k) < 0x80:
			return k + 1
	raise Bad("variable-length number over 4 bytes")


def arguments(f, o, cmd, prefix):
	"""Argument bytes after the command byte at o - 1. A random prefix puts two 2-byte bounds, a variable prefix one
	variable byte, in place of the last argument."""
	last = None
	if cmd < 0x80:
		normal, last = 1 + varlen(f, o + 1), varlen(f, o + 1)
	elif cmd in (0x80, 0x81):
		normal = last = varlen(f, o)
	else:
		need(cmd in FIXED, f"sequences: command {cmd:#04x}")
		normal = FIXED[cmd]
		last = 2 if 0xB0 <= cmd <= 0xBD or 0xE0 <= cmd <= 0xE3 else 1 if normal else 0
	if prefix == RANDOM:
		need(last, "a random prefix before a command without arguments")
		return normal - last + 4
	if prefix == VARIABLE:
		need(last, "a variable prefix before a command without arguments")
		return normal - last + 1
	return normal


def command(f, o):
	"""(command, prefixes, argument offset, end) of the command at o."""
	prefixes = []
	cmd = u8(f, o)
	o += 1
	while cmd in (RANDOM, VARIABLE, IF):
		prefixes.append(cmd)
		cmd = u8(f, o)
		o += 1
	need(prefixes.count(RANDOM) + prefixes.count(VARIABLE) <= 1, "two argument prefixes")
	prefix = RANDOM if RANDOM in prefixes else VARIABLE if VARIABLE in prefixes else None
	n = arguments(f, o, cmd, prefix)
	need(o + n <= len(f), "command past the end")
	return cmd, prefixes, o, o + n


def sequence(f, cov, stats, base):
	"""Walks every track from the start: tracks opened, jumps and calls followed. Returns the offsets reached."""
	reached = set()
	todo = [base]
	while todo:
		o = todo.pop()
		while o not in reached:
			need(base <= o < len(f), "sequences: a target outside the data")
			reached.add(o)
			cmd, prefixes, a, end = command(f, o)
			stats["sequence commands", "note" if cmd < 0x80 else f"{cmd:#04x}"] += 1
			cov.take(o, end, "commands")
			for p in prefixes:
				stats["sequence prefixes", f"{p:#04x}"] += 1
			if cmd < 0x80 and not prefixes:
				need(f[a] < 128, "notes: velocity below 128")
			if cmd == OPEN:
				need(f[a] < 16, "open track: track 0-15")
			conditional = IF in prefixes
			if cmd == OPEN:
				todo.append(base + int.from_bytes(f[a + 1:a + 4], "little"))
			elif cmd in (JUMP, CALL):
				todo.append(base + int.from_bytes(f[a:a + 3], "little"))
			if cmd in (JUMP, RETURN, END) and not conditional:
				break
			o = end
	return reached


def unreached(f, cov, stats):
	"""What no track reaches: runs that decode as whole commands (left after a jump), then zeros to a multiple of 4."""
	k, n = 0, len(f)
	while k < n:
		if cov.marks[k]:
			k += 1
			continue
		s = k
		while k < n and not cov.marks[k]:
			k += 1
		if k == n and not any(f[s:k]) and k - s < 4:
			cov.zeros(s, k, "end padding")
			continue
		o = s
		while o < k:
			if o > s and k == n and not any(f[o:k]) and k - o < 4:
				break
			_, _, _, end = command(f, o)
			need(end <= k, "sequences: an unreached run that does not decode as whole commands")
			o = end
		cov.take(s, o, "unreached commands")
		cov.zeros(o, k, "end padding")
		stats["unreached command bytes"] += o - s


def sseq(f, stats):
	cov = Cover(f)
	header(f, b"SSEQ", 1, cov)
	need(f[16:20] == b"DATA" and u32(f, 20) == len(f) - 16 and u32(f, 24) == 28, "SSEQ: DATA block, data at 28")
	cov.take(16, 28, "DATA head")
	sequence(f, cov, stats, 28)
	unreached(f, cov, stats)
	cov.done("SSEQ")


# --- banks -----------------------------------------------------------------------------------------------------------

def region(f, o, stats, waves):
	"""One sound of an instrument: a 2-byte type then 10 bytes; a region of a drum set or key split."""
	kind = u16(f, o)
	need(kind in (0, 1, 2, 3), f"banks: region type {kind}")
	note(f, o + 2, kind, stats, waves)
	return o + 12


def note(f, o, kind, stats, waves):
	"""10 bytes: 2-byte wave (or duty, for PSG), 2-byte wave archive slot, base note, attack, decay, sustain,
	release, pan."""
	wave, slot = u16(f, o), u16(f, o + 2)
	base, attack, decay, sustain, release, pan = f[o + 4:o + 10]
	need(max(base, attack, decay, sustain, release, pan) < 128, "banks: note fields below 128")
	if kind == 1:
		need(slot < 4, "banks: wave archive slot 0-3")
		waves.append((slot, wave))
	elif kind == 2:
		need(wave < 7 and slot == 0, "banks: PSG duty 0-6")
	stats["bank sounds", kind] += 1


def sbnk(f, stats):
	"""Returns the (slot, wave) pairs its instruments play."""
	cov = Cover(f)
	header(f, b"SBNK", 1, cov)
	need(f[16:20] == b"DATA" and u32(f, 20) == len(f) - 16, "SBNK: DATA block")
	cov.take(16, 24, "DATA head")
	cov.zeros(24, 56, "SBNK reserved")
	n = u32(f, 56)
	cov.take(56, 60 + 4 * n, "instrument table")
	waves = []
	pos = 60 + 4 * n
	done = {}
	for i in range(n):
		kind, off, pad = u8(f, 60 + 4 * i), u16(f, 61 + 4 * i), u8(f, 63 + 4 * i)
		need(pad == 0, "instrument table: fourth byte zero")
		stats["instruments", kind] += 1
		if kind == 0:
			need(off == 0, "empty instrument: offset 0")
			continue
		if off in done:
			need(done[off] == kind, "instruments sharing data share a type")
			stats["instruments sharing data"] += 1
			continue
		done[off] = kind
		if kind in (1, 2, 3):
			note(f, off, kind, stats, waves)
			end = off + 10
		elif kind == 16:
			low, high = u8(f, off), u8(f, off + 1)
			need(low <= high < 128, "drum set: low <= high < 128")
			end = off + 2
			for _ in range(high - low + 1):
				end = region(f, end, stats, waves)
		elif kind == 17:
			tops = f[off:off + 8]
			count = next((k for k, t in enumerate(tops) if t == 0), 8)
			need(count > 0 and not any(tops[count:]), "key split: tops, then zeros")
			need(list(tops[:count]) == sorted(set(tops[:count])) and tops[count - 1] < 128, "key split: tops rise")
			end = off + 8
			for _ in range(count):
				end = region(f, end, stats, waves)
		else:
			raise Bad(f"instrument type {kind}")
		cov.take(off, end, "instrument")
		pos = max(pos, end)
	cov.zeros(pos, len(f), "SBNK end padding")
	need(len(f) - pos < 4 and len(f) % 4 == 0, "SBNK: padding to 4 only")
	cov.done("SBNK")
	return waves


# --- wave archives ---------------------------------------------------------------------------------------------------

def swar(f, stats):
	"""Returns the number of waves."""
	cov = Cover(f)
	header(f, b"SWAR", 1, cov)
	need(f[16:20] == b"DATA" and u32(f, 20) == len(f) - 16, "SWAR: DATA block")
	cov.take(16, 24, "DATA head")
	cov.zeros(24, 56, "SWAR reserved")
	n = u32(f, 56)
	cov.take(56, 60 + 4 * n, "wave table")
	pos = 60 + 4 * n
	for i in range(n):
		o = u32(f, 60 + 4 * i)
		need(o == pos, "waves follow one another")
		encoding, loop, rate, timer, start, length = struct.unpack_from("<BBHHHI", f, o)
		need(encoding in (0, 1, 2) and loop in (0, 1), "waves: encoding 0-2, loop 0-1")
		need(rate > 0 and abs(timer - CLOCK // rate) <= 1, "waves: timer is the clock over the rate")
		end = o + 12 + 4 * (start + length)
		cov.take(o, end, "wave")
		if encoding == 2:
			need(u8(f, o + 14) <= 88 and u8(f, o + 15) == 0, "ADPCM: step index 0-88, then 0")
			need(start >= 1, "ADPCM: the loop starts after the 4-byte head")
		stats["waves", ("PCM8", "PCM16", "ADPCM")[encoding], "loop" if loop else "once"] += 1
		pos = end
	need(pos == len(f), "SWAR: waves fill the file")
	cov.done("SWAR")
	return n


# --- the archive -----------------------------------------------------------------------------------------------------

def strings(b, cov, start, end):
	"""SYMB: 8 list offsets, lists of string offsets (0: no name), then the strings, then zeros."""
	lists = [u32(b, start + 8 + 4 * k) for k in range(8)]
	cov.take(start, start + 8 + 32, "SYMB head")
	cov.zeros(start + 40, start + 64, "SYMB reserved")
	pointers = []
	for k, lo in enumerate(lists):
		o = start + lo
		if k == 1:  # sequence archives: each entry an archive name and a list of its sequences' names
			n = u32(b, o)
			cov.take(o, o + 4 + 8 * n, "SYMB archive list")
			need(n == 0, "SYMB: no sequence archives")
			continue
		n = u32(b, o)
		cov.take(o, o + 4 + 4 * n, "SYMB list")
		pointers += [u32(b, o + 4 + 4 * i) for i in range(n)]
	at = None
	for p in sorted(set(p for p in pointers if p)):
		s = start + p
		need(at is None or s == at, "SYMB: strings follow one another")
		e = b.index(b"\0", s) + 1
		need(e <= end, "SYMB: string past the block")
		cov.take(s, e, "SYMB string")
		at = e
	cov.zeros(at, end, "SYMB padding")
	return len(pointers), sum(1 for p in pointers if p)


def main():
	if len(sys.argv) not in (2, 3):
		print(__doc__)
		return 2
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	path = sys.argv[2] if len(sys.argv) == 3 else ARCHIVE
	ids = {p: i for i, p in rom.names.items()}
	b = rom.file(ids[path])
	seen, bad, stats = collections.Counter(), collections.Counter(), collections.Counter()

	def claim(ok, what):
		seen[what] += 1
		if not ok:
			bad[what] += 1

	cov = Cover(b)
	try:
		header_ok = (b[:4] == b"SDAT" and b[4:6] == b"\xff\xfe" and u16(b, 6) == 0x0100 and u32(b, 8) == len(b)
		             and u16(b, 12) == 0x40 and u16(b, 14) == 4)
		claim(header_ok, "archive: header SDAT, FF FE, 1.0, its size, 0x40, 4 blocks")
		blocks = [(u32(b, 16 + 8 * k), u32(b, 20 + 8 * k)) for k in range(4)]
		cov.take(0, 48, "archive header")
		cov.zeros(48, 64, "archive header reserved")
		claim([b[o:o + 4] for o, _ in blocks] == [b"SYMB", b"INFO", b"FAT ", b"FILE"] and blocks[0][0] == 64 and
		      all(blocks[k][0] + blocks[k][1] == blocks[k + 1][0] for k in range(3)) and sum(blocks[3]) == len(b),
		      "archive: SYMB, INFO, FAT, FILE one after another, to the end")
		for o, s in blocks:
			claim(u32(b, o + 4) == s, "blocks: each block's own size is the header's")
		names, named = strings(b, cov, *(blocks[0][0], sum(blocks[0])))

		# INFO
		io, isz = blocks[1]
		cov.take(io, io + 40, "INFO head")
		cov.zeros(io + 40, io + 64, "INFO reserved")
		records = {}
		pos = io + 64
		for k in range(8):
			lo = io + u32(b, io + 8 + 4 * k)
			need(lo == pos, "INFO: lists and records one after another")
			n = u32(b, lo)
			cov.take(lo, lo + 4 + 4 * n, "INFO list")
			pos = lo + 4 + 4 * n
			recs = []
			for i in range(n):
				r = u32(b, lo + 4 + 4 * i)
				if r == 0:
					recs.append(None)
					continue
				need(io + r == pos, "INFO: records in list order, after their list")
				size = RECORD.get(k)
				if k == 5:
					size = 4 + 8 * u32(b, io + r)
				need(size is not None, f"INFO: a record of kind {k}")
				cov.take(pos, pos + size, "INFO record")
				recs.append(io + r)
				pos += size
			records[k] = recs
		cov.zeros(pos, io + isz, "INFO padding")
		need(io + isz - pos < 4, "INFO: padding under 4")
		for k, name in enumerate(KINDS):
			stats["INFO entries", name] += len(records[k])
			stats["INFO records", name] += sum(r is not None for r in records[k])

		# FAT and FILE
		fo, fsz = blocks[2]
		n = u32(b, fo + 8)
		claim(fsz == 12 + 16 * n, "FAT: 12 bytes, then 16 a file")
		cov.take(fo, fo + 12 + 16 * n, "FAT")
		fat = []
		for i in range(n):
			o, s = u32(b, fo + 12 + 16 * i), u32(b, fo + 16 + 16 * i)
			claim(b[fo + 20 + 16 * i:fo + 28 + 16 * i] == bytes(8), "FAT: the last 8 bytes of an entry zero")
			fat.append((o, s))
		lo, lsz = blocks[3]
		claim(u32(b, lo + 8) == n, "FILE: its count is the FAT's")
		cov.take(lo, lo + 12, "FILE head")
		pos = lo + 12
		for o, s in sorted(fat):
			claim(o % 32 == 0 and o - pos < 32, "files: each at the next multiple of 32")
			cov.zeros(pos, o, "file padding")
			cov.take(o, o + s, "file")
			pos = o + s
		cov.zeros(pos, len(b), "FILE end padding")
		cov.done("archive")
		claim(True, "archive: every byte in a part")
	except Bad as e:
		claim(False, f"archive read: {e}")
		fat, records = [], {}

	files = [b[o:o + s] for o, s in fat]
	kinds = {}
	waves = {}
	bank_waves = {}
	for i, f in enumerate(files):
		tag = bytes(f[:4])
		kinds[i] = tag
		try:
			if tag == b"SSEQ":
				sseq(f, stats)
			elif tag == b"SBNK":
				bank_waves[i] = sbnk(f, stats)
			elif tag == b"SWAR":
				waves[i] = swar(f, stats)
			else:
				raise Bad(f"file kind {tag!r}")
			claim(True, f"{tag.decode()}: read to the last byte")
		except Bad as e:
			claim(False, f"{tag.decode(errors='replace')}: read to the last byte")
			print(f"  failed: file {i}: {e}")
		stats["files", tag.decode(errors="replace")] += 1

	# Cross references
	banks = records.get(2, [])
	archives = records.get(3, [])
	players = records.get(4, [])
	for r in records.get(0, []):
		if r is None:
			continue
		file, bank, player = u16(b, r), u16(b, r + 4), b[r + 9]
		claim(kinds.get(file) == b"SSEQ" and u16(b, r + 2) == 0, "sequence records: an SSEQ file, then 0")
		claim(bank < len(banks) and banks[bank] is not None, "sequence records: a bank that exists")
		claim(player < len(players), "sequence records: a player that exists")
		claim(b[r + 10:r + 12] == b"\0\0", "sequence records: last 2 bytes zero")
		claim(max(b[r + 6], b[r + 7], b[r + 8]) < 128, "sequence records: volume and priorities below 128")
	for r in banks:
		if r is None:
			continue
		file = u16(b, r)
		slots = [u16(b, r + 4 + 2 * k) for k in range(4)]
		claim(kinds.get(file) == b"SBNK" and u16(b, r + 2) == 0, "bank records: an SBNK file, then 0")
		ok = True
		for slot, wave in bank_waves.get(file, []):
			a = slots[slot]
			wfile = u16(b, archives[a]) if a < len(archives) and archives[a] is not None else None
			ok = ok and wfile is not None and kinds.get(wfile) == b"SWAR" and wave < waves.get(wfile, 0)
		claim(ok, "banks: every wave an instrument plays is in the wave archive its slot names")
	for r in archives:
		if r is not None:
			claim(kinds.get(u16(b, r)) == b"SWAR" and u16(b, r + 2) == 0, "wave archive records: a SWAR file, then 0")

	print(f"{path}: {len(files)} files; {named} of {names} entries named in SYMB (names not printed)")
	for k, v in sorted(stats.items(), key=str):
		print(f"  {k}: {v}")
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
