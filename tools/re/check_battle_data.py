#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/moves.md, items.md and trainers.md.

The game's table of archive paths names the files; each record of the move table, the item table, the trainer table
and every trainer's party is checked field by field against the stated layout, every byte included; the type table
in the battle overlay is read to its end mark. Cross-references between tables are checked too, and so are the files'
FAT ids and the counts the pages give.

Prints ids and counts only, never the data. Usage: check_battle_data.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import Narc, Rom

PATHS = 0x02100498
ITEM_TABLE, ITEM_COUNT = 0x020F0CC4, 468  # items.md, Item numbers and records
MACHINE_MOVES = 0x020F0BFC  # items.md, TMs' moves
FILES = {"moves": (9, "poketool/waza/pl_waza_tbl.narc"), "items": (15, "itemtool/itemdata/pl_item_data.narc"),
         "trainers": (57, "poketool/trainer/trdata.narc"), "parties": (58, "poketool/trainer/trpoke.narc")}
LEFTOVERS = ("poketool/waza/waza_tbl.narc", "itemtool/itemdata/item_data.narc")
# Which file, on each page: the FAT id of each path.
FAT_IDS = {
	"moves": {"poketool/waza/pl_waza_tbl.narc": 445, "poketool/waza/waza_tbl.narc": 446},
	"items": {"itemtool/itemdata/pl_item_data.narc": 402, "itemtool/itemdata/item_data.narc": 399},
	"trainers": {"poketool/trainer/trdata.narc": 439, "poketool/trainer/trpoke.narc": 440},
}
OLD_MOVES_CHANGED = 1  # moves.md: records of waza_tbl.narc that differ from pl_waza_tbl.narc
EFFECTS, EFFECT_SCRIPTS = "battle/skill/be_seq.narc", 277
BATTLE_OVERLAY, BATTLE_OVERLAY_RAM, TYPE_TABLE = 16, 0x0223B140, 0x0226ECD4
TYPE_ROWS, ROWS_BEFORE_SPLIT = 110, 108  # moves.md, Type table: rows that are not end marks
TRAINER_COUNT = 928
TYPES, NO_TYPE = 18, 31
SPECIES = 493
MOVE_SIZE, ITEM_SIZE, TRAINER_SIZE = 16, 34, 20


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

	h = rom.header
	arm9, base = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]], h.arm9[2]

	def string(a):
		o = a - base
		return arm9[o:arm9.index(b"\0", o)].decode("latin-1")

	paths, k = [], 0
	while True:
		p = struct.unpack_from("<I", arm9, PATHS - base + 4 * k)[0]
		if not base <= p < base + len(arm9):
			break
		paths.append(string(p))
		k += 1
	for number, path in FILES.values():
		claim(paths[number] == path, "the path table names the move, item, trainer and party files")
	claim(not set(LEFTOVERS) & set(paths), "the path table does not name the older move and item files")
	for page, files in FAT_IDS.items():
		for path, fat in files.items():
			claim(ids.get(path) == fat, f"{page}: the FAT ids of the files")

	def records(path, size=None):
		n = Narc(rom.file(ids[path]))
		out = [n.member(i) for i in range(n.count)]
		if size is not None:
			claim(all(len(m) == size for m in out), f"{path}: every record {size} bytes")
		return out

	effects = Narc(rom.file(ids[EFFECTS])).count
	claim(effects == EFFECT_SCRIPTS, f"moves: the effect archive has {EFFECT_SCRIPTS} scripts")
	moves = records(FILES["moves"][1], MOVE_SIZE)
	old = records(LEFTOVERS[0])
	changed = sum(a != b for a, b in zip(old, moves))
	claim(len(old) == len(moves) and changed == OLD_MOVES_CHANGED,
	      f"moves: waza_tbl.narc differs from pl_waza_tbl.narc in {OLD_MOVES_CHANGED} record")
	claim(not any(moves[0]), "move 0: all zero")
	for m in moves[1:]:
		effect, kind, power, type_, accuracy, pp, chance, target, priority, flags, contest, appeal, pad = \
			struct.unpack("<HBBBBBBHbBBBH", m)
		claim(effect < effects, "moves: the effect is a script number of archive 30")
		claim(kind <= 2, "moves: the class is 0, 1 or 2")
		claim((power == 0) == (kind == 2), "moves: power is 0 exactly when the class is 2")
		claim(type_ < TYPES, "moves: the type is below 18")
		claim(accuracy <= 100, "moves: accuracy at most 100")
		claim(pp in (1,) or (pp % 5 == 0 and 5 <= pp <= 40), "moves: PP a multiple of 5 up to 40, or 1")
		claim(chance <= 100, "moves: the effect chance at most 100")
		claim(target == 0 or (target & (target - 1) == 0 and target <= 0x400), "moves: the target is 0 or one bit, up to bit 10")
		claim(-7 <= priority <= 5, "moves: priority from -7 to 5")
		claim(appeal <= 4, "moves: the contest kind 0-4")
		claim(contest < 24, "moves: the contest effect below 24")
		claim(pad == 0, "moves: the last two bytes are zero")

	items = records(FILES["items"][1], ITEM_SIZE)
	claim(not any(items[0]), "item 0: all zero")
	for m in items[1:]:
		bits = struct.unpack_from("<H", m, 8)[0]
		claim((m[7] == 0) == (bits & 31 == NO_TYPE), "items: the natural power is 0 exactly when the type bits are 31")
		claim(bits & 31 == NO_TYPE or bits & 31 < TYPES, "items: the type bits are a type or 31")
		claim(m[11] <= 3 and m[12] <= 1, "items: byte 11 is 0-3, byte 12 is 0 or 1")
		claim(m[13] == 0 and m[32] == 0 and m[33] == 0, "items: bytes 13, 32 and 33 are zero")
	table = [struct.unpack_from("<H", arm9, ITEM_TABLE - base + 8 * i)[0] for i in range(ITEM_COUNT)]
	claim(table[0] == 0, "item table: item 0 names record 0")
	for record in table:
		claim(record < len(items), "item table: every item names a record")
		if record < len(items):
			claim(struct.unpack_from("<H", items[record], 8)[0] >> 7 & 15 < 8, "item table: every item's pocket is 0-7")
	claim(set(table) == set(range(len(items))), "item table: every record is named by an item")
	taught = struct.unpack_from("<100H", arm9, MACHINE_MOVES - base)
	claim(all(0 < m < len(moves) for m in taught), "TMs' moves: each of the 100 is a move")
	claim(len(set(taught)) == 100, "TMs' moves: no move twice")
	claim(MACHINE_MOVES + 200 == ITEM_TABLE, "TMs' moves: the table ends where the item table starts")

	trainers = records(FILES["trainers"][1], TRAINER_SIZE)
	parties = records(FILES["parties"][1])
	claim(len(trainers) == len(parties), "a party for each trainer, by the same number")
	claim(len(trainers) == TRAINER_COUNT and len(parties) == TRAINER_COUNT,
	      f"trainers: both archives have {TRAINER_COUNT} members")
	kinds = collections.Counter()
	for t, p in zip(trainers, parties):
		form, klass, zero, count, *rest = struct.unpack("<BBBB4HIB3B", t)
		held, ai, battle, tail = rest[:4], rest[4], rest[5], rest[6:]
		claim(form <= 3 and zero == 0 and not any(tail), "trainers: format 0-3; bytes 2 and 17-19 zero")
		claim(count <= 6, "trainers: at most 6 Pokémon")
		claim(battle in (0, 2), "trainers: byte 16 is 0 or 2")
		entry = 8 + (2 if form & 2 else 0) + (8 if form & 1 else 0)
		size = max(count, 1) * entry
		claim(len(p) == size + (-size) % 4, "parties: one entry per Pokémon (8 bytes, 2 more with an item, 8 more "
		                                     "with moves), padded to 4 bytes; an empty party holds one empty entry")
		kinds[form] += 1
		for k in range(count):
			e = p[k * entry:(k + 1) * entry]
			level, species = struct.unpack_from("<HH", e, 2)
			claim(1 <= level <= 100, "parties: level 1-100")
			claim(1 <= species & 0x3FF <= SPECIES and species >> 10 < 8, "parties: species 1-493 in 10 bits, a form above")
			if form & 1:
				mv = struct.unpack_from("<4H", e, 6 + (2 if form & 2 else 0))
				claim(all(x < len(moves) for x in mv), "parties: moves are move numbers")
		if count == 0:
			claim(not any(p), "an empty party's entry is zero")

	ov = next(o for o in rom.overlays if o.id == BATTLE_OVERLAY)
	code, ram = rom.file(ov.file_id), ov.ram
	claim(ram == BATTLE_OVERLAY_RAM, f"overlay {BATTLE_OVERLAY} is loaded at 0x{BATTLE_OVERLAY_RAM:08X}")
	claim(struct.pack("<I", TYPE_TABLE) in code, "the type table's address is in the battle overlay's code")
	at, rows, marks = TYPE_TABLE - ram, [], []
	while code[at] != 0xFF:
		if code[at] == 0xFE:
			marks.append(len(rows))
		else:
			rows.append(tuple(code[at:at + 3]))
		at += 3
	claim(code[at + 1] == 0xFF, "the type table ends with FF FF")
	claim(len(marks) == 1 and code[TYPE_TABLE - ram + 3 * marks[0] + 1] == 0xFE, "one FE FE row splits the type table")
	claim(len(rows) == TYPE_ROWS and marks == [ROWS_BEFORE_SPLIT],
	      f"the type table: {TYPE_ROWS} rows, {ROWS_BEFORE_SPLIT} before the FE FE row")
	claim(bool(marks) and code[TYPE_TABLE - ram + 3 * marks[0] + 2] == 0 and code[at + 2] == 0,
	      "the type table: the FE and FF rows' third byte is 00")
	claim(all(a < TYPES and d < TYPES and m in (0, 5, 20) for a, d, m in rows), "type rows: two types and 0, 5 or 20")
	claim(len({(a, d) for a, d, _ in rows}) == len(rows), "type rows: no pair twice")
	print(f"{len(moves)} moves, {len(items)} item records, {len(trainers)} trainers (formats {dict(sorted(kinds.items()))}), "
	      f"type table: {len(rows)} rows, {marks[0] if marks else '-'} before the split")
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
