#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/particles.md: every particle file of the ROM (tag " APS"), loose or in
an archive, walked from its head through its emitters, their blocks and its textures to its last byte, with every
texture number in range. Prints counts only, never the data. Usage: check_particles.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import NARC_MAGIC, Malformed, Narc, Rom

TAG, VERSION, TEXTURE_TAG = b" APS", b"12_1", b" TPS"
HEAD, EMITTER, TEXTURE = 32, 88, 32
# The blocks after an emitter, in order: its bit in the first word, and its size.
BLOCKS = (("size", 8, 12), ("colour", 9, 12), ("alpha", 10, 8), ("picture", 11, 12), ("child", 16, 20), ("pull", 24, 8),
          ("random push", 25, 8), ("magnet", 26, 16), ("orbit", 27, 4), ("floor", 28, 8), ("draw together", 29, 16))
SHAPES, FACINGS = 10, 4
MOST_PICTURES = 8
# Texture kinds: bits a dot, and the most colours.
KINDS = {1: (8, 32), 2: (2, 4), 3: (4, 16), 4: (8, 256), 6: (8, 8), 7: (16, 0)}


def need(ok, what):
	if not ok:
		raise Malformed(what)


def walk(data, count):
	"""Walks one file, adding to `count`."""
	need(len(data) >= HEAD, "a head that runs off the end")
	tag, version, emitters, textures, zero, emitter_bytes, texture_bytes, textures_at, zero2 = \
		struct.unpack_from("<4s4sHHIIIII", data)
	need(tag == TAG and version == VERSION, "the tag or the version")
	need(zero == zero2 == 0, "the head's zero words")
	need(textures_at == HEAD + emitter_bytes, "where the textures start")
	need(textures_at + texture_bytes == len(data), "the sizes do not make the file")
	at = HEAD
	for _ in range(emitters):
		need(at + EMITTER <= textures_at, "an emitter that runs off the emitters")
		bits, = struct.unpack_from("<I", data, at)
		need(bits & 15 < SHAPES, "a shape over 9")
		count[f"shape {bits & 15}"] += 1
		count[f"drawn {bits >> 4 & 3}"] += 1
		need(data[at + 71] < textures, "an emitter's texture")
		at += EMITTER
		for name, bit, size in BLOCKS:
			if not bits >> bit & 1:
				continue
			need(at + size <= textures_at, f"a {name} block that runs off the emitters")
			if name == "picture":
				used = data[at + 8]
				need(0 < used <= MOST_PICTURES, "a picture block's count")
				need(all(n < textures for n in data[at:at + used]), "a picture block's texture")
			if name == "child":
				need(data[at + 15] < textures, "a child's texture")
			count[name] += 1
			at += size
	need(at == textures_at, "the emitters do not end where the textures start")
	for _ in range(textures):
		need(at + TEXTURE <= len(data), "a texture that runs off the end")
		tag, bits, size, colours_at, colour_bytes, _, _, whole = struct.unpack_from("<4s7I", data, at)
		kind, width, height = bits & 15, 8 << (bits >> 4 & 15), 8 << (bits >> 8 & 15)
		need(tag == TEXTURE_TAG, "a texture's tag")
		need(kind in KINDS, "a texture's kind")
		need(not bits >> 17 & 1, "a texture that uses another's picture")
		need(size == width * height * KINDS[kind][0] // 8, "a texture's bytes")
		need(whole >= TEXTURE and at + whole <= len(data), "a texture's whole size")
		need(colours_at == TEXTURE + size and colours_at + colour_bytes == whole, "a texture's colours")
		need(colour_bytes <= 2 * KINDS[kind][1], "more colours than the kind has")
		count[f"texture kind {kind}"] += 1
		count["largest side"] = max(count["largest side"], width, height)
		at += whole
	need(at == len(data), "the textures do not end the file")
	count["files"] += 1
	count["emitters"] += emitters
	count["textures"] += textures
	count["most emitters in a file"] = max(count["most emitters in a file"], emitters)


def files(rom):
	"""Every particle file: its archive or path, its member and its bytes."""
	for i, path in sorted(rom.names.items()):
		data = rom.file(i)
		if data[:4] == TAG:
			yield path, 0, data
		elif data[:4] == NARC_MAGIC:
			narc = Narc(data)
			for m in range(narc.count):
				if narc.member(m)[:4] == TAG:
					yield path, m, narc.member(m)


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	counts, bad = collections.defaultdict(collections.Counter), 0
	for path, member, data in files(Rom(pathlib.Path(sys.argv[1]).read_bytes())):
		try:
			walk(data, counts[path])
		except Malformed as error:
			bad += 1
			print(f"{path} member {member}: {error}")
	for path, count in counts.items():
		print(f"{path}: {', '.join(f'{k} {n}' for k, n in sorted(count.items()))}")
	print("FAIL" if bad or not counts else "ok")
	return 1 if bad or not counts else 0


if __name__ == "__main__":
	sys.exit(main())
