"""Readers for the cartridge image and the containers inside it, as written up in docs/re/rom.md and
docs/re/archives.md.
Every read is bounds-checked; malformed input raises Malformed, never IndexError or struct.error.
Shared by the checkers in this directory; the engine's own parsers are in src/rom and src/fs."""
import struct

HEADER_SIZE = 0x200
NITRO_FOOTER_MAGIC = 0xDEC00621
NARC_MAGIC = b"NARC"
BOM = 0xFFFE  # bytes FE FF: archives
NITRO_BOM = 0xFEFF  # bytes FF FE: the files inside them
LZ10 = 0x10


class Malformed(Exception):
	pass


def u16(b, o):
	if o < 0 or o + 2 > len(b):
		raise Malformed(f"read of 2 bytes at {o:#x} past end {len(b):#x}")
	return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
	if o < 0 or o + 4 > len(b):
		raise Malformed(f"read of 4 bytes at {o:#x} past end {len(b):#x}")
	return struct.unpack_from("<I", b, o)[0]


def span(b, o, n):
	if o < 0 or n < 0 or o + n > len(b):
		raise Malformed(f"range {o:#x}+{n:#x} past end {len(b):#x}")
	return b[o:o + n]


def crc16(data, crc=0xFFFF):
	"""CRC-16 with the reflected polynomial 0xA001 (also called CRC-16/MODBUS), as the header uses."""
	for x in data:
		crc ^= x
		for _ in range(8):
			crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
	return crc


class Header:
	def __init__(self, rom):
		h = span(rom, 0, HEADER_SIZE)
		self.title = h[0:12]
		self.game_code = h[0x0C:0x10]
		self.maker = h[0x10:0x12]
		self.capacity_shift = h[0x14]
		self.version = h[0x1E]
		self.arm9 = struct.unpack_from("<4I", h, 0x20)  # rom offset, entry, ram address, size
		self.arm7 = struct.unpack_from("<4I", h, 0x30)
		self.fnt = struct.unpack_from("<2I", h, 0x40)  # offset, size
		self.fat = struct.unpack_from("<2I", h, 0x48)
		self.ovt9 = struct.unpack_from("<2I", h, 0x50)
		self.ovt7 = struct.unpack_from("<2I", h, 0x58)
		self.banner = u32(h, 0x68)
		self.secure_crc = u16(h, 0x6C)
		self.used = u32(h, 0x80)
		self.header_size = u32(h, 0x84)
		self.logo_crc = u16(h, 0x15C)
		self.header_crc = u16(h, 0x15E)
		self.raw = h


class Overlay:
	FIELDS = ("id", "ram", "ram_size", "bss_size", "sinit_start", "sinit_end", "file_id", "packed")

	def __init__(self, words):
		for k, v in zip(self.FIELDS, words):
			setattr(self, k, v)

	@property
	def compressed(self):
		return bool(self.packed >> 24 & 1)

	@property
	def compressed_size(self):
		return self.packed & 0xFFFFFF


class Rom:
	def __init__(self, data):
		self.data = data
		self.header = Header(data)
		h = self.header
		fat_off, fat_size = h.fat
		if fat_size % 8:
			raise Malformed("FAT size is not a multiple of 8")
		self.files = [(u32(data, fat_off + 8 * i), u32(data, fat_off + 8 * i + 4)) for i in range(fat_size // 8)]
		for i, (s, e) in enumerate(self.files):
			if s > e or e > len(data):
				raise Malformed(f"file {i}: range {s:#x}-{e:#x} outside the image")
		ov_off, ov_size = h.ovt9
		if ov_size % 32:
			raise Malformed("ARM9 overlay table size is not a multiple of 32")
		self.overlays = [Overlay(struct.unpack_from("<8I", span(data, ov_off + 32 * i, 32))) for i in range(ov_size // 32)]
		self.names, self.dirs = read_fnt(span(data, *h.fnt), len(self.files))

	def file(self, i):
		if not 0 <= i < len(self.files):
			raise Malformed(f"no file {i}")
		s, e = self.files[i]
		return self.data[s:e]


def read_fnt(fnt, file_count):
	"""Returns ({file id: path}, {dir id: (path, parent id, first file id, subtable offset, subtable end)})."""
	if len(fnt) < 8:
		raise Malformed("FNT shorter than one directory entry")
	dir_count = u16(fnt, 6)
	if dir_count == 0 or dir_count > 0x1000 or 8 * dir_count > len(fnt):
		raise Malformed(f"FNT directory count {dir_count} does not fit")
	names, dirs = {}, {}

	def walk(index, path, parent, depth):
		if depth > 64:
			raise Malformed("FNT tree deeper than 64")
		if index in dirs:
			raise Malformed(f"directory {index:#x} reached twice")
		sub, first, _ = struct.unpack_from("<IHH", fnt, 8 * index)
		o, fid = sub, first
		children = []
		while True:
			b = span(fnt, o, 1)[0]
			o += 1
			if b == 0:
				break
			n = b & 0x7F
			name = span(fnt, o, n)
			o += n
			if any(c < 0x20 or c >= 0x7F or c == 0x2F for c in name):
				raise Malformed("FNT name with bytes outside printable ASCII")
			if b & 0x80:
				child = u16(fnt, o)
				o += 2
				if not 0xF001 <= child < 0xF000 + dir_count:
					raise Malformed(f"FNT child directory id {child:#x} out of range")
				children.append((child & 0xFFF, path + name.decode() + "/"))
			else:
				if fid >= file_count:
					raise Malformed(f"FNT names file {fid}, past the FAT")
				if fid in names:
					raise Malformed(f"FNT names file {fid} twice")
				names[fid] = path + name.decode()
				fid += 1
		dirs[index] = (path, parent, first, sub, o)
		for c, p in children:
			if u16(fnt, 8 * c + 6) != 0xF000 + index:
				raise Malformed(f"directory {c:#x} does not name its parent {index:#x}")
			walk(c, p, index, depth + 1)

	walk(0, "", None, 0)
	if len(dirs) != dir_count:
		raise Malformed(f"FNT tree reaches {len(dirs)} of {dir_count} directories")
	return names, dirs


class Narc:
	"""The archive container: a 16-byte header and three chunks (allocation, names, image)."""

	def __init__(self, f):
		if span(f, 0, 4) != NARC_MAGIC:
			raise Malformed("not a NARC")
		self.bom, self.version, self.size, self.header_size, self.chunk_count = struct.unpack_from("<HHIHH", span(f, 4, 12))
		self.chunks = []
		o = self.header_size
		for _ in range(self.chunk_count):
			magic, size = span(f, o, 4), u32(f, o + 4)
			if size < 8:
				raise Malformed(f"chunk {magic!r} smaller than its own header")
			span(f, o, size)
			self.chunks.append((magic, o, size))
			o += size
		self.end = o
		if [c[0] for c in self.chunks] != [b"BTAF", b"BTNF", b"GMIF"]:
			raise Malformed(f"chunks {[c[0] for c in self.chunks]} are not BTAF, BTNF, GMIF")
		_, at, at_size = self.chunks[0]
		self.count = u16(f, at + 8)
		self.reserved = u16(f, at + 10)
		if 12 + 8 * self.count > at_size:
			raise Malformed(f"BTAF of {at_size} bytes cannot hold {self.count} entries")
		self.entries = [struct.unpack_from("<II", f, at + 12 + 8 * i) for i in range(self.count)]
		_, nt, nt_size = self.chunks[1]
		self.names = f[nt + 8:nt + nt_size]
		_, im, im_size = self.chunks[2]
		self.image_start, self.image_size = im + 8, im_size - 8
		for i, (s, e) in enumerate(self.entries):
			if s > e or e > self.image_size:
				raise Malformed(f"member {i}: {s:#x}-{e:#x} outside an image of {self.image_size:#x}")
		self.f = f

	def member(self, i):
		s, e = self.entries[i]
		return self.f[self.image_start + s:self.image_start + e]


def lz10(b):
	"""Decode a type 0x10 LZ stream. Returns (output, bytes of input consumed)."""
	if len(b) < 4 or b[0] != LZ10:
		raise Malformed("not an LZ10 stream")
	n = int.from_bytes(b[1:4], "little")
	o, out = 4, bytearray()
	while len(out) < n:
		flags = span(b, o, 1)[0]
		o += 1
		for k in range(8):
			if len(out) >= n:
				break
			if flags & 0x80 >> k:
				x = span(b, o, 2)
				o += 2
				length, back = (x[0] >> 4) + 3, ((x[0] & 0xF) << 8 | x[1]) + 1
				if back > len(out):
					raise Malformed("LZ10 reference before the start of the output")
				if len(out) + length > n:
					raise Malformed("LZ10 copy runs past the declared size")
				for _ in range(length):
					out.append(out[-back])
			else:
				out.append(span(b, o, 1)[0])
				o += 1
	return bytes(out), o


def lz10_member(b):
	"""The rule of compression.md: an archive member is LZ10 when it starts with 0x10, declares a non-zero size, decodes
	to exactly that size, and only zero padding to a multiple of 4 follows the stream. Returns the output or None."""
	if len(b) < 4 or b[0] != LZ10 or int.from_bytes(b[1:4], "little") == 0:
		return None
	try:
		out, used = lz10(b)
	except Malformed:
		return None
	tail = b[used:]
	if len(b) != used and len(b) != used + (-used) % 4 or any(tail):
		return None
	return out
