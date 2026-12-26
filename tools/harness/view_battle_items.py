#!/usr/bin/env python3
"""What the battle says of an item used, by the player or the trainer (docs/design/battle-view.md, An item used), and when.

	run.sh tools/harness/view_battle_items.py ROM menu [x]
	run.sh tools/harness/view_battle_items.py ROM CASE...

As view_battle_unsaid.py, but the kept state's bag has the items of SHELVES: `menu` makes it. A case's turn is the item, the
player's by touch or the trainer's from its own four slots, against Splash. Prints, by frame from the last touch, the lines, the
sounds, each change of both HP, and of both statuses. Interpreter. Prints numbers only."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_doubles import CONDITION, HP, MAX_HP, moves, SPEED, STATUS, u16  # noqa: E402
from battle_force import BATTLE_RNG, BATTLER_SIZE, BATTLERS, STATES  # noqa: E402
from battle_items import BATTLE_ITEMS, BATTLE_POCKET, MEMBERS, set_member, set_pp, STATUS_POCKET  # noqa: E402
from battle_turns import (AI_FLAGS_AT, BAG_BUTTON, BAG_MEDICINE, crypt, ENTRY, HEAL_POCKET, party_copies,  # noqa: E402
                          trainer_parties, TRAINER_ITEMS, TRAINER_SIZE, USE_BUTTON)
from nds import Nds  # noqa: E402
from script_commands import patched, words  # noqa: E402
from view_battle_scene import BLOCK0, FIGHT, FIRST_MOVE, MENU_SETTLES, MESSAGE_FETCH, PARTY_BYTES, PARTY_SECTION, TRAINER, WHAT_WILL  # noqa: E402
from view_battle_stages import log, PLAY_SOUND, SEED, SPLASH  # noqa: E402

KEPT = "view-items-interp.dst"
KEPT_FIRST = "view-items-x-interp.dst"   # where the trainer has X_ATTACK as its first Pokemon comes in
TURN = 2400   # frames of a turn at most
RAM, RAM_END = 0x02000000, 0x02400000
PLACES = ((64, 30), (190, 30), (64, 80), (190, 80), (64, 125), (190, 125))   # of a pocket's page
POTION, FULL_RESTORE, ETHER, X_ATTACK, GUARD_SPEC, DIRE_HIT = 17, 23, 38, 57, 55, 56
ANTIDOTE, BURN_HEAL, AWAKENING, PARLYZ_HEAL, FULL_HEAL, REVIVE = 18, 19, 21, 22, 27, 28
SHELVES = {HEAL_POCKET: (POTION, FULL_RESTORE, ETHER), STATUS_POCKET: (FULL_RESTORE, ANTIDOTE, AWAKENING, PARLYZ_HEAL, FULL_HEAL, REVIVE),
           BATTLE_ITEMS: (X_ATTACK, GUARD_SPEC, DIRE_HIT)}
MEDICINE = (POTION, *SHELVES[STATUS_POCKET], ETHER)
HURT, WHOLE = 150, 200
PP, FEW = 0x2C, (3, 3, 3, 3)
OUT_OF_MEMBERS = (128, 170)   # leaves the members after an item whose effect they show
POISONED, BURNED, ASLEEP, PARALYSED, CONFUSED, IN_LOVE = 8, 0x10, 3, 0x40, 3, 0x20000
FIRST_MOVE_OF_FOUR = (64, 50)

# Per case: who uses which item, the user's status and condition, and on which member.
CASES = {
	"potion": (0, POTION, 0, 0, 0), "restore": (0, FULL_RESTORE, POISONED, CONFUSED, 0), "ether": (0, ETHER, 0, 0, 0),
	"antidote": (0, ANTIDOTE, POISONED, 0, 0), "awake": (0, AWAKENING, ASLEEP, 0, 0),
	"paralysis": (0, PARLYZ_HEAL, PARALYSED, 0, 0), "full-confused": (0, FULL_HEAL, 0, CONFUSED, 0), "full-love": (0, FULL_HEAL, 0, IN_LOVE, 0),
	"revive": (0, REVIVE, 0, 0, 1), "potion-bench": (0, POTION, 0, 0, 1), "x-attack": (0, X_ATTACK, 0, 0, 0),
	"guard": (0, GUARD_SPEC, 0, 0, 0), "dire": (0, DIRE_HIT, 0, 0, 0),
	"foe-potion": (1, POTION, 0, 0, 0), "foe-restore": (1, FULL_RESTORE, POISONED, 0, 0), "foe-antidote": (1, ANTIDOTE, POISONED, 0, 0),
	"foe-burn": (1, BURN_HEAL, BURNED, 0, 0), "foe-awake": (1, AWAKENING, ASLEEP, 0, 0), "foe-paralysis": (1, PARLYZ_HEAL, PARALYSED, 0, 0),
	"foe-x-attack": (1, X_ATTACK, 0, 0, 0), "foe-full": (1, FULL_HEAL, POISONED, 0, 0), "foe-full-confused": (1, FULL_HEAL, 0, CONFUSED, 0),
	**{f"foe-full-{name}": (1, FULL_HEAL, status, 0, 0) for name, status in (("burn", BURNED), ("asleep", ASLEEP), ("paralysis", PARALYSED))},
	"foe-whole-full": (1, FULL_HEAL, POISONED, 0, 0), "foe-whole-antidote": (1, ANTIDOTE, POISONED, 0, 0),
	"full-poison": (0, FULL_HEAL, POISONED, 0, 0), "full-both": (0, FULL_HEAL, POISONED, CONFUSED, 0),
	"restore-whole": (0, FULL_RESTORE, POISONED, 0, 0),
}


def keep_menu(rom: str, first: bool) -> None:
	n = Nds(rom, jit=False)
	n.load(STATES / "two-wild-interp.dst")
	party = bytes(n.read(BLOCK0 + PARTY_SECTION, PARTY_BYTES))

	def before(m: Nds) -> None:
		m.write(BLOCK0 + PARTY_SECTION, party)
		for at, items in ((BAG_MEDICINE, MEDICINE), (BATTLE_POCKET, SHELVES[BATTLE_ITEMS])):
			m.write(at, b"".join(struct.pack("<HH", item, 5) for item in items) + bytes(4))

	patched(n, words(229, TRAINER, 0, 0), before=before)
	seen: list[int] = []
	n.hook("exec", MESSAGE_FETCH, lambda a, s: seen.append(n.register("r1")))
	while WHAT_WILL not in seen:
		n.run(1)
		work = n.u32(AI_FLAGS_AT[0])
		if first and RAM <= work < RAM_END:
			n.w16(work + TRAINER_ITEMS, X_ATTACK)
			n.write(work + TRAINER_SIZE, bytes([1]))
	n.run(MENU_SETTLES)
	n.save(STATES / (KEPT_FIRST if first else KEPT))


def touch(n: Nds, at: tuple, wait: int = 60) -> None:
	n.touch(*at)
	n.run(8)
	n.touch(None)
	n.run(wait)


def play(n: Nds, name: str) -> None:
	who, item, status, condition, member = CASES[name]
	early = who == 1 and item == X_ATTACK
	n.load(STATES / (KEPT_FIRST if early else KEPT))
	hurt = WHOLE if "whole" in name else HURT
	foe_hp = WHOLE if "whole" in name else WHOLE // 5
	edits = {**{(b, HP): u16(WHOLE) for b in (0, 1)}, **{(b, MAX_HP): u16(WHOLE) for b in (0, 1)}, (0, SPEED): u16(99), (1, SPEED): u16(9),
	         **moves(0, *[SPLASH] * 4), **moves(1, *[SPLASH] * 4), (who, STATUS): struct.pack("<I", status),
	         (who, CONDITION): struct.pack("<I", condition), (who, HP): u16(hurt if who == 0 else foe_hp)}
	for (b, offset), data in edits.items():
		n.write(BATTLERS + BATTLER_SIZE * b + offset, data)
	copies = party_copies(n)
	for at in [a for a in copies if a + ENTRY in copies] or copies:
		if who == 0:
			set_member(n, at, 0, status, hurt)
		if item == ETHER:
			set_pp(n, at, FEW)
			n.write(BATTLERS + PP, bytes(FEW))
		if member:
			set_member(n, at, 1, 0, 0 if item == REVIVE else 5)
	if who == 1 and not early:
		for at in trainer_parties(n):   # an item's heal reads the entry
			pid = n.u32(at)
			values = crypt(list(struct.unpack("<50H", n.read(at + 0x88, 100))), pid)
			values[0], values[3], values[4] = status, foe_hp, WHOLE
			n.write(at + 0x88, struct.pack("<50H", *crypt(values, pid)))
		work = n.u32(AI_FLAGS_AT[0])
		for k in range(4):
			n.w16(work + TRAINER_ITEMS + 2 * k, item if k == 0 else 0)
		n.write(work + TRAINER_SIZE, bytes([1]))
		# It chose as the menu opened: its item comes in the next turn.
		touch(n, FIGHT, 40)
		touch(n, FIRST_MOVE, 0)
		log.clear()
		while not any(kind == "line" and what[1] == WHAT_WILL for _, kind, what in log):
			n.run(1)
		n.run(MENU_SETTLES)
	n.w32(BATTLE_RNG, SEED)
	log.clear()
	if who == 0:
		pocket, shelf = next((p, s) for p, s in SHELVES.items() if item in s)
		touch(n, BAG_BUTTON)
		touch(n, pocket)
		touch(n, PLACES[shelf.index(item)])
		touch(n, USE_BUTTON)
		if pocket != BATTLE_ITEMS:
			touch(n, MEMBERS[member])
		if item == ETHER:
			touch(n, FIRST_MOVE_OF_FOUR)
		if member or item == ETHER:
			n.run(500)
			touch(n, OUT_OF_MEMBERS)
	else:
		touch(n, FIGHT, 40)
		touch(n, FIRST_MOVE, 0)
	start = n.frame - 68
	seen = lambda: " ".join(f"{n.u16(BATTLERS + BATTLER_SIZE * b + f):x}" for b in (0, 1) for f in (HP, STATUS))  # noqa: E731
	last = seen()
	while n.frame < start + TURN:
		n.run(1)
		if (now := seen()) != last:
			last = now
			log.append((n.frame, "hp and status", now))
		if any(kind == "line" and what[1] == WHAT_WILL and f > start + 60 for f, kind, what in log):
			break
	print("\ncase", name)
	for f, kind, what in log:
		print(f - start, kind, *([f"{what[0]:#x}", what[1]] if kind == "line" else [what]))
	sys.stdout.flush()


def main() -> int:
	if len(sys.argv) < 3:
		print(__doc__)
		return 2
	if sys.argv[2] == "menu":
		keep_menu(sys.argv[1], "x" in sys.argv[3:])
		return 0
	n = Nds(sys.argv[1], jit=False)
	n.load(STATES / KEPT)
	n.hook("exec", MESSAGE_FETCH, lambda a, s: log.append((n.frame, "line", (n.register("r0"), n.register("r1")))))
	n.hook("exec", PLAY_SOUND, lambda a, s: log.append((n.frame, "sound", n.register("r0"))))
	for name in sys.argv[2:]:
		play(n, name)
	return 0


if __name__ == "__main__":
	sys.exit(main())
