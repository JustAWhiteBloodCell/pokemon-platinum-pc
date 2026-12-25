#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/models.md and docs/re/animations-3d.md, on every model (BMD0, and the
models embedded in map blocks), every joint animation (BCA0) and every material, texture SRT and texture pattern
animation (BMA0, BTA0, BTP0, BVA0) of the ROM. Prints counts only, never data.
Usage: check_models.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from check_textures import Claims, dictionary, header, instances, texture_set
from ndsfs import Malformed, Narc, Rom, lz10_member, span, u16, u32

ONE = 4096  # 1.0 in the DS's fixed point, 12 fraction bits

# Render commands: parameter bytes after the command byte, but 0x09, whose count is in its second parameter.
RENDER_PARAMS = {0x00: 0, 0x01: 0, 0x02: 2, 0x03: 1, 0x04: 1, 0x24: 1, 0x44: 1, 0x05: 1, 0x06: 3, 0x26: 4, 0x46: 4,
                 0x66: 5, 0x07: 1, 0x27: 2, 0x47: 2, 0x67: 3, 0x08: 1, 0x28: 2, 0x48: 2, 0x68: 3, 0x0B: 0, 0x2B: 0,
                 0x0C: 2, 0x0D: 2}
SKIN = 0x09
END = 0x01
# The DS geometry engine's commands (hardware): parameter words each.
GX_PARAMS = {0x00: 0, 0x10: 1, 0x11: 0, 0x12: 1, 0x13: 1, 0x14: 1, 0x15: 0, 0x16: 16, 0x17: 12, 0x18: 16, 0x19: 12,
             0x1A: 9, 0x1B: 3, 0x1C: 3, 0x20: 1, 0x21: 1, 0x22: 1, 0x23: 2, 0x24: 1, 0x25: 1, 0x26: 1, 0x27: 1,
             0x28: 1, 0x29: 1, 0x2A: 1, 0x2B: 1, 0x30: 1, 0x31: 1, 0x32: 1, 0x33: 1, 0x34: 32, 0x40: 1, 0x41: 0,
             0x50: 1, 0x60: 1, 0x70: 3, 0x71: 2, 0x72: 1}
VERTEX = {0x23, 0x24, 0x25, 0x26, 0x27, 0x28}
BEGIN, NORMAL, COLOR, TEXCOORD, RESTORE = 0x40, 0x21, 0x20, 0x22, 0x14
# Joint animation tracks whose values are those of an earlier track of the same animation, whole (animations-3d.md).
SHARED_TRACKS = 261
MODEL_ANIMATION_LIST = "arc/bm_anime_list.narc"  # an entry a member of build_model.narc (moving-models.md)
MODEL_ANIMATIONS = "arc/bm_anime.narc"
LIST_MEMBERS, LIST_SLOTS = 4, 4  # offset and count of the entry's 4-byte bm_anime members, -1 for none
SRT_SCALE_S, SRT_SCALE_T, SRT_ROTATION, SRT_SHIFT_S, SRT_SHIFT_T = range(5)  # a material's five SRT0 tracks
# The three models whose texture moves were compared with the game's pictures (animations-3d.md, Texture SRT
# animation): model: (frames, S from and to, T from and to or None for none, both scales), in units of ONE.
SRT_COMPARED = {242: (121, (0, -ONE), (0, -ONE), ONE),
                158: (61, (0, 2 * ONE), None, ONE),
                455: (450, (0, -ONE // 2), (0, -ONE // 2), 2 * ONE)}


def s16(v):
	return v - 0x10000 if v & 0x8000 else v


def sx(v, bits):
	return v - (1 << bits) if v & (1 << bits - 1) else v


def i32(d, o):
	return struct.unpack("<i", span(d, o, 4))[0]


def pivot_matrix(index, negative, flip_c, flip_d, a, b):
	"""The rotation that a pivot entry stands for (models.md, "Rotation"), in units of ONE."""
	m = [[0] * 3 for _ in range(3)]
	row, col = divmod(index, 3)
	m[row][col] = -ONE if negative else ONE
	rows = [r for r in range(3) if r != row]
	cols = [c for c in range(3) if c != col]
	m[rows[0]][cols[0]], m[rows[0]][cols[1]] = a, b
	m[rows[1]][cols[0]], m[rows[1]][cols[1]] = -b if flip_c else b, -a if flip_d else a
	return m


def det(m):
	return (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
	        + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0])) / ONE ** 3


def node_data(d, o, claim):
	"""A node's transform. Returns where it ends."""
	flags, first = u16(d, o), s16(u16(d, o + 2))
	claim(flags >> 11 == 0x1F, "node: bits 11-15 of the flags are set")
	p = o + 4
	if not flags & 1:
		p += 12
	if not flags & 2:
		if flags & 8:
			claim(flags >> 4 & 15 <= 8, "node: a pivot index 0-8")
			a, b = s16(u16(d, p)), s16(u16(d, p + 2))
			claim(abs(a * a + b * b - ONE * ONE) < 8 * ONE, "node: pivot values A and B are a unit pair")
			m = pivot_matrix(flags >> 4 & 15, flags >> 8 & 1, flags >> 9 & 1, flags >> 10 & 1, a, b)
			claim(round(det(m)) == 1, "node: the pivot rotation has determinant 1")
			p += 4
		else:
			claim(flags & 0x7F0 == 0, "node: bits 4-10 are zero without a pivot")
			v = [first] + [s16(u16(d, p + 2 * i)) for i in range(8)]
			rows = [v[0:3], v[3:6], v[6:9]]
			claim(all(abs(sum(rows[i][k] * rows[j][k] for k in range(3)) - (ONE * ONE if i == j else 0)) < ONE * 64
			          for i in range(3) for j in range(3)), "node: a full rotation is orthonormal")
			p += 16
	else:
		claim(first == ONE and flags & 0x7F0 == 0, "node: without rotation, the second half-word is 1.0")
	if not flags & 4:
		for k in range(3):
			s, inverse = i32(d, p + 4 * k), i32(d, p + 12 + 4 * k)
			claim(inverse == 0 if s == 0 else abs(s * inverse - ONE * ONE) <= abs(s) + abs(inverse),
			      "node: each scale is followed, three words on, by its inverse (0 for 0)")
		p += 24
	return p


def render_commands(d, p, end, claim, counts):
	ops = []
	while p < end:
		op = d[p]
		if op == SKIN:
			size = 3 + 3 * span(d, p + 2, 1)[0]
		elif claim(op in RENDER_PARAMS, "render commands: every command is known"):
			size = 1 + RENDER_PARAMS[op]
		else:
			return ops, p
		ops.append((op, bytes(span(d, p + 1, size - 1))))
		counts[op] += 1
		p += size
		if op == END:
			return ops, p
	claim(False, "render commands: the list ends with command 0x01")
	return ops, p


def display_list(d, p, end, claim):
	ops = []
	while p < end:
		packed = span(d, p, 4)
		p += 4
		for op in packed:
			if not claim(op in GX_PARAMS, "display lists: every command is a geometry command"):
				return ops
			n = GX_PARAMS[op]
			ops.append((op, struct.unpack(f"<{n}I", span(d, p, 4 * n))))
			p += 4 * n
	claim(p == end, "display lists: the last packed word's parameters end the list")
	return ops


def vertices(ops):
	"""Positions in the model's raw units (models.md, "Shapes"), and the triangle and quad counts."""
	x = y = z = 0
	out, tris, quads, prim, n = [], 0, 0, None, 0

	def close():
		nonlocal tris, quads
		if prim == 0:
			tris += n // 3
		elif prim == 1:
			quads += n // 4
		elif prim == 2:
			tris += max(n - 2, 0)
		elif prim == 3:
			quads += max((n - 2) // 2, 0)
	for op, a in ops:
		if op == BEGIN:
			close()
			prim, n = a[0] & 3, 0
			continue
		if op == 0x41:
			close()
			prim, n = None, 0
			continue
		if op == 0x23:
			x, y, z = s16(a[0] & 0xFFFF), s16(a[0] >> 16), s16(a[1] & 0xFFFF)
		elif op == 0x24:
			x, y, z = (sx(a[0] >> s & 0x3FF, 10) << 6 for s in (0, 10, 20))
		elif op == 0x25:
			x, y = s16(a[0] & 0xFFFF), s16(a[0] >> 16)
		elif op == 0x26:
			x, z = s16(a[0] & 0xFFFF), s16(a[0] >> 16)
		elif op == 0x27:
			y, z = s16(a[0] & 0xFFFF), s16(a[0] >> 16)
		elif op == 0x28:
			x, y, z = x + sx(a[0] & 0x3FF, 10), y + sx(a[0] >> 10 & 0x3FF, 10), z + sx(a[0] >> 20 & 0x3FF, 10)
		else:
			continue
		out.append((x, y, z))
		n += 1
	close()
	return out, tris, quads


def material(d, o, claim):
	size, flags = u16(d, o + 2), u16(d, o + 30)
	claim(u16(d, o) == 0, "material: first half-word zero")
	extra = 0
	if flags & 1:
		extra += (0 if flags & 2 else 8) + (0 if flags & 4 else 4) + (0 if flags & 8 else 8)
	else:
		claim(flags & 0xE == 0xE, "material: without bit 0, bits 1-3 are set")
	if flags & 0x2000:
		extra += 64
	claim(size == 44 + extra, "material: 44 bytes, plus the texture matrix parts its flags name")
	claim(u32(d, o + 20) & 0xFFFF == 0, "material: texture parameters carry no address")
	return size


def model(d, m, claim, counts, has_textures):
	size, sbc, mat, shp, env = (u32(d, m + 4 * i) for i in range(5))
	claim(m + size <= len(d) and sbc < mat < shp <= env <= size, "model: sections in order inside the model")
	nodes, materials, shapes = d[m + 0x17], d[m + 0x18], d[m + 0x19]
	scale, inverse = i32(d, m + 0x1C), i32(d, m + 0x20)
	claim(scale * inverse == ONE * ONE and scale & (scale - 1) == 0, "model: position scale a power of 2, then its inverse")
	box_scale, box_inverse = i32(d, m + 0x38), i32(d, m + 0x3C)
	claim(box_scale * box_inverse == ONE * ONE, "model: box scale, then its inverse")
	n_vertices, n_polygons, n_triangles, n_quads = (u16(d, m + 0x24 + 2 * i) for i in range(4))
	claim(n_polygons == n_triangles + n_quads, "model: polygons are triangles plus quads")

	entries, dsize = dictionary(d, m + 0x40, claim, 4)
	claim(len(entries) == nodes, "model: the node dictionary has the node count")
	end = m + 0x40 + dsize
	for _, e in entries:
		end = max(end, node_data(d, m + 0x40 + u32(e, 0), claim))
	claim(end == m + sbc, "model: node data ends where the render commands begin")

	ops, p = render_commands(d, m + sbc, m + mat, claim, counts)
	claim(p <= m + mat and m + mat - p < 4 and not any(d[p:m + mat]), "render commands: zero padding to 4 bytes after the end")
	skinned = any(op == SKIN for op, _ in ops)
	for op, a in ops:
		if op in (0x04, 0x24, 0x44):
			claim(a[0] < materials, "render commands: materials named exist")
		elif op == 0x05:
			claim(a[0] < shapes, "render commands: shapes named exist")
		elif op in (0x06, 0x26, 0x46, 0x66):
			claim(a[0] < nodes and a[1] < nodes, "render commands: nodes and parents named exist")
		elif op == 0x02:
			claim(a[0] < nodes and a[1] in (0, 1), "render commands: visibility of an existing node, 0 or 1")

	base = m + mat
	tex_pairs, pal_pairs = u16(d, base), u16(d, base + 2)
	entries, msize = dictionary(d, base + 4, claim, 4)
	claim(len(entries) == materials, "materials: the dictionary has the material count")
	claim(tex_pairs == 4 + msize, "materials: the texture pairing follows the material dictionary")
	pairs = {}
	for kind, at in (("texture", tex_pairs), ("palette", pal_pairs)):
		found, psize = dictionary(d, base + at, claim, 4)
		if kind == "texture":
			claim(pal_pairs == tex_pairs + psize, "materials: the palette pairing follows the texture pairing")
		for name, e in found:
			ids = span(d, base + u16(e, 0), e[2])
			claim(e[3] == 0 and all(i < materials for i in ids), "materials: pairings list existing materials")
			for i in ids:
				claim((kind, i) not in pairs, "materials: a material has one texture and one palette at most")
				pairs[kind, i] = name
	for i, (_, e) in enumerate(entries):
		o = base + u32(e, 0)
		after = base + u32(entries[i + 1][1], 0) if i + 1 < len(entries) else m + shp
		claim(o + material(d, o, claim) == after, "materials: each material reaches the next, the last the shapes")

	entries, _ = dictionary(d, m + shp, claim, 4)
	claim(len(entries) == shapes, "shapes: the dictionary has the shape count")
	points, tris, quads, last = [], 0, 0, 0
	for _, e in entries:
		o = m + shp + u32(e, 0)
		flags, start, length = u32(d, o + 4), u32(d, o + 8), u32(d, o + 12)
		claim(u16(d, o) == 0 and u16(d, o + 2) == 16 and flags < 16, "shape: 16-byte header, flags bits 0-3")
		ops = display_list(d, o + start, o + start + length, claim)
		used = {op for op, _ in ops}
		for bit, op in ((1, NORMAL), (2, COLOR), (4, TEXCOORD), (8, RESTORE)):
			claim(bool(flags & bit) == (op in used), "shape: flags say which of normal, color, texcoord, restore it uses")
		got, t, q = vertices(ops)
		points += got
		tris, quads, last = tris + t, quads + q, max(last, o + start + length)
	claim(last == m + env, "shapes: the last display list ends the shapes")
	claim((len(points), tris, quads) == (n_vertices, n_triangles, n_quads),
	      "model: vertex, triangle and quad counts are those of the display lists")
	claim(skinned == (env < size), "model: data after the shapes exactly when skinned")
	if skinned:
		claim(size - env == 84 * nodes, "model: skinned models end with 84 bytes a node")
	if not skinned and has_textures is not None:
		textures, palettes = has_textures
		for (kind, _), name in pairs.items():
			claim(name in (textures if kind == "texture" else palettes), "materials: pairings name the model's own textures")
		for i in range(materials):
			t, p = pairs.get(("texture", i)), pairs.get(("palette", i))
			if t in textures and textures[t][0] != 7 and p is not None:
				claim((textures[t][0] == 2) == palettes[p], "materials: four-color textures go with four-color palettes")
	return points, (n_vertices, scale, box_scale, [s16(u16(d, m + 0x2C + 2 * i)) for i in range(6)])


ROTATION_TABLE, PIVOT_TABLE = 10, 6  # bytes an entry (animations-3d.md)


def animation(d, a, end, claim, model_nodes):
	claim(span(d, a, 4) == b"J\0AC", "animation: tag J, 0, A, C")
	frames, nodes, flags, pivots, rotations = u16(d, a + 4), u16(d, a + 6), u32(d, a + 8), u32(d, a + 12), u32(d, a + 16)
	claim(flags in (0, 1) and frames > 0, "animation: a frame count, and a word 0 or 1")
	offsets = [u16(d, a + 20 + 2 * i) for i in range(nodes)]
	claim(offsets[0] == (20 + 2 * nodes + 3) // 4 * 4, "animation: node data follows the offsets, aligned to 4")
	claim(pivots <= rotations, "animation: pivot table before the rotation table")
	tracks, pivot_used, rotation_used = [], set(), set()

	def rotation(v):
		(pivot_used if v & 0x8000 else rotation_used).add(v & 0x7FFF)
	for i, o in enumerate(offsets):
		tag = u32(d, a + o)
		claim(tag >> 24 == i and tag & 0x00FFC484 == 0, "joint: top byte is its node; bits 2, 7, 10, 14-23 zero")
		p = a + o + 4
		if not tag & 1:
			if not tag & 2:
				for k in range(3):
					if tag & 8 << k:
						p += 4
					else:
						tracks.append(("T", u32(d, p), u32(d, p + 4)))
						p += 8
			if not tag & 0x40:
				if tag & 0x100:
					v = u32(d, p)
					claim(v >> 16 == 0, "joint: a constant rotation is one half-word, then zero")
					rotation(v & 0xFFFF)
					p += 4
				else:
					tracks.append(("R", u32(d, p), u32(d, p + 4)))
					p += 8
			if not tag & 0x200:
				for k in range(3):
					if tag & 0x800 << k:
						p += 8
					else:
						tracks.append(("S", u32(d, p), u32(d, p + 4)))
						p += 8
		claim(p == a + (offsets[i + 1] if i + 1 < nodes else pivots), "joint: data ends where the next joint's, or the pivot table, begins")
	if model_nodes is not None:
		claim(nodes <= model_nodes, "animation: no more joints than its model has nodes")
	spans = []
	for kind, info, offset in tracks:
		claim(info & 0xFFFF == 0 and info >> 16 & 0xFFF == frames and info & 0xD0000000 == 0,
		      "track: from frame 0 to the frame count, bit 29 the only flag")
		half = bool(info >> 29 & 1)
		claim(not (kind == "R" and half), "track: rotation tracks never have bit 29")
		width = {"T": 2 if half else 4, "S": 4 if half else 8, "R": 2}[kind]
		spans.append((a + offset, a + offset + width * frames))
		if kind == "R":
			for f in range(frames):
				rotation(u16(d, a + offset + 2 * f))
	shared = len(spans) - len(set(spans))
	spans = sorted(set(spans))
	claim(all(s[1] <= t[0] for s, t in zip(spans, spans[1:])), "tracks: data of tracks is shared whole or not at all")
	if spans:
		claim(spans[0][0] >= a + rotations and end - spans[-1][1] in (0, 2), "tracks: after the tables, ending the block")
	pivot_count = (rotations - pivots) // PIVOT_TABLE
	claim(not pivot_used or max(pivot_used) < pivot_count, "rotations: pivot indices inside the pivot table")
	rotation_end = spans[0][0] if spans else end
	claim(not rotation_used or a + rotations + ROTATION_TABLE * (max(rotation_used) + 1) <= rotation_end,
	      "rotations: matrix indices inside the matrix table")
	for i in pivot_used:
		info, x, y = u16(d, a + pivots + 6 * i), s16(u16(d, a + pivots + 6 * i + 2)), s16(u16(d, a + pivots + 6 * i + 4))
		claim(info & 0xFF80 == 0 and info & 15 <= 8, "pivot entry: index 0-8 and three sign bits")
		claim(abs(x * x + y * y - ONE * ONE) < 8 * ONE, "pivot entry: A and B are a unit pair")
		claim(round(det(pivot_matrix(info & 15, info >> 4 & 1, info >> 5 & 1, info >> 6 & 1, x, y))) == 1,
		      "pivot entry: the rotation has determinant 1")
	for i in rotation_used:
		h = [u16(d, a + rotations + ROTATION_TABLE * i + 2 * k) for k in range(5)]
		v = [sx(w >> 3, 13) for w in h]
		claim(h[4] & 6 == 0, "matrix entry: bits 1 and 2 of the last half-word are zero")
		low = (h[4] & 1) << 12 | (h[0] & 7) << 9 | (h[1] & 7) << 6 | (h[2] & 7) << 3 | h[3] & 7
		r0, r1 = v[0:3], [v[3], v[4], sx(low, 13)]
		claim(all(abs(sum(x * y for x, y in zip(p, q)) - e * ONE * ONE) <= 2 * ONE
		          for p, q, e in ((r0, r0, 1), (r1, r1, 1), (r0, r1, 0))), "matrix entry: the first two rows are orthonormal")
	return len(rotation_used), shared


def one_animation(d, claim, tag, block, magic):
	"""The single animation of a BMA0, BTA0 or BTP0 file: (its offset, the block's end), after the checks they share."""
	blocks = header(d, claim, 1)
	claim(list(blocks) == [block], f"{tag}: one block, {block.decode()}")
	b = blocks[block]
	entries, _ = dictionary(d, b + 8, claim, 4)
	claim(len(entries) == 1, f"{block.decode()}: one animation a file")
	a = b + u32(entries[0][1], 0)
	claim(span(d, a, 4) == magic and u16(d, a + 4) > 0, f"{block.decode()}: tag {magic!r}, a frame count")
	claim(u16(d, a + 6) in (0, 1) if tag in ("BMA0", "BTA0") else True, f"{tag}: half-word 6 is 0 or 1")
	return a, b + u32(d, b + 4)


def material_animation(d, claim, counts):
	a, end = one_animation(d, claim, "BMA0", b"MAT0", b"M\0AM")
	frames = u16(d, a + 4)
	materials, _ = dictionary(d, a + 8, claim, 20)
	spans = set()
	for _, e in materials:
		for k in range(5):
			value, info = u16(e, 4 * k), u16(e, 4 * k + 2)
			claim(info & 0x1FFF == frames and info >> 14 == 0, "MAT0 track: bits 0-12 the frame count, 14-15 zero")
			if info & 0x2000:
				claim(k == 4 and value <= 31 or k < 4 and value < 0x8000, "MAT0 track: a constant color has bit 15 clear, alpha is 0-31")
				continue
			counts[("MAT0 animated", k)] += 1
			values = span(d, a + value, frames * (1 if k == 4 else 2))
			spans.add((a + value, a + value + len(values)))
			claim(a + value + len(values) <= end, "MAT0 track: values inside the block")
			claim(all(v <= 31 for v in values) if k == 4 else all(u16(values, 2 * i) < 0x8000 for i in range(frames)),
			      "MAT0 track: a frame's color has bit 15 clear, alpha is 0-31")
	spans = sorted(spans)
	claim(all(p[1] <= q[0] for p, q in zip(spans, spans[1:])), "MAT0 tracks: data of tracks is shared whole or not at all")


def srt_animation(d, claim, counts):
	a, end = one_animation(d, claim, "BTA0", b"SRT0", b"M\0AT")
	frames = u16(d, a + 4)
	materials, _ = dictionary(d, a + 8, claim, 40)
	spans = set()
	for _, e in materials:
		for k in range(5):
			n, flags, value = u16(e, 8 * k), u16(e, 8 * k + 2), u32(e, 8 * k + 4)
			claim(n == frames and flags & ~0x3000 == 0, "SRT0 track: the frame count, then bits 12 and 13 only")
			constant, half = flags & 0x2000, flags & 0x1000
			identity = {0: 0x1000, 1: 0x1000, 2: 0x10000000, 3: 0, 4: 0}[k]
			if constant:
				counts[("SRT0 constant", k, bool(half), value == identity)] += 1
				if k == 2:
					sin, cos = sx(value & 0xFFFF, 16), sx(value >> 16, 16)
					claim(abs(sin * sin + cos * cos - ONE * ONE) < ONE * 16, "SRT0 rotation: sine and cosine, a unit pair")
				continue
			counts[("SRT0 animated", k, bool(half))] += 1
			claim(k != 2 or not half, "SRT0 track: rotation values are never marked 16-bit")
			width = 4 if k == 2 else (2 if half else 4)
			values = span(d, a + value, frames * width)
			spans.add((a + value, a + value + len(values)))
			claim(a + value + len(values) <= end, "SRT0 track: values inside the block")
			if k == 2:
				claim(all(abs(sx(u16(values, 4 * i), 16) ** 2 + sx(u16(values, 4 * i + 2), 16) ** 2 - ONE * ONE) < ONE * 16
				          for i in range(frames)), "SRT0 rotation: sine and cosine, a unit pair")
	spans = sorted(spans)
	claim(all(p[1] <= q[0] for p, q in zip(spans, spans[1:])), "SRT0 tracks: data of tracks is shared whole or not at all")


def pattern_animation(d, claim, counts):
	a, end = one_animation(d, claim, "BTP0", b"PAT0", b"M\0PT")
	frames, textures, palettes = u16(d, a + 4), d[a + 6], d[a + 7]
	tex_names, pal_names = u16(d, a + 8), u16(d, a + 10)
	claim(tex_names + 16 * textures == pal_names and a + pal_names + 16 * palettes <= end,
	      "PAT0: texture names, then palette names, 16 bytes each, inside the block")
	materials, _ = dictionary(d, a + 12, claim, 8)
	for _, e in materials:
		keys, flags, rate, at = u16(e, 0), u16(e, 2), u16(e, 4), u16(e, 6)
		claim(keys > 0 and flags == 0, "PAT0 material: a key count, then zero")
		counts["PAT0 rate as keys / frames"] += abs(rate - keys * ONE // frames) <= 1
		counts["PAT0 materials"] += 1
		k = [(u16(d, a + at + 4 * i), d[a + at + 4 * i + 2], d[a + at + 4 * i + 3]) for i in range(keys)]
		claim(a + at + 4 * keys <= a + tex_names, "PAT0 keys: before the names")
		claim(k[0][0] == 0 and all(p[0] < q[0] for p, q in zip(k, k[1:])) and k[-1][0] < frames,
		      "PAT0 keys: frames from 0, rising, below the frame count")
		claim(all(t < textures and p < palettes for _, t, p in k), "PAT0 keys: texture and palette in the lists")


def srt_tracks(d):
	"""A BTA0's frame count and, for each material, its five tracks: a value for a constant one, else a list of a value a
	frame, in units of ONE."""
	a, _ = one_animation(d, Claims(), "BTA0", b"SRT0", b"M\0AT")
	frames = u16(d, a + 4)
	materials, _ = dictionary(d, a + 8, Claims(), 40)
	out = []
	for _, e in materials:
		tracks = []
		for k in range(5):
			flags, value = u16(e, 8 * k + 2), u32(e, 8 * k + 4)
			if flags & 0x2000:
				tracks.append(sx(value, 32))
			elif k == SRT_ROTATION:
				tracks.append(None)  # not compared
			elif flags & 0x1000:
				tracks.append([s16(u16(d, a + value + 2 * f)) for f in range(frames)])
			else:
				tracks.append([i32(d, a + value + 4 * f) for f in range(frames)])
		out.append(tracks)
	return frames, out


def compared_srt(rom, claim):
	"""The texture moves compared with the game's pictures: each model's one BTA0 against SRT_COMPARED. Returns a line
	a model, of the values read."""
	ids = {path: i for i, path in rom.names.items()}
	entries, files = Narc(rom.file(ids[MODEL_ANIMATION_LIST])), Narc(rom.file(ids[MODEL_ANIMATIONS]))
	lines = []
	for model, (want_frames, want_s, want_t, want_scale) in SRT_COMPARED.items():
		e = entries.member(model)
		members = [struct.unpack("<i", span(e, LIST_MEMBERS + 4 * k, 4))[0] for k in range(LIST_SLOTS)]
		srt = []
		for m in members:
			if m >= 0:
				d = files.member(m)
				d = bytes(lz10_member(d) or d)
				if d[:4] == b"BTA0":
					srt.append((m, srt_tracks(d)))
		if not claim(len(srt) == 1, f"texture moves compared: model {model} has one BTA0"):
			lines.append(f"model {model}: {len(srt)} BTA0")
			continue
		member, (frames, materials) = srt[0]
		ends = []
		for tracks in materials:
			s, t = tracks[SRT_SHIFT_S], tracks[SRT_SHIFT_T]
			ends.append(((s[0], s[-1]) if isinstance(s, list) else s, (t[0], t[-1]) if isinstance(t, list) else t,
			             tracks[SRT_SCALE_S], tracks[SRT_SCALE_T]))
		want = (want_s, 0 if want_t is None else want_t, want_scale, want_scale)
		claim(frames == want_frames and len(ends) == 1 and ends[0] == want,
		      f"texture moves compared: model {model}'s frames, S, T and scales are the page's")
		lines.append(f"model {model}: member {member}, {frames} frames, " + "; ".join(
			f"S {s}, T {t}, scales {a}, {b}" for s, t, a, b in ends) + f" (units of {ONE})")
	return lines


def visibility_animation(d, claim, counts):
	a, end = one_animation(d, claim, "BVA0", b"VIS0", b"V\0AV")
	frames, nodes, size, zero = (u16(d, a + k) for k in (4, 6, 8, 10))
	claim(nodes > 0 and zero == 0, "VIS0: a node count, and half-word 10 is 0")
	claim(size == 12 + (frames * nodes + 31) // 32 * 4 and a + size == end,
	      "VIS0: a bit a node a frame after 12 bytes, in whole words, to the block's end; half-word 8 is its size")
	counts["VIS0 nodes"] += nodes


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	claim = Claims()
	counts = collections.Counter()
	models = embedded = in_box = boxed = anims = 0
	matrices = shared = 0
	nodes_of = {}
	for place, d, _ in instances(rom, (b"BMD0", "BMD0@")):
		inside = str(place[-1]).startswith("@")
		try:
			blocks = header(d, claim, 2, exact=not inside)
			claim(list(blocks) in ([b"MDL0"], [b"MDL0", b"TEX0"]), "BMD0: blocks MDL0, then TEX0 if any")
			textures = texture_set(d, blocks[b"TEX0"], Claims()) if b"TEX0" in blocks else None
			entries, _ = dictionary(d, blocks[b"MDL0"] + 8, claim, 4)
			claim(len(entries) == 1, "MDL0: one model a file")
			for _, e in entries:
				m = blocks[b"MDL0"] + u32(e, 0)
				points, (n, scale, box_scale, box) = model(d, m, claim, counts, textures)
				nodes_of[place[:-1]] = d[m + 0x17]
				lo = [box[k] * box_scale / scale for k in range(3)]
				hi = [(box[k] + box[k + 3]) * box_scale / scale for k in range(3)]
				boxed += 1
				in_box += all(lo[k] - 2 <= p[k] <= hi[k] + 2 for p in points for k in range(3))
		except Malformed as e:
			claim(False, f"reads stay inside the file ({e})")
			continue
		models += 1
		embedded += inside
	for place, d, _ in instances(rom, (b"BCA0",)):
		try:
			blocks = header(d, claim, 1)
			claim(list(blocks) == [b"JNT0"], "BCA0: one block, JNT0")
			j = blocks[b"JNT0"]
			entries, _ = dictionary(d, j + 8, claim, 4)
			claim(len(entries) == 1, "JNT0: one animation a file")
			for _, e in entries:
				used, same = animation(d, j + u32(e, 0), j + u32(d, j + 4), claim, None)
				matrices, shared = matrices + used, shared + same
		except Malformed as e:
			claim(False, f"reads stay inside the file ({e})")
			continue
		anims += 1
	others = collections.Counter()
	for tag, check in ((b"BMA0", material_animation), (b"BTA0", srt_animation), (b"BTP0", pattern_animation),
	                   (b"BVA0", visibility_animation)):
		for place, d, _ in instances(rom, (tag,)):
			try:
				check(d, claim, counts)
			except Malformed as e:
				claim(False, f"reads stay inside the file ({e})")
				continue
			others[tag.decode()] += 1
	claim(shared == SHARED_TRACKS, f"tracks: {SHARED_TRACKS} share an earlier track's values whole")
	try:
		moves = compared_srt(rom, claim)
	except Malformed as e:
		claim(False, f"reads stay inside the file ({e})")
		moves = []
	print(f"{models} models ({embedded} in map blocks), {anims} joint animations, "
	      f"{', '.join(f'{n} {t}' for t, n in sorted(others.items()))}")
	print(f"render commands used: {', '.join(f'{op:#04x}: {n}' for op, n in sorted((k, v) for k, v in counts.items() if isinstance(k, int)))}")
	for what, n in sorted(((k, v) for k, v in counts.items() if not isinstance(k, int)), key=str):
		print(f"  {what}: {n}")
	print(f"likely: vertices inside the model's box (2 raw units of slack): {in_box} of {boxed} models")
	print(f"matrix table entries used by joint animations: {matrices}")
	print(f"joint animation tracks on an earlier track's values: {shared}")
	for line in moves:
		print(f"texture move, {line}")
	return claim.report()


if __name__ == "__main__":
	sys.exit(main())
