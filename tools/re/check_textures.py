#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/textures.md, on every texture set of the ROM: the TEX0 blocks of all
BTX0 files and of the BMD0 files that carry one. Also holds the readers for the Nitro container that docs/re/models.md
shares (header, blocks, name dictionary) and the walk that finds every such file. Prints counts only, never data.
Usage: check_textures.py ROM.nds"""
import collections
import pathlib
import sys

from ndsfs import Malformed, Narc, Rom, lz10_member, span, u16, u32

NITRO_BOM = b"\xff\xfe"
FORMAT_BITS = {1: 8, 2: 2, 3: 4, 4: 8, 5: 2, 6: 8, 7: 16}  # texel bits by format (textures.md)
FOUR_COLOR = 2


class Claims:
	def __init__(self):
		self.seen, self.bad = collections.Counter(), collections.Counter()

	def __call__(self, ok, what):
		self.seen[what] += 1
		if not ok:
			self.bad[what] += 1
		return ok

	def report(self):
		for what, n in self.seen.items():
			print(f"  {'ok ' if not self.bad[what] else 'BAD'} {what}: {n - self.bad[what]} of {n}")
		return 1 if self.bad else 0


def instances(rom, tags):
	"""Every file of the ROM, and every member of every archive in it (decompressed when LZ10), that starts with one of
	the tags: yields (place, bytes, compressed). Map blocks embed BMD0 at an offset: they are yielded too, as from the
	tag to the end of the member, with the offset in the place, when "BMD0@" is among the tags."""
	def look(place, b, compressed):
		d = lz10_member(b)
		if d is not None:
			b, compressed = d, True
		tag = bytes(b[:4])
		if tag in tags:
			yield place, bytes(b), compressed
		elif tag == b"NARC":
			n = Narc(b)
			for i in range(n.count):
				yield from look(place + (i,), n.member(i), compressed)
		elif "BMD0@" in tags:
			at = bytes(b).find(b"BMD0")
			if at > 0 and b[at + 4:at + 6] == NITRO_BOM:
				yield place + (f"@{at}",), bytes(b[at:]), compressed
	for i, path in sorted(rom.names.items()):
		yield from look((path,), rom.file(i), False)


def header(d, claim, version, exact=True):
	"""The Nitro file header: tag, byte order FF FE, version, size, header size 16, block count, block offsets. Returns
	{block tag: offset}."""
	claim(span(d, 4, 2) == NITRO_BOM and u16(d, 6) == version, "Nitro header: bytes FF FE, then the version")
	size, header_size, count = u32(d, 8), u16(d, 12), u16(d, 14)
	claim(size == len(d) if exact else size <= len(d), "Nitro header: the size is the file's")
	claim(header_size == 16, "Nitro header: header size 16")
	offsets = [u32(d, 16 + 4 * i) for i in range(count)]
	claim(offsets[0] == 16 + 4 * count, "Nitro header: the first block follows the offsets")
	blocks = {}
	for i, o in enumerate(offsets):
		end = offsets[i + 1] if i + 1 < count else size
		claim(o + u32(d, o + 4) == end, "Nitro blocks: each block's size reaches the next block, or the end")
		blocks[bytes(span(d, o, 4))] = o
	return blocks


def dictionary(d, o, claim, entry_size):
	"""The name dictionary: returns ([(name, entry bytes)], total size)."""
	dummy, count, size = d[o] if o < len(d) else None, span(d, o + 1, 1)[0], u16(d, o + 2)
	tree_header, tree_size, constant = u16(d, o + 4), u16(d, o + 6), u32(d, o + 8)
	claim(dummy == 0 and tree_header == 8 and constant == (0x17F if count else 0x7F),
	      "dictionary: byte 0 is 0; words 8 and 0x17F (0x7F when empty)")
	claim(tree_size == 12 + 4 * count, "dictionary: the lookup part is 12 + 4 x count bytes")
	esize, data_size = u16(d, o + tree_size), u16(d, o + tree_size + 2)
	claim(esize == entry_size and data_size == 4 + esize * count, "dictionary: entries of the expected size")
	claim(size == tree_size + data_size + 16 * count, "dictionary: the size covers lookup, entries and names")
	names = [bytes(span(d, o + tree_size + data_size + 16 * i, 16)) for i in range(count)]
	claim(all(n.rstrip(b"\0") and b"\0" not in n.rstrip(b"\0") for n in names), "dictionary: names are 1-16 bytes, zero-padded")
	entries = [bytes(span(d, o + tree_size + 4 + esize * i, esize)) for i in range(count)]
	return [(n.rstrip(b"\0"), e) for n, e in zip(names, entries)], size


def texture_set(d, b, claim):
	"""Checks a TEX0 block at b. Returns ({name: (format, width, height, color0)}, {name: four_color})."""
	claim(all(u32(d, b + o) == 0 for o in (8, 16, 24, 32, 44)), "TEX0: words 8, 16, 24, 32 and 44 are zero")
	texels_size, tex_dict, texels = u16(d, b + 12) * 8, u16(d, b + 14), u32(d, b + 20)
	c_size, c_dict, c_texels, c_index = u16(d, b + 28) * 8, u16(d, b + 30), u32(d, b + 36), u32(d, b + 40)
	pal_word, pal_dict, pal = u32(d, b + 48), u32(d, b + 52), u32(d, b + 56)
	claim(tex_dict == 60 and c_dict == tex_dict, "TEX0: the texture dictionary at 60, named twice")
	textures, tex_size = dictionary(d, b + tex_dict, claim, 8)
	palettes, pal_dict_size = dictionary(d, b + pal_dict, claim, 4)
	claim(pal_dict == tex_dict + tex_size, "TEX0: the palette dictionary follows the texture dictionary")
	claim(pal_dict + pal_dict_size <= texels <= c_texels <= c_index <= pal, "TEX0: dictionaries, then data in order")
	claim(texels + texels_size == c_texels and c_texels + c_size == c_index and c_index + c_size // 2 == pal,
	      "TEX0: texels, 4x4 texels and 4x4 indices meet end to end")
	pal_size = (pal_word & 0xFFFF) * 8
	claim(pal_word & 0x7FFF0000 == 0 and pal + pal_size == u32(d, b + 4), "TEX0: palette size in the low half; palettes end the block")
	out, kinds = {}, {}
	for name, e in textures:
		p, extra = u32(e, 0), u32(e, 4)
		fmt, w, h = p >> 26 & 7, 8 << (p >> 20 & 7), 8 << (p >> 23 & 7)
		claim(p & 0xC00F0000 == 0, "texture entry: bits 16-19 and 30-31 are zero")
		claim(fmt != 0, "texture entry: a format 1-7")
		start, limit = (c_texels, c_size) if fmt == 5 else (texels, texels_size)
		claim((p & 0xFFFF) * 8 + w * h * FORMAT_BITS.get(fmt, 0) // 8 <= limit, "texture entry: its texels lie in its data")
		claim(extra & 0x7FF == w, "texture entry: the second word's low 11 bits are the width")
		out[name] = (fmt, w, h, bool(p >> 29 & 1))
	for name, e in palettes:
		flag = u16(e, 2)
		claim(flag in (0, 1) and u16(e, 0) * 8 < pal_size, "palette entry: offset / 8 inside the palettes; flag 0 or 1")
		kinds[name] = flag == 1
	claim((pal_word >> 31 == 1) == any(kinds.values()), "TEX0: bit 31 of the palette size word marks a four-color palette")
	claim(any(kinds.values()) == any(t[0] == FOUR_COLOR for t in out.values()),
	      "TEX0: four-color palettes exactly when four-color textures")
	return out, kinds


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	claim = Claims()
	sets = textures = 0
	formats = collections.Counter()
	for place, d, _ in instances(rom, (b"BTX0", b"BMD0")):
		try:
			blocks = header(d, claim, 1 if d[:4] == b"BTX0" else 2)
			if d[:4] == b"BTX0":
				claim(list(blocks) == [b"TEX0"], "BTX0: one block, TEX0")
			if b"TEX0" not in blocks:
				continue
			found, _ = texture_set(d, blocks[b"TEX0"], claim)
		except Malformed as e:
			claim(False, f"reads stay inside the file ({e})")
			continue
		sets += 1
		textures += len(found)
		formats.update(t[0] for t in found.values())
	print(f"{sets} texture sets, {textures} textures; formats: {dict(sorted(formats.items()))}")
	return claim.report()


if __name__ == "__main__":
	sys.exit(main())
