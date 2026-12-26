"""The PC's mailbox, command 435 (docs/design/mail.md), from a real PC: from the house state of script_commands.py the
test-bed script's 73 is rewritten to give a Turtwig (150) and warp to a Pokémon Center (190), two letters or more are
written into the save's records in RAM, and the player's PC is opened with the keys. Checked, each from a fresh load:
- "give": GIVE to a Turtwig with empty hands: its party entry has the record's 0x38 bytes from battle value 0x14 on and
  the paper as its item, the record is EMPTY and the bag is as before;
- "held" and "back": to a Turtwig with a Potion, or B on the party screen: nothing changes;
- "bag": ERASE, YES: nothing has changed yet; then NO: one paper in the bag and the record EMPTY;
- "full": the same with the Mail pocket full: the bag is as before and the record EMPTY;
- "read": READ changes nothing; the screen goes to black in six steps of two frames;
- "list": with nine letters, Up on the first row makes no sound, and Down on the last none; B ends it, and the script
  goes on 6 frames after the sound (the press is read a frame or two late).
The twelve papers' items are read from the game's table. Frames count from the start of a case.
About 3 min. usage: run.sh mail_mailbox.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_center as center  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
RECORDS, RECORD, KIND = BLOCK0 + 0x4E80, 0x38, 7
BAG, BAG_BYTES, MAIL_POCKET, MAIL_SLOTS = BLOCK0 + 0x630, 0x770, 0x4EC, 12
PAPERS, FIRST_PAPER, KINDS = 0x020F0B64, 137, 12      # the game's table of the kinds' items (the explainer named it)
LETTER_AT, PARTY_ENTRY = 0x14, center.PARTY
SOUND, BRIGHTNESS = 0x02005748, 0x0400006C
MOVE_SOUND, LEAVE_LETTER_SOUND = 0x5DC, 0x5E3
MESSAGE, MAILBOX = 67, 435
POTION, FULL_STACK = 17, 999
EMPTY = bytes.fromhex("0000000000020cff" + "ff" * 22 + "0000" + "ffff0000ffffffff" * 3)
GIVE_AND_WARP = (150, 387, 5), (0x800C, 190, 6, 0, 12, 4, 0, 2)   # a level 5 Turtwig; zone 6, tile (12, 4)
TALK, SLOW = 230, 150            # frames after a key: a question prints for about 160


def letter(kind: int) -> bytes:
	name = [0x12B + kind] * 3 + [0xFFFF] + [0] * 4
	phrases = b"".join(struct.pack("<4H", k, 0, w, 0xFFFF) for k, w in ((0, 1113), (1, 1139), (2, 1403)))
	return struct.pack("<I4B8H4H", 0x1234, kind % 2, 2, 12, kind, *name, 3 << 12 | 25, 0xFFFF, 0xFFFF, 0) + phrases


class Case:
	def __init__(self, nds: Nds, letters: int, item: int = 0, full: bool = False):
		self.nds, self.frame, self.log, self.level = nds, 0, [], 0
		nds.load(str(sc.HOUSE))
		sc.keys(nds, sc.TO_HER)
		done = []

		def rewrite(_address, _size):
			if not done:
				done.append(1)
				nds.write(nds.u32(nds.register("r0") + 8) + 2, words(*GIVE_AND_WARP[0], item, *GIVE_AND_WARP[1]))

		self.hooks = [(sc.handler(nds, 73), rewrite), (SOUND, lambda *_: self.note("sound", nds.register("r0")))]
		self.hooks += [(sc.handler(nds, c), lambda *_, c=c: self.note("command", c)) for c in (MESSAGE, 68, 435, 436)]
		for address, call in self.hooks:
			nds.hook("exec", address, call)
		nds.hold()
		self.go(400)
		for n in range(letters):
			nds.write(RECORDS + RECORD * n, letter(n))
		if full:
			for n in range(MAIL_SLOTS):
				nds.write(BAG + MAIL_POCKET + 4 * n, struct.pack("<HH", FIRST_PAPER + 1 + n % (KINDS - 1), FULL_STACK))
		self.press("a", SLOW)
		self.until(MESSAGE)  # the PC's own menu
		self.press("down", 30)
		self.press("a", SLOW)
		self.until(68)
		self.press("a", 210)
		self.opened = self.saw("command", MAILBOX)
		self.before = self.state()

	def note(self, what, value):
		self.log.append((self.frame, what, value))

	def saw(self, what, value, since=0):
		return [f for f, w, v in self.log if (w, v) == (what, value) and f >= since]

	def go(self, frames):
		for _ in range(frames):
			self.nds.run(1)
			self.frame += 1
			level = self.nds.u32(BRIGHTNESS) & 0x1F
			if level != self.level:
				self.level = level
				self.note("black", level)

	def press(self, key, gap):
		self.note("press", key)
		self.nds.hold(key)
		self.go(4)
		self.nds.hold()
		self.go(gap)

	def until(self, command):
		since = self.frame
		for _ in range(12):
			if self.saw("command", command, since):
				break
			self.press("a", SLOW)
		self.go(30)

	def keys(self, *plan):
		for key, gap in plan:
			self.press(key, gap)
		return self.state()

	def member(self):
		e = PARTY_ENTRY
		pid, check = self.nds.u32(e), self.nds.u32(e + 4) >> 16
		sections = center.crypt(list(struct.unpack("<64H", self.nds.read(e + 8, 128))), check)
		battle = center.crypt(list(struct.unpack("<50H", self.nds.read(e + 0x88, 100))), pid)
		first = 16 * center.ORDERS[(pid >> 13 & 31) % 24].index("A")
		return sections[first + 1], struct.pack("<50H", *battle)[LETTER_AT:LETTER_AT + RECORD]

	def state(self):
		return self.nds.read(RECORDS, RECORD * 20), self.nds.read(BAG, BAG_BYTES), self.member()

	def end(self):
		for address, _ in self.hooks:
			self.nds.hook("exec", address, None)


def erased(box: bytes, record: int = 0) -> bytes:
	return box[:RECORD * record] + EMPTY + box[RECORD * (record + 1):]


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	results = []

	def check(name, ok, seen=""):
		results.append(bool(ok))
		print("\nok  " if ok else "\nFAIL", name, "" if ok else seen, flush=True)

	papers = struct.unpack(f"<{KINDS}H", nds.read(PAPERS, 2 * KINDS))
	to_party = ("a", TALK), ("down", 20), ("down", 20), ("a", 260)
	erase = ("a", TALK), ("down", 30), ("a", 200), ("a", SLOW)  # to the end of the second question's first page

	case = Case(nds, 2)
	check("the papers are items 137 to 148", nds.read(PAPERS, 2 * KINDS) == struct.pack("<12H", *range(137, 149)), papers)
	check("the mailbox opens", case.opened, case.log[-8:])
	box, bag, hands = case.keys(*to_party, ("a", SLOW), ("a", SLOW))
	case.end()
	check("give: the letter and its paper are the member's", hands == (FIRST_PAPER, letter(0)), hands)
	check("give: the record is empty, the other stays", box == erased(case.before[0]), box[:RECORD].hex())
	check("give: the bag is as before", bag == case.before[1])

	case = Case(nds, 2, item=POTION)
	after = case.keys(*to_party, ("a", SLOW), ("a", SLOW))
	case.end()
	check("held: a member with an item changes nothing", after == case.before and after[2][0] == POTION, after[2])

	case = Case(nds, 2)
	after = case.keys(*to_party, ("b", 200))
	case.end()
	check("back: B on the party screen changes nothing", after == case.before)

	case = Case(nds, 2)
	after = case.keys(*erase)
	check("bag: after the first YES nothing has changed", after == case.before)
	box, bag, hands = case.keys(("a", SLOW), ("down", 30), ("a", 200))
	case.end()
	slot = bag[MAIL_POCKET:MAIL_POCKET + 4]
	check("bag: NO puts one paper in the bag", slot == struct.pack("<HH", FIRST_PAPER, 1) and hands == case.before[2], slot.hex())
	check("bag: the record is empty", box == erased(case.before[0]), box[:RECORD].hex())

	case = Case(nds, 2, full=True)
	box, bag, _ = case.keys(*erase, ("a", SLOW), ("down", 30), ("a", 200))
	case.end()
	check("full: the paper is lost", bag == case.before[1] and box == erased(case.before[0]), box[:RECORD].hex())

	case = Case(nds, 2)
	since = case.frame
	case.keys(("a", TALK), ("a", 260))
	fades = [(f, v) for f, w, v in case.log if w == "black" and f >= since]
	after = case.keys(("a", 260))
	case.end()
	steps = [b[0] - a[0] for a, b in zip(fades[:6], fades[1:6])]
	check("read: nothing changes", after == case.before)
	check("read: black in six steps of two frames", [v for _, v in fades[:6]] == [2, 5, 7, 10, 13, 16] and steps == [2] * 5, fades)
	check("read: the letter is left with its own sound", case.saw("sound", LEAVE_LETTER_SOUND, since))

	case = Case(nds, 9)
	since = case.frame
	case.keys(("up", 20))
	check("list: Up on the first row is quiet", not case.saw("sound", MOVE_SOUND, since))
	case.keys(*[("down", 20)] * 9)
	check("list: nine rows down to CANCEL", len(case.saw("sound", MOVE_SOUND, since)) == 9, case.saw("sound", MOVE_SOUND, since))
	since = case.frame
	case.keys(("down", 20))
	check("list: Down on CANCEL is quiet", not case.saw("sound", MOVE_SOUND, since))
	since = case.frame
	case.keys(("b", 40))
	case.end()
	left, goes = case.saw("sound", MOVE_SOUND, since), case.saw("command", 68, since)
	check("list: the script goes on 6 frames after B's sound", left and goes and goes[0] - left[0] == 6,
		  [e for e in case.log if e[0] >= since])
	print(f"{sum(results)} of {len(results)} pass")
	return 0 if all(results) else 1


if __name__ == "__main__":
	sys.exit(main())
