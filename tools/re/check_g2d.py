#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/graphics-2d.md: every 2D file of the ROM (tiles, palettes, screens,
cells, cell animations), loose or in an archive, compressed or not, read to the last byte; and the scrambled sprite
tiles. Prints counts only, never the data. Usage: check_g2d.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import NARC_MAGIC, Malformed, Narc, Rom, lz10_member

TAGS = (b"RGCN", b"RLCN", b"RCSN", b"RECN", b"RNAN")
NO_SIZE = 0xFFFF
# The one file in an older layout: no byte order mark, and sizes that leave out 8 bytes.
OLD_FILE = "data/dp_areawindow.NCGR"
# Scrambled tiles: archive, and whether the key runs from the last word back to the first.
SCRAMBLED = {
	"poketool/pokegra/pl_pokegra.narc": False,
	"poketool/pokegra/pl_otherpoke.narc": False,
	"poketool/trgra/trfgra.narc": False,
	"poketool/trgra/trbgra.narc": False,
	"poketool/pokegra/pokegra.narc": True,
	"poketool/pokegra/otherpoke.narc": True,
}
# The first four members of each sprite archive are blank under another key; the rule reads them as noise.
OTHER_KEY = {(a, k) for a in ("poketool/pokegra/pl_pokegra.narc", "poketool/pokegra/pokegra.narc") for k in range(4)}
LINEAR = 1  # the tile chunk's layout word for an image stored row by row (scrambled ones are)
KEY_STEP = 0x4E6D
KEY_ADD = 0x6073
OTHER_KEY_ADD = 0xEDF9  # the constant under which the OTHER_KEY members unscramble to blank
BLANK_SHARE = 0.25  # unscrambled under the right key, at least this share of the words are 0
VERSION_1_0 = 0x0100  # the version of every palette, screen, cell and animation file
# Counts the page states, read off the ROM once and checked on each run.
PALETTES_WITH_10 = 2148  # palettes with 10 at offset 2 of TTLP, all battle sprite palettes
BATTLE_SPRITES = {a for a in SCRAMBLED if a.startswith("poketool/pokegra/")}
PALETTES_WITH_1 = 64  # palettes with 1 at offset 4 of TTLP, all of depth 4
ANIMATIONS_WITH_FRAME_VALUES = 10  # animation files with a non-zero TAAU frame value


class Bad(Exception):
	pass


def need(ok, what):
	if not ok:
		raise Bad(what)


class Cover:
	"""Byte ranges of one file, each claimed once; at the end every byte must be claimed."""

	def __init__(self, data):
		self.data = data
		self.marks = bytearray(len(data))

	def take(self, start, end, what):
		need(0 <= start <= end <= len(self.data), f"{what} outside the file")
		need(not any(self.marks[start:end]), f"{what} overlaps")
		self.marks[start:end] = b"\1" * (end - start)

	def pad(self, start, end, allowed, what):
		need(all(b in allowed for b in self.data[start:end]), f"{what}: padding bytes")
		self.take(start, end, what)

	def done(self):
		need(all(self.marks), "bytes no part claims")


def u16(b, o):
	need(o + 2 <= len(b), "read past the end")
	return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
	need(o + 4 <= len(b), "read past the end")
	return struct.unpack_from("<I", b, o)[0]


def chunks(b, cov, old=False):
	"""The common header and the chunks after it: [(tag, data start, data end)]. An old-style file (one in the ROM)
	stores zero for the byte order mark, and its file and chunk sizes count 8 bytes fewer than they hold."""
	short = 8 if old else 0
	need(len(b) >= 16 and b[4:6] == (b"\0\0" if old else b"\xff\xfe") and u16(b, 12) == 16, "common header")
	size, count = u32(b, 8) + short, u16(b, 14)
	need(size == len(b), "header size is the file's size")
	cov.take(0, 16, "header")
	out, o = [], 16
	for _ in range(count):
		need(o + 8 <= size, "chunk header past the end")
		n = u32(b, o + 4) + short
		need(n >= 8 and o + n <= size, "chunk size")
		cov.take(o, o + 8, "chunk header")
		out.append((b[o:o + 4], o + 8, o + n))
		o += n
	need(o == size, "chunks fill the file")
	return out, u16(b, 6)


def tiles(b, cov, stats, where):
	ch, version = chunks(b, cov, where == OLD_FILE)
	need(ch[0][0] == b"RAHC" and len(ch) in (1, 2), "tiles: RAHC, then maybe SOPC")
	_, d, e = ch[0]
	h, w, depth, mapping, layout, size, at = struct.unpack_from("<HHIIIII", b, d)
	need(depth in (3, 4), "tiles: depth 3 (4 bits) or 4 (8 bits)")
	need(at == 24 and d + 24 + size == e, "tiles: data at 24, to the chunk's end")
	per = 32 if depth == 3 else 64
	need(size % per == 0, "tiles: whole tiles")
	need((h == NO_SIZE) == (w == NO_SIZE), "tiles: both sizes given or neither")
	need((h == NO_SIZE) == (mapping != 0), "tiles: sizes given exactly when the mapping word is 0")
	need(mapping in (0, 0x10, 0x100010, 0x200010), "tiles: mapping word")
	need(layout in ((0, 1) if mapping == 0 else (0, 0x100)), "tiles: layout word 0 or 1 with sizes, 0 or 0x100 without")
	if h != NO_SIZE:
		need(h * w * per == size, "tiles: height x width tiles fill the data")
	cov.take(d, d + 24, "tiles header")
	cov.take(d + 24, e, "tiles data")
	stats["tiles", depth, h != NO_SIZE] += 1
	if len(ch) == 2:
		tag, d2, e2 = ch[1]
		need(tag == b"SOPC" and e2 - d2 == 8 and u32(b, d2) == 0, "SOPC: 8 bytes, the first 4 zero")
		sw, sh = struct.unpack_from("<HH", b, d2 + 4)
		need(sw * sh * per == size and (h == NO_SIZE or (sw, sh) == (w, h)), "SOPC: its width x height tiles fill the data")
		need(version == 0x0101, "SOPC: version 1.1")
		cov.take(d2, e2, "SOPC")
		stats["tiles with SOPC"] += 1
	else:
		need(version in (0x0100, 0x0101), "tiles: version")
	return depth, h, w, layout, b[d + 24:e]


def palettes(b, cov, stats):
	ch, _ = chunks(b, cov)
	need(ch[0][0] == b"TTLP" and len(ch) in (1, 2), "palettes: TTLP, then maybe PMCP")
	_, d, e = ch[0]
	depth, high, ext, declared, at = struct.unpack_from("<HHIII", b, d)
	need(depth in (3, 4) and high in (0, 10) and ext in (0, 1) and at == 16, "palettes: header words")
	cov.take(d, d + 16, "palettes header")
	have = e - d - 16
	need(have % 32 == 0, "palettes: whole 16-colour rows")
	cov.take(d + 16, e, "colours")
	stats["palettes declared size differs"] += declared != have
	if len(ch) == 2:
		tag, d2, e2 = ch[1]
		n, beef, at2 = struct.unpack_from("<HHI", b, d2)
		need(tag == b"PMCP" and beef == 0xBEEF and at2 == 8, "PMCP: count, BEEF, 8")
		need(e2 - d2 == 8 + 2 * n, "PMCP: size")
		ids = struct.unpack_from(f"<{n}H", b, d2 + 8)
		need(list(ids) == sorted(set(ids)) and max(ids) < 16, "PMCP: slots ascending, below 16")
		need(have == n * (32 if depth == 3 else 512), "PMCP: one palette of the depth's size per slot")
		cov.take(d2, e2, "PMCP")
		stats["palettes with PMCP"] += 1
	else:
		need(have in (32, 512, 8192), "palettes without PMCP: 16, 256 or 16 x 256 colours")
	stats["palettes with 10 at offset 2"] += high == 10
	stats["palettes with 1 at offset 4"] += ext == 1
	stats["palettes with 1 at offset 4, depth 4"] += ext == 1 and depth == 4
	return high


def screen(b, cov, stats):
	ch, _ = chunks(b, cov)
	need(len(ch) == 1 and ch[0][0] == b"NRCS", "screens: one NRCS chunk")
	_, d, e = ch[0]
	w, h, kind, size = struct.unpack_from("<HHII", b, d)
	need(kind in (0, 1, 2, 0x10001, 0x20002), "screens: kind word")
	need(w % 8 == 0 and h % 8 == 0, "screens: whole tiles")
	esize = 1 if kind == 0x10001 else 2
	need(size == (w // 8) * (h // 8) * esize, "screens: one entry per tile")
	cov.take(d, d + 12, "screen header")
	cov.take(d + 12, d + 12 + size, "screen entries")
	need(e - (d + 12 + size) < 4, "screens: under 4 bytes of padding")
	cov.pad(d + 12 + size, e, (0,), "screen pad")
	stats["screens", hex(kind)] += 1


def labels(b, cov, start, end):
	"""LBAL: n offsets, then n strings one after another, then zero padding under 4 bytes. Returns n."""
	body = b[start:end]
	found = []
	for n in range(len(body) // 4 + 1):
		offs = struct.unpack_from(f"<{n}I", body, 0)
		pos, ok = 0, True
		strings = body[4 * n:]
		for x in offs:
			k = strings.find(b"\0", pos)
			if x != pos or k < 0:
				ok = False
				break
			pos = k + 1
		if ok and len(strings) - pos < 4 and not any(strings[pos:]):
			found.append((n, pos))
	need(len(found) == 1, "labels: one reading")
	n, pos = found[0]
	cov.take(start, start + 4 * n + pos, "labels")
	cov.pad(start + 4 * n + pos, end, (0,), "labels pad")
	return n


def tail(b, cov, ch):
	"""LBAL and TXEU after the bank chunk."""
	need([c[0] for c in ch[1:]] == [b"LBAL", b"TXEU"], "LBAL and TXEU follow")
	labels(b, cov, ch[1][1], ch[1][2])
	_, d, e = ch[2]
	need(e - d == 4 and u32(b, d) == 0, "TXEU: 4 zero bytes")
	cov.take(d, e, "TXEU")


def attributes_per_item(b, cov, at, n, what):
	"""TACU: count, 1, 8, then per item an offset to a 4-byte value."""
	tag, size = b[at:at + 4], u32(b, at + 4)
	d = at + 8
	need(tag == b"TACU" and u16(b, d) == n and u16(b, d + 2) == 1 and u32(b, d + 4) == 8, f"{what}: TACU header")
	need(size == 16 + 8 * n, f"{what}: TACU size")
	cov.take(at, d + 8 + 4 * n, f"{what} TACU table")
	for i in range(n):
		o = u32(b, d + 8 + 4 * i)
		need(u32(b, d + o) == 0, f"{what}: TACU values zero")
		cov.take(d + o, d + o + 4, f"{what} TACU value")
	return at + size


def cells(b, cov, stats):
	ch, _ = chunks(b, cov)
	need(ch[0][0] == b"KBEC", "cells: KBEC first")
	_, d, e = ch[0]
	n, ext, at, mapping, vram, zero, user = struct.unpack_from("<HHIIIII", b, d)
	need(ext in (0, 1) and at == 24 and zero == 0 and mapping in (0, 1, 2), "cells: header words")
	cov.take(d, d + 24, "cells header")
	rec = 16 if ext else 8
	table = d + at
	cov.take(table, table + rec * n, "cell records")
	oam = table + rec * n
	end = oam
	for i in range(n):
		count, _, off = struct.unpack_from("<HHI", b, table + rec * i)
		need(off == end - oam, "cells: each cell's OAM follows the one before")
		cov.take(oam + off, oam + off + 6 * count, "OAM")
		for j in range(count):
			need(u16(b, oam + off + 6 * j) >> 14 != 3, "OAM: shape 0-2")
		end = oam + off + 6 * count
		if ext:
			xmax, ymax, xmin, ymin = struct.unpack_from("<hhhh", b, table + rec * i + 8)
			need(xmin <= xmax and ymin <= ymax or not count, "cells: bounds hold min <= max (empty cells excepted)")
		stats["OAM entries"] += count
	nxt = d + vram if vram else d + user if user else e
	need(nxt - end in (0, 2), "cells: 0 or 2 bytes of padding after the OAM")
	cov.pad(end, nxt, (0,), "OAM pad")
	if vram:
		v = d + vram
		biggest, off = u32(b, v), u32(b, v + 4)
		need(off == 8, "VRAM transfer: table at 8")
		cov.take(v, v + 8 + 8 * n, "VRAM transfer")
		start = 0
		sizes = []
		for i in range(n):
			o, size = struct.unpack_from("<II", b, v + 8 + 8 * i)
			need(o == start, "VRAM transfer: each cell's tiles follow the one before")
			start += size
			sizes.append(size)
		need(biggest == max(sizes), "VRAM transfer: first word is the largest size")
		need(v + 8 + 8 * n == (d + user if user else e), "VRAM transfer: to the next part")
		stats["cells with VRAM transfer"] += 1
	if user:
		need(attributes_per_item(b, cov, d + user, n, "cells") == e, "cells: TACU to the chunk's end")
		stats["cells with TACU"] += 1
	tail(b, cov, ch)
	stats["cells"] += n


ELEMENT = {0: 2, 1: 16, 2: 8}


def animations(b, cov, stats):
	ch, _ = chunks(b, cov)
	need(ch[0][0] == b"KNBA", "animations: KNBA first")
	_, d, e = ch[0]
	n, frames, at, frame_at, data_at, zero, user = struct.unpack_from("<HHIIIII", b, d)
	need(at == 24 and zero == 0 and frame_at == at + 16 * n and data_at == frame_at + 8 * frames, "animations: header")
	cov.take(d, d + 24, "animations header")
	cov.take(d + at, d + frame_at, "sequences")
	cov.take(d + frame_at, d + data_at, "frames")
	elements = {}
	total = 0
	for i in range(n):
		count, loop, kind, one, mode, first = struct.unpack_from("<HHHHII", b, d + at + 16 * i)
		need(kind in ELEMENT and one == 1 and mode in (1, 2), "sequences: kind 0-2, 1, mode 1-2")
		need(loop < count and first == 8 * total, "sequences: loop frame inside, frames in order")
		for f in range(count):
			off, duration, beef = struct.unpack_from("<IHH", b, d + frame_at + first + 8 * f)
			need(beef == 0xBEEF, "frames: BEEF")
			need(off % 2 == 0, "frames: element at an even offset")
			need(elements.setdefault(off, kind) == kind, "frames: an element is of one kind")
		total += count
	need(total == frames, "sequences' frames add up")
	area = d + data_at
	pos = 0
	end = (d + user if user else e) - area
	for off in sorted(elements):
		need(off >= pos, "elements: overlap")
		cov.pad(area + pos, area + off, (0xCC,), "element pad")
		size = ELEMENT[elements[off]]
		cov.take(area + off, area + off + size, "element")
		if elements[off] == 2:
			need(u16(b, area + off + 2) == 0xBEEF, "elements of kind 2: BEEF after the cell index")
		pos = off + size
	need(end - pos in (0, 2), "elements: 0 or 2 bytes of padding at the end")
	cov.pad(area + pos, area + end, (0xCC, 0), "element pad")
	if user:
		u = d + user
		tag, size = b[u:u + 4], u32(b, u + 4)
		ud = u + 8
		any_value = False
		need(tag == b"TAAU" and u16(b, ud) == n and u16(b, ud + 2) == 1 and u32(b, ud + 4) == 8, "TAAU header")
		cov.take(u, ud + 8 + 12 * n, "TAAU table")
		for i in range(n):
			count, beef, value, listed = struct.unpack_from("<HHII", b, ud + 8 + 12 * i)
			need(beef == 0xBEEF and u32(b, ud + value) == 0, "TAAU: BEEF, sequence value zero")
			cov.take(ud + value, ud + value + 4, "TAAU value")
			cov.take(ud + listed, ud + listed + 4 * count, "TAAU frame list")
			for f in range(count):
				o = u32(b, ud + listed + 4 * f)
				stats["TAAU frame values not zero"] += u32(b, ud + o) != 0
				any_value = any_value or u32(b, ud + o) != 0
				cov.take(ud + o, ud + o + 4, "TAAU frame value")
		need(u + size == e, "TAAU: to the chunk's end")
		stats["animations with TAAU"] += 1
		stats["animations with a non-zero TAAU frame value"] += any_value
	tail(b, cov, ch)
	stats["animation frames"] += frames


def unscramble(words, backward, add=KEY_ADD):
	"""The 16-bit key: starts at the first stored word (or the last, backward) and steps k = k * 0x4E6D + add."""
	out = list(words)
	order = range(len(out) - 1, -1, -1) if backward else range(len(out))
	k = out[order[0]]
	for i in order:
		out[i] ^= k
		k = (k * KEY_STEP + add) & 0xFFFF
	return out


def zero_share(words):
	return sum(1 for x in words if x == 0) / len(words)


def instances(rom):
	"""(where, archive, index, bytes, compressed) for every tagged 2D file."""
	stack = []
	for i in range(len(rom.files)):
		f, name = rom.file(i), rom.names.get(i, "")
		if f[:4] == NARC_MAGIC:
			stack.append((name, f))
		elif f[:4] in TAGS:
			yield name, None, None, f, False
	while stack:
		name, f = stack.pop()
		a = Narc(f)
		for k in range(a.count):
			m = a.member(k)
			if m[:4] == NARC_MAGIC:
				stack.append((f"{name}#{k}", m))
				continue
			out = lz10_member(m)
			if out is not None and out[:4] in TAGS:
				yield f"{name}#{k}", name, k, out, True
			elif m[:4] in TAGS:
				yield f"{name}#{k}", name, k, m, False


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	seen, bad, stats = collections.Counter(), collections.Counter(), collections.Counter()
	failures = []

	def claim(ok, what):
		seen[what] += 1
		if not ok:
			bad[what] += 1

	readers = {b"RLCN": palettes, b"RCSN": screen, b"RECN": cells, b"RNAN": animations}
	for where, archive, index, b, compressed in instances(rom):
		tag = b[:4]
		cov = Cover(b)
		stats[tag.decode(), "compressed" if compressed else "stored"] += 1
		try:
			if tag == b"RGCN":
				depth, h, w, layout, data = tiles(b, cov, stats, where)
				backward = SCRAMBLED.get(archive)
				if backward is not None and layout == LINEAR:
					need(depth == 3, "scrambled tiles are 4 bits")
					words = struct.unpack(f"<{len(data) // 2}H", data)
					zero = zero_share(unscramble(words, backward))
					if (archive, index) in OTHER_KEY:
						claim(zero < 0.01, "scrambled tiles: the blank members of another key read as noise")
						other = zero_share(unscramble(words, backward, OTHER_KEY_ADD))
						claim(other >= BLANK_SHARE, "scrambled tiles: the blank members, under 0xEDF9 in place of 0x6073, at least a quarter 0")
					else:
						claim(zero >= BLANK_SHARE, "scrambled tiles: unscrambled, at least a quarter of the words are 0 (a wrong key: about none)")
					stats["scrambled", archive.rsplit("/", 1)[-1]] += 1
				elif backward is not None:
					stats["unscrambled in a scrambling archive"] += 1
			else:
				claim(u16(b, 6) == VERSION_1_0, "palettes, screens, cells and animations: version 1.0")
				if readers[tag](b, cov, stats) == 10 and tag == b"RLCN":
					claim(archive in BATTLE_SPRITES, "palettes with 10 at offset 2: all in the battle sprite archives")
			cov.done()
			claim(True, f"{tag.decode()}: read to the last byte")
		except (Bad, Malformed, struct.error, IndexError) as e:
			claim(False, f"{tag.decode()}: read to the last byte")
			failures.append((where, str(e)))
		claim(compressed is False or tag != b"RLCN", "palettes are never compressed")
	claim(stats["palettes with 10 at offset 2"] == PALETTES_WITH_10, f"palettes with 10 at offset 2: {PALETTES_WITH_10}")
	claim(stats["palettes with 1 at offset 4"] == PALETTES_WITH_1, f"palettes with 1 at offset 4: {PALETTES_WITH_1}")
	claim(stats["palettes with 1 at offset 4, depth 4"] == stats["palettes with 1 at offset 4"], "palettes with 1 at offset 4: all depth 4")
	claim(stats["animations with a non-zero TAAU frame value"] == ANIMATIONS_WITH_FRAME_VALUES,
		f"animations with a non-zero TAAU frame value: {ANIMATIONS_WITH_FRAME_VALUES}")
	for k, v in sorted(stats.items(), key=str):
		print(f"  {k}: {v}")
	for where, why in failures[:60]:
		print(f"  failed: {where}: {why}")
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
