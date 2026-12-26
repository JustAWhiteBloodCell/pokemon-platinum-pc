"""Letters written, taken and rewritten (docs/design/mail.md): on Route 201, from grass-jit.dst, with papers put into the
bag and the party's entries written in RAM, and at a real PC (mail_mailbox.py). Checked, each from a fresh load:
- "give": GIVE on a paper in the bag, a phrase on the first plate, CONFIRM: the member holds the paper and the letter
  with every byte as expected, one paper leaves the bag, and record 0x2D and the score go up;
- "icons": the letter's icons are the member's and those of the next two, for eggs and for species with forms;
- "stop": CANCEL and YES: nothing changes; "holds": a member with an item, asked first, gives it back to the bag;
- "pc", "bag", "pc full", "bag full" and "keep": the party's MAIL, TAKE;
- "again": the mailbox's ERASE and a new letter on its paper: written, stopped before and after an item is switched
  (the game then puts two papers in the bag), and refused.
About 6 min. usage: run.sh mail_letter.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import mail_mailbox as box  # noqa: E402
import script_center as center  # noqa: E402
from card_picture import RECORDS, RECORDS_SIZE, crypt  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

STATE = ROOT / ".harness/states/grass-jit.dst"
PARTY, ENTRY, OPTIONS, NAME = center.PARTY, 0xEC, 0x0227E214, box.BLOCK0 + 0x68
MAIL, GRASS, STEEL, ORAN = box.BAG + box.MAIL_POCKET, 137, 142, 155
BERRIES = box.BAG + 0x5BC
LETTERS_RECORD, SCORE = 0x2D, 1
MOVE, OPEN, SCREEN, PHRASE = 20, 150, 250, 220     # frames after a key: a cursor, a menu, a screen with its fades
TO_MAIL = [("x", 60), ("down", MOVE), ("a", OPEN)] + [("right", 40)] * 5
GIVE = TO_MAIL + [("a", 60), ("down", MOVE), ("a", 200)]
WRITE = [("a", 200), ("a", 120), ("right", MOVE), ("a", 120), ("a", 120), ("down", MOVE), ("a", OPEN), ("a", PHRASE)]
ASKED = [("a", OPEN), ("a", OPEN), ("a", SCREEN)]     # a member with an item: the question's pages, then YES
CONFIRM = [("down", MOVE)] * 3 + [("a", 400), ("a", OPEN)]
TAKE = [("x", 60), ("a", 120), ("a", 60), ("down", MOVE), ("down", MOVE), ("a", 60), ("down", MOVE), ("a", 100)]
# species, form: the icon's number and its colour row, and the form kept apart
FORMS = {(386, 1): (503, 0, 0), (386, 2): (504, 0, 0), (386, 3): (505, 0, 0), (412, 0): (419, 1, 0), (412, 1): (534, 1, 0),
		 (412, 2): (535, 0, 0), (413, 1): (536, 1, 0), (413, 2): (537, 0, 0), (422, 1): (538, 0, 0), (423, 1): (539, 0, 0),
		 (479, 1): (486, 0, 1), (479, 5): (486, 0, 5), (487, 1): (494, 0, 1), (492, 1): (499, 1, 1), (201, 5): (511, 0, 0)}


class Member:
	def __init__(self, nds: Nds, place: int):
		self.nds, at = nds, PARTY + ENTRY * place
		self.pid, check = nds.u32(at), nds.u32(at + 4) >> 16
		self.sections = center.crypt(list(struct.unpack("<64H", nds.read(at + 8, 128))), check)
		self.battle = center.crypt(list(struct.unpack("<50H", nds.read(at + 0x88, 100))), self.pid)

	def section(self, letter: str) -> int:
		return 16 * center.ORDERS[(self.pid >> 13 & 31) % 24].index(letter)

	def put(self, place: int = 0):
		at, check = PARTY + ENTRY * place, sum(self.sections) & 0xFFFF
		self.nds.write(at, struct.pack("<IHH", self.pid, 0, check))
		self.nds.write(at + 8, struct.pack("<64H", *center.crypt(self.sections, check)))
		self.nds.write(at + 0x88, struct.pack("<50H", *center.crypt(self.battle, self.pid)))

	def hold(self, item: int, letter: bytes = b""):
		self.sections[self.section("A") + 1] = item
		if letter:
			self.battle[box.LETTER_AT // 2:(box.LETTER_AT + box.RECORD) // 2] = struct.unpack("<28H", letter)
		self.put()

	def held(self) -> tuple[int, bytes]:
		letter = struct.pack("<50H", *self.battle)[box.LETTER_AT:box.LETTER_AT + box.RECORD]
		return self.sections[self.section("A") + 1], letter


def party(nds: Nds, *members: tuple) -> None:
	"""Members (species, form, egg), copies of the first."""
	for place, (species, form, egg) in enumerate(members):
		m = Member(nds, 0)
		a, b = m.section("A"), m.section("B")
		m.sections[a:a + 2] = [species, 0]
		word = m.sections[b + 9] & ~0x4000 | (0x4000 if egg else 0)
		m.sections[b + 9], m.sections[b + 12] = word, m.sections[b + 12] & ~0xF8 | form << 3
		m.put(place)
	nds.write(PARTY - 4, struct.pack("<I", len(members)))


def records(nds: Nds) -> tuple[int, int]:
	section = bytearray(nds.read(box.BLOCK0 + RECORDS, RECORDS_SIZE))
	crypt(section, struct.unpack_from("<I", section, 0x1B8)[0])
	return struct.unpack_from("<I", section, 4 * LETTERS_RECORD)[0], struct.unpack_from("<I", section, 4 * SCORE)[0]


def keys(nds: Nds, plan: list) -> None:
	for key, gap in plan:
		nds.hold(key)
		nds.run(3)
		nds.hold()
		nds.run(gap)


def quick(nds: Nds) -> None:
	nds.w16(OPTIONS, nds.u16(OPTIONS) & ~0xF | 2)     # the text at its fastest


def ran(nds: Nds, setup, plan: list) -> None:
	nds.load(str(STATE))
	nds.run(5)
	nds.write(MAIL, struct.pack("<HHHH", GRASS, 2, STEEL, 1))
	quick(nds)
	setup()
	keys(nds, plan)


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	results = []

	def check(name, ok, seen=""):
		results.append(bool(ok))
		print("\nok  " if ok else "\nFAIL", name, "" if ok else seen, flush=True)

	def stock():
		return nds.read(MAIL, 8), nds.read(BERRIES, 4)

	full = struct.pack("<HHHH", GRASS, 2, STEEL, 1), bytes(4)
	one_less = struct.pack("<HHHH", GRASS, 1, STEEL, 1)
	icons = lambda letter: [(v & 0xFFF, v >> 12) for v in struct.unpack_from("<3H", letter, 0x18)]  # noqa: E731

	counts = []

	def three():
		party(nds, (1, 0, False), (4, 0, False), (7, 0, True), (25, 0, False))
		counts.append(records(nds))

	ran(nds, three, GIVE + [("a", SCREEN)] + WRITE + CONFIRM)
	item, letter = Member(nds, 0).held()
	name = nds.read(NAME, 16)
	check("give: the member holds the paper, and one is gone", item == GRASS and stock()[0] == one_less, (item, stock()))
	check("give: the letter's head: the player's id, language 2, game 12, the paper's kind and the name",
		  letter[:4] == nds.read(NAME + 16, 4) and letter[5:8] == bytes([2, 12, 0]) and letter[8:0x18] == name, letter.hex())
	kind, sentence, word, no_word = struct.unpack_from("<4H", letter, 0x20)
	check("give: the first phrase is of kind 3, with its word", (kind, sentence, no_word) == (3, 0, 0xFFFF) and word != 0xFFFF,
		  letter[0x20:].hex())
	check("give: the others have no kind and no words", all(
		(k, a, b) == (0xFFFF,) * 3 for k, _, a, b in struct.iter_unpack("<4H", letter[0x28:])), letter[0x28:].hex())
	check("give: the member's icon and the next two's, an egg's 501", icons(letter) == [(8, 1), (11, 0), (501, 1)], icons(letter))
	now = records(nds)
	check(f"give: record {LETTERS_RECORD:#x} goes up by 1", now[0] == counts[0][0] + 1, (counts, now))
	print("\nthe score goes from", counts[0][1], "to", now[1], flush=True)

	forms = list(FORMS.items())
	for at in range(0, len(forms), 3):
		some = forms[at:at + 3]
		ran(nds, lambda: party(nds, *[(*who, False) for who, _ in some]), GIVE + [("a", SCREEN)] + WRITE + CONFIRM)
		_, letter = Member(nds, 0).held()
		apart = struct.unpack_from("<H", letter, 0x1E)[0]
		seen = [(*icon, apart >> 5 * n & 31) for n, icon in enumerate(icons(letter))]
		check(f"icons: {[who for who, _ in some]}", seen == [icon for _, icon in some], seen)

	last = lambda: party(nds, (1, 0, False), (4, 0, False))  # noqa: E731
	ran(nds, last, GIVE + [("right", MOVE), ("a", SCREEN)] + WRITE + CONFIRM)
	_, letter = Member(nds, 1).held()
	check("icons: the last member's alone", icons(letter) == [(11, 0), (0xFFF, 15), (0xFFF, 15)], icons(letter))

	ran(nds, lambda: None, GIVE + [("a", SCREEN), ("b", OPEN), ("a", SCREEN)])
	check("stop: nothing changes", Member(nds, 0).held()[0] == 0 and stock() == full, stock())
	ran(nds, lambda: Member(nds, 0).hold(ORAN), GIVE + ASKED + WRITE + CONFIRM)
	check("holds: the item is back in the bag", Member(nds, 0).held()[0] == GRASS and
		  stock() == (one_less, struct.pack("<HH", ORAN, 1)), stock())

	old = box.letter(0)

	def holder(fill=None):
		def setup():
			Member(nds, 0).hold(GRASS, old)
			if fill:
				fill()
		return setup

	first = lambda: nds.read(box.RECORDS, box.RECORD)  # noqa: E731
	ran(nds, holder(), TAKE + [("a", OPEN)])
	check("pc: the letter is the mailbox's first, and gone from its holder", first() == old and
		  Member(nds, 0).held()[0] == 0 and Member(nds, 0).held()[1] != old, Member(nds, 0).held())
	ran(nds, holder(lambda: [nds.write(box.RECORDS + box.RECORD * n, box.letter(1)) for n in range(20)]), TAKE + [("a", OPEN)])
	check("pc full: nothing changes", Member(nds, 0).held() == (GRASS, old) and first() == box.letter(1))
	ran(nds, holder(), TAKE + [("down", MOVE), ("a", OPEN), ("a", OPEN)])
	check("bag: the paper is in the bag, the mailbox as before", Member(nds, 0).held()[0] == 0 and
		  stock()[0] == struct.pack("<HHHH", GRASS, 3, STEEL, 1) and first() != old, stock())
	ran(nds, holder(lambda: nds.write(MAIL, struct.pack("<HH", GRASS, box.FULL_STACK))), TAKE + [("down", MOVE), ("a", OPEN), ("a", OPEN)])
	check("bag full: nothing changes", Member(nds, 0).held() == (GRASS, old))
	ran(nds, holder(), TAKE + [("b", OPEN), ("b", OPEN)])
	check("keep: nothing changes", Member(nds, 0).held() == (GRASS, old) and stock() == full)

	erase = ("a", box.TALK), ("down", 30), ("a", 200), ("a", box.SLOW), ("a", box.SLOW)
	switch, stop = [("a", SCREEN), *ASKED], [("b", OPEN), ("a", SCREEN)]
	for name, held, plan, papers in (
			("again", ORAN, switch + WRITE + CONFIRM, 0), ("again, stopped", 0, [("a", SCREEN)] * 2 + stop, 1),
			("again, stopped after the switch", ORAN, switch + stop, 2), ("again, no switch", ORAN, switch[:3] + [("b", SCREEN)], 1),
			("again, B", ORAN, [("b", SCREEN)], 1), ("again, to a letter's holder", STEEL, [("a", SCREEN)] * 3, 1)):
		case = box.Case(nds, 2)
		case.keys(*erase)
		Member(nds, 0).hold(held, box.letter(5) if held == STEEL else b"")
		quick(nds)
		case.keys(*plan)
		case.end()
		records_now, bag, (item, letter) = case.state()
		check(f"{name}: the record is empty, the other stays", records_now == box.erased(case.before[0]), records_now[:56].hex())
		seen = bag[box.MAIL_POCKET:box.MAIL_POCKET + 4], bag[0x5BC:0x5C0]
		check(f"{name}: {papers} papers in the bag", seen[0] == (struct.pack("<HH", GRASS, papers) if papers else bytes(4)), seen)
		if papers:
			check(f"{name}: the member keeps what it holds", item == held and seen[1] == bytes(4), (item, seen))
		else:
			check(f"{name}: the member holds a new letter, its item is in the bag",
				  item == GRASS and letter[0x20] == 3 and seen[1] == struct.pack("<HH", ORAN, 1), (item, seen))
	print(f"{sum(results)} of {len(results)} pass")
	return 0 if all(results) else 1


if __name__ == "__main__":
	sys.exit(main())
