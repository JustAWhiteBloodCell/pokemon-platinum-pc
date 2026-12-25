#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/text.md: decode every message of every message archive into the
game's own character codes and control codes, account for every byte, and find no code the game's font has no glyph
for. Prints counts only, never text. Also the decoder that dump_text.py uses. Usage: check_text.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import Malformed, Narc, Rom

BANKS = ["msgdata/pl_msg.narc", "msgdata/msg.narc"]
PLAIN = "msgdata/scenario/scr_msg.narc"
FONT = "graphic/pl_font.narc"

END = 0xFFFF
COMMAND = 0xFFFE
PACKED = 0xF100
PACKED_END = 0x1FF
NEWLINE = 0xE000
PAGE_WAIT = 0x25BC  # wait for a button, then clear the box
SCROLL_WAIT = 0x25BD  # wait for a button, then scroll a line
LAYOUT = {NEWLINE, PAGE_WAIT, SCROLL_WAIT}

TABLE_KEY = 0x2FD
STRING_KEY = 0x91BD3
STRING_STEP = 0x493D

# Counts the page gives (text.md, Commands and Font).
PL_MSG_USES = {0x01: 8377, 0x06: 131, 0x02: 191, 0xFF: 4083}  # uses of each command group in pl_msg
MSG_ONE_PARAMETER_USES = 6257  # uses of group 01 with one parameter in msg
MSG_NO_PARAMETER_USES = 4  # uses of group 01 with no parameter in msg
MSG_TWO_PARAMETER_USES = 2  # uses of group 01 with two parameters in msg
FONT_MEMBER_SIZE = 33101  # bytes in member 0 and in each of the other fonts
OTHER_FONTS = 3  # members besides 0 of that size
# Each of those fonts' cell width (header byte 12): member 3's cells are 12 pixels wide (text.md, Font)
FONT_CELL_WIDTHS = {1: 16, 2: 16, 3: 12}


def u16s(b, offset, n):
	if offset < 0 or n < 0 or offset + 2 * n > len(b):
		raise Malformed(f"{n} words at {offset:#x} run past {len(b):#x}")
	return list(struct.unpack_from(f"<{n}H", b, offset))


def read_bank(m):
	"""Returns (seed, [message as a list of code words, ending with END]). Raises Malformed if the layout breaks."""
	count, seed = u16s(m, 0, 2)
	position = 4 + 8 * count
	messages = []
	for i in range(count):
		key = seed * TABLE_KEY * (i + 1) & 0xFFFF
		key |= key << 16
		if 4 + 8 * (i + 1) > len(m):
			raise Malformed("message table runs past the bank")
		offset, length = (w ^ key for w in struct.unpack_from("<II", m, 4 + 8 * i))
		if offset != position:
			raise Malformed(f"message {i} starts at {offset:#x}, not right after the one before ({position:#x})")
		words = u16s(m, offset, length)
		key = STRING_KEY * (i + 1) & 0xFFFF
		for k in range(length):
			words[k] ^= key
			key = (key + STRING_STEP) & 0xFFFF
		messages.append(words)
		position = offset + 2 * length
	if position != len(m):
		raise Malformed(f"messages end at {position:#x}, the bank at {len(m):#x}")
	return seed, messages


def unpack(words):
	"""Codes packed 9 bits at a time into the low 15 bits of each word. Returns (codes, terminated)."""
	acc = bits = 0
	codes = []
	for w in words:
		if w >> 15:
			raise Malformed("packed word with its top bit set")
		acc |= w << bits
		bits += 15
		while bits >= 9:
			code = acc & 0x1FF
			acc >>= 9
			bits -= 9
			if code == PACKED_END:
				if acc != (1 << bits) - 1:
					raise Malformed("bits after the packed end marker are not all ones")
				return codes, True
			codes.append(code)
	if acc != 0 and acc != (1 << bits) - 1:
		raise Malformed("leftover packed bits are neither all zero nor all ones")
	return codes, False


def tokens(words):
	"""Splits a message into ('char', code), ('layout', code), ('command', id, params) and ('packed', codes, ended).
	The message must end with END and have no other."""
	if not words or words[-1] != END:
		raise Malformed("message does not end with FFFF")
	body = words[:-1]
	if END in body:
		raise Malformed("FFFF inside a message")
	out, i = [], 0
	while i < len(body):
		w = body[i]
		if w == COMMAND:
			if i + 3 > len(body):
				raise Malformed("command runs past the message")
			cid, n = body[i + 1], body[i + 2]
			if i + 3 + n > len(body):
				raise Malformed("command parameters run past the message")
			out.append(("command", cid, tuple(body[i + 3:i + 3 + n])))
			i += 3 + n
		elif w == PACKED:
			if i != 0:
				raise Malformed("packed run not at the start of a message")
			codes, ended = unpack(body[1:])
			out.append(("packed", codes, ended))
			i = len(body)
		elif w in LAYOUT:
			out.append(("layout", w))
			i += 1
		else:
			out.append(("char", w))
			i += 1
	return out


def read_font(rom, ids):
	"""The first font. Returns (glyph bytes list, widths)."""
	return font_layout(Narc(rom.file(ids[FONT])).member(0))


def font_layout(font, cell_width=16):
	"""A font member: 16-byte header (header size, offset of the widths, glyph count, cell width and height, tiles
	across and down), 64 bytes a glyph, one width byte a glyph. Returns (glyph bytes list, widths)."""
	if len(font) < 16:
		raise Malformed("font header runs past the member")
	header, widths, count = struct.unpack_from("<III", font)
	if header != 16 or font[12:16] != bytes([cell_width, 16, 2, 2]) or header + 64 * count != widths or widths + count != len(font):
		raise Malformed("font layout")
	return [font[header + 64 * i:header + 64 * (i + 1)] for i in range(count)], font[widths:]


def glyph_pixels(glyph):
	"""16 rows of 16 pixel values 0-3: four 8x8 tiles, left to right then top to bottom; a tile row is one
	little-endian word, its first pixel in the top two bits."""
	rows = [[0] * 16 for _ in range(16)]
	for tile in range(4):
		x0, y0 = 8 * (tile % 2), 8 * (tile // 2)
		for row in range(8):
			word = glyph[16 * tile + 2 * row] | glyph[16 * tile + 2 * row + 1] << 8
			for k in range(8):
				rows[y0 + row][x0 + k] = word >> (14 - 2 * k) & 3
	return rows


def drawn(glyph):
	"""Whether a glyph has ink: values 1 (the letter) or 2 (its shadow); 0 and 3 are background."""
	return any(v in (1, 2) for row in glyph_pixels(glyph) for v in row)


def read_plain(m):
	"""The plain archive's layout: a count, a zero word, offsets from byte 4, data to the next offset. Returns lists."""
	count, zero = u16s(m, 0, 2)
	if zero != 0:
		raise Malformed("second word is not zero")
	offsets = [struct.unpack_from("<I", m, 4 + 4 * i)[0] + 4 for i in range(count)] + [len(m)]
	if offsets[0] != 4 + 4 * count or any(b < a or (b - a) % 2 for a, b in zip(offsets, offsets[1:])):
		raise Malformed("offsets do not tile the file")
	return [u16s(m, a, (b - a) // 2) for a, b in zip(offsets, offsets[1:])]


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	ids = {path: i for i, path in rom.names.items()}
	seen, bad = collections.Counter(), collections.Counter()
	font, widths = read_font(rom, ids)
	glyphs = len(font)
	codes = collections.Counter()

	def claim(ok, what):
		seen[what] += 1
		if not ok:
			bad[what] += 1
		return ok

	shapes = {path: collections.Counter() for path in BANKS}
	totals = collections.Counter()
	for path in BANKS:
		a = Narc(rom.file(ids[path]))
		for b in range(a.count):
			m = a.member(b)
			try:
				_, messages = read_bank(m)
			except Malformed:
				claim(False, "banks: table and messages tile the bank exactly")
				continue
			claim(True, "banks: table and messages tile the bank exactly")
			totals["banks"] += 1
			for words in messages:
				totals["messages"] += 1
				try:
					toks = tokens(words)
				except Malformed:
					claim(False, "messages: end with FFFF, commands and packed runs fit")
					continue
				claim(True, "messages: end with FFFF, commands and packed runs fit")
				for tok in toks:
					if tok[0] == "char":
						claim(1 <= tok[1] <= glyphs, "character codes are 1 to the glyph count")
						codes[tok[1]] += 1
					elif tok[0] == "packed":
						totals["packed"] += 1
						claim(all(1 <= c <= glyphs for c in tok[1]), "packed codes have a glyph")
					elif tok[0] == "command":
						totals["commands"] += 1
						group, n = tok[1] >> 8, len(tok[2])
						shapes[path][(group, n, tok[2][1] if n == 2 else None)] += 1
	# Code n draws glyph n - 1: the most common code is a blank glyph (the space) and every other code in use has ink,
	# but for six blank glyphs of distinct widths.
	common = codes.most_common(1)[0][0]
	claim(not drawn(font[common - 1]), "the most common code draws a blank glyph, taking code n as glyph n - 1")
	blanks = sorted(c for c in codes if not drawn(font[c - 1]))
	claim(len({widths[c - 1] for c in blanks}) == len(blanks), "blank glyphs in use all have different widths")
	# The game's banks: groups 01 and 06 take two parameters, the second zero; groups 02 and FF take one.
	claim(set(shapes[BANKS[0]]) == {(0x01, 2, 0), (0x06, 2, 0), (0x02, 1, None), (0xFF, 1, None)},
	      "pl_msg commands: groups 01 and 06 take two parameters, the second zero; 02 and FF take one")
	# The older banks: group 01 takes one parameter, but for six commands; no group 06.
	older = shapes[BANKS[1]]
	claim({k[0] for k in older} == {0x01, 0x02, 0xFF} and older[(0x01, 0, None)] + sum(
		v for k, v in older.items() if k[:2] == (0x01, 2)) == 6 and all(k[1] == 1 for k in older if k[0] != 0x01),
	      "msg commands: groups 01, 02 and FF take one parameter, but for six of group 01")
	uses = {group: sum(v for k, v in shapes[BANKS[0]].items() if k[0] == group) for group in PL_MSG_USES}
	print("pl_msg uses by group: " + ", ".join(f"{g:02X} {n}" for g, n in uses.items()))
	claim(uses == PL_MSG_USES, "pl_msg commands: 8,377 + 131 + 191 + 4,083 uses in groups 01, 06, 02 and FF")
	split = [sum(v for k, v in older.items() if k[:2] == (0x01, n)) for n in (1, 0, 2)]
	print(f"msg group 01 uses with 1, 0 and 2 parameters: {split[0]}, {split[1]}, {split[2]}")
	claim(split == [MSG_ONE_PARAMETER_USES, MSG_NO_PARAMETER_USES, MSG_TWO_PARAMETER_USES],
	      "msg commands: group 01 has 6,257 uses with one parameter, four with none and two with two")
	fonts = Narc(rom.file(ids[FONT]))
	others = [i for i in range(1, fonts.count) if len(fonts.member(i)) == FONT_MEMBER_SIZE]
	print(f"font archive: {fonts.count} members; of {FONT_MEMBER_SIZE} bytes besides 0: {others}")
	claim(len(others) == OTHER_FONTS and set(others) == set(FONT_CELL_WIDTHS),
	      "the font archive has three other members of 33,101 bytes: 1, 2 and 3")
	for i in others:
		try:
			font_layout(fonts.member(i), FONT_CELL_WIDTHS.get(i, 16))
			laid_out = True
		except Malformed:
			laid_out = False
		if not laid_out:
			print(f"font member {i}: not the layout of member 0 with a cell {FONT_CELL_WIDTHS.get(i, 16)} wide")
		claim(laid_out, "members 1, 2 and 3 have the layout of member 0, member 3 with cells 12 wide")
	for i in range(Narc(rom.file(ids[PLAIN])).count):
		try:
			read_plain(Narc(rom.file(ids[PLAIN])).member(i))
			claim(True, "plain archive: offsets tile each file")
		except Malformed:
			claim(False, "plain archive: offsets tile each file")
	print(f"{totals['banks']} banks, {totals['messages']} messages ({totals['packed']} packed), "
	      f"{totals['commands']} commands; font of {glyphs} glyphs")
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
