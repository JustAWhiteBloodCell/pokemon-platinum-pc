"""HP lost at the turn's end: how the battle shows it (docs/design/battle-view.md, Playing) and in which order it is taken
(docs/re/battle.md, The turn's end). A single battle's one turn, both sides using Splash or the player calling a weather.
SHOWN's cases check, for each loss in order, its line (an entry of bank 368) and, in frames from that line's fetch, its
sound and the first change of the HP bar. ORDERS' check the HP of both as they change, up to the first line that says
how the turn ends. Interpreter, 10 to 40 s a case. usage: run.sh view_battle_end.py ROM [CASE ...]
"""
import struct
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(1, str(Path(__file__).resolve().parents[1] / "re"))
import battle_turns as bt  # noqa: E402
from audio_play import playing  # noqa: E402
from battle_doubles import MOVES, PP, SPEED, STATE3  # noqa: E402
from nds import Nds  # noqa: E402

FETCH = 0x0200B1EC   # the routine that reads a message: r1 the entry
SPLASH, AGILITY, SELF_DESTRUCT = 150, 97, 120
SECOND, WHIRLPOOL = "second-hold", 250   # the player knows Whirlpool, then Wrap, and uses Wrap
SKY = {"sand": 201, "hail": 258}   # the moves that call them
EFFECTS, AQUA_RING = 0x80, 0x1000000
SET = {"poison": (bt.STATUS, 8), "toxic": (bt.STATUS, 0x80), "burn": (bt.STATUS, 0x10), "toxic9": (bt.STATUS, 0x880), "curse": (bt.CONDITION, 0x10000000),
       "seed": (EFFECTS, 4), "ring": (EFFECTS, AQUA_RING)}
WIDTH = 256
BOX = {0: (130, 100, 256, 144), 1: (0, 18, 120, 56)}   # left, top, right, bottom on the top screen, by battler
# Entries of bank 368: the command menu, the moves' menu, a level, a member's choice, the loss, the
# trainer beaten.
MENU, PICK, LEVEL_UP, SEND, LOST, BEATEN = 921, 929, 3, 11, 36, 839
MENUS = {0, *range(921, 940)}   # everything the menus read
OVER = 0   # none of them: the battle's memory went
FAST, SLOW, EVEN = 200, 50, 100
MOST = {"press": 6000, "turn": 6000}

# Per case and loss: the battler, its line, its sound, and the sound's and the bar's frames from the line. "slow" makes
# the foe the faster.
POISON = {0: (0, 73, 1979, 156, 248), 1: (1, 74, 1979, 188, 280)}
SHOWN = {
	"own-poison": [POISON[0]], "foe-poison": [POISON[1]], "foe-toxic": [POISON[1]],
	"both-poison": [POISON[0], POISON[1]], "both-poison-slow": [POISON[1], POISON[0]],
	"own-burn": [(0, 95, 2010, 162, 224)], "foe-burn": [(1, 96, 2010, 194, 256)],
	"own-curse": [(0, 424, 1830, -125, 173)], "foe-curse": [(1, 425, 1830, -125, 205)],
	"own-seed": [(0, 296, 2003, -290, -36)], "foe-seed": [(1, 297, 2003, -278, -24)],
	"own-ring": [(0, 1030, 1956, 179, 274)], "foe-ring": [(1, 1031, 1956, 211, 306)],
	"both-sand": [(0, 285, 1790, 183, 222), (1, 286, 1790, 215, 254)],
	"both-rain": [(0, 801, 2044, 162, None)], "both-sun": [(0, 808, 1532, 145, None)],
	"own-hold": [(0, 262, 1919, -132, 132)], "foe-hold": [(1, 263, 1919, -132, 167)],
	SECOND: [(1, 263, 1919, -132, 167)],
	"both-dry": [(0, 808, 1532, 145, None), (0, 1090, 1790, 163, 202), (1, 1091, 1790, 195, 234)],
	"both-roots": [(0, 539, 1908, -237, 205), (1, 540, 1908, -237, 237)],
	"both-hail": [(0, 285, 1790, 163, 202), (1, 286, 1790, 195, 234)],
}


class Order(NamedTuple):
	state: str        # two members and a wild foe (TWO), one and a wild foe (WILD), one and a trainer's (TRAINER)
	hurts: tuple      # what both have, of SET, or the weather
	hp: tuple         # by battler: the player's, the foe's, and in a double battle (STATE3) the second of each
	want: list        # (battler, its new HP), in order
	then: int         # the line that ends the turn
	speeds: tuple = (FAST, SLOW)
	max_hp: int = 0   # both sides', when not their own
	own: tuple = ()   # what the player's has beside
	foe_move: int = SPLASH
	own_move: int = SPLASH   # unless a weather is called
	reserve: bool = False   # the trainer has a second member
	ability: int = 0        # both sides', when not their own
	turns: int = 1


WRAP, INGRAIN, SUNNY_DAY, PERISH_SONG, WISH, DRY_SKIN = 35, 275, 241, 195, 273, 87
FOE_FIRST, ONE, BIG = (SLOW, FAST), (1, 1), (150, 150)
ORDERS = {
	"foe-falls": Order(bt.TWO, ("poison",), ONE, [(1, 0)], OVER, FOE_FIRST),
	"foe-falls-last": Order(bt.WILD, ("poison",), ONE, [(1, 0)], OVER, FOE_FIRST),
	"own-falls": Order(bt.TWO, ("poison",), ONE, [(0, 0), (1, 0)], OVER),
	"own-falls-last": Order(bt.WILD, ("poison",), ONE, [(0, 0)], LOST),
	"own-falls-trainer": Order(bt.TRAINER, ("poison",), ONE, [(0, 0)], LOST),
	# A level comes at once and gives 2 HP, then the player's own poison, then the trainer's next one.
	"foe-falls-reserve": Order(bt.TRAINER, ("poison",), (20, 1), [(1, 0), (0, 22), (0, 20), (1, 19)], MENU, FOE_FIRST,
	                           reserve=True),
	# The fighter, poisoned twice over, falls to it just after the level.
	"both-fall-reserve": Order(bt.TRAINER, ("poison",), (2, 1), [(1, 0), (0, 4), (0, 2), (0, 0)], LOST, FOE_FIRST,
	                           own=("toxic9",), reserve=True),
	"sand-foe-falls-reserve": Order(bt.TRAINER, ("sand",), (20, 1), [(1, 0), (0, 19), (0, 21), (1, 19)], MENU, FOE_FIRST,
	                                reserve=True),
	"sand-own-first-reserve": Order(bt.TRAINER, ("sand",), (20, 1), [(0, 19), (1, 0), (0, 21), (1, 19)], MENU, reserve=True),
	"foe-falls-trainer": Order(bt.TRAINER, ("poison",), (20, 1), [(1, 0), (0, 22)], BEATEN, FOE_FIRST),   # a level's 2 HP
	"seed-foe-falls": Order(bt.TWO, ("seed",), ONE, [(1, 0), (0, 2)], OVER, FOE_FIRST),
	"seed-own-falls": Order(bt.TWO, ("seed",), ONE, [(0, 0), (1, 2)], SEND),
	"sand": Order(bt.TWO, ("sand",), ONE, [(0, 0), (1, 0)], OVER),
	"sand-foe-first": Order(bt.TWO, ("sand",), ONE, [(1, 0), (0, 0)], OVER, FOE_FIRST),
	"sand-last": Order(bt.WILD, ("sand",), ONE, [(0, 0), (1, 0)], LOST),
	"sand-trainer": Order(bt.TRAINER, ("sand",), ONE, [(0, 0), (1, 0)], LOST),
	"sand-trainer-foe-first": Order(bt.TRAINER, ("sand",), ONE, [(1, 0), (0, 0)], LOST, FOE_FIRST),
	"sand-pair": Order(bt.PAIR, ("sand",), ONE, [(0, 0), (1, 0)], BEATEN),
	"sand-then-poison": Order(bt.TWO, ("sand",), (20, 1), [(0, 19), (1, 0)], OVER, own=("poison",)),
	# Both down in the middle of the turn, with nobody left.
	"blast-wild": Order(bt.WILD, (), (20, 1), [(0, 0), (1, 0)], LOST, own_move=SELF_DESTRUCT),
	"blast-trainer": Order(bt.TRAINER, (), (20, 1), [(0, 0), (1, 0)], LOST, own_move=SELF_DESTRUCT),
	"blast-by-foe": Order(bt.WILD, (), (1, 13), [(1, 0), (0, 0)], LOST, FOE_FIRST, foe_move=SELF_DESTRUCT),
	"agility": Order(bt.TWO, ("poison",), BIG, [(1, 125), (0, 125)], MENU, (100, 60), 200, foe_move=AGILITY),
	"whole": Order(bt.TWO, ("poison", "curse"), BIG, [(1, 125), (1, 75), (0, 125), (0, 75)], MENU, FOE_FIRST, 200),
	"ring": Order(bt.TWO, ("ring", "poison"), BIG, [(1, 162), (1, 137), (0, 162), (0, 137)], MENU, FOE_FIRST, 200),
	"seeds": Order(bt.TWO, ("seed", "poison"), BIG, [(1, 125), (0, 175), (1, 100), (0, 150), (1, 125), (0, 125)], MENU,
	               FOE_FIRST, 200),
	# Both use the move at each end's menu again; Wish heals at the second end, Perish Song takes both at the fourth.
	"wish": Order(bt.TWO, (), (20, 20), [(0, 70), (1, 70)], MENU, max_hp=100, own_move=WISH, foe_move=WISH, turns=2),
	"perish": Order(bt.TWO, (), (), [(0, 0), (1, 0)], OVER, own_move=PERISH_SONG, turns=4),
	"double": Order(STATE3, ("poison",), (150,) * 4, [(1, 125), (3, 125), (0, 125), (2, 125)], MENU, (60, 90, 50, 80), 200),
	**{f"tie-{k}": Order(bt.TWO, ("poison",), BIG, [(b, 125), (1 - b, 125)], MENU, (EVEN, EVEN), 200)
	   for k, b in enumerate((1, 1, 0, 0, 1, 1))},
}
# SHOWN's cases that need more than their name says.
HURT = (80, 80)
SETTINGS = {
	"both-rain": Order(bt.TWO, (), (), [], 0, own_move=240),
	"both-sun": Order(bt.TWO, (), (), [], 0, own_move=SUNNY_DAY),
	"own-hold": Order(bt.TWO, (), HURT, [], 0, max_hp=100, foe_move=WRAP),
	"foe-hold": Order(bt.TWO, (), HURT, [], 0, max_hp=100, own_move=WRAP),
	SECOND: Order(bt.TWO, (), HURT, [], 0, max_hp=100, own_move=WRAP),
	"both-dry": Order(bt.TWO, (), HURT, [], 0, max_hp=100, own_move=SUNNY_DAY, ability=DRY_SKIN),
	"both-roots": Order(bt.TWO, (), HURT, [], 0, max_hp=100, own_move=INGRAIN, foe_move=INGRAIN),
}
CASES = {**SHOWN, **ORDERS}
# The tie cases' seeds: in "tie-1" and "tie-3" the side that moved first is hurt second.
SEEDS = {f"tie-{k}": 0x3D4C5B7 * (k + 1) & 0xFFFFFFFF for k in range(6)}


def cut(screen: bytes, area: tuple) -> bytes:
	left, top, right, bottom = area
	return b"".join(screen[(y * WIDTH + left) * 3:(y * WIDTH + right) * 3] for y in range(top, bottom))


def starts(frames: list) -> list:
	"""The first frame of each run of changes no more than 3 frames apart."""
	return [f for k, f in enumerate(frames) if k == 0 or f - frames[k - 1] > 3]


def shown_as_order(label: str) -> Order:
	"""A SHOWN case's setting: every battler 4 HP below its maximum (hp unused), hurt as its name says."""
	if label in SETTINGS:
		return SETTINGS[label]
	what = label.split("-")[1]
	return Order(bt.TWO, (what,), (), [], 0, FOE_FIRST if label.endswith("-slow") else (FAST, SLOW))


def prepare(n: Nds, label: str, c: Order) -> None:
	n.load(bt.STATES / c.state)
	if c.reserve:
		first = n.read(bt.TRAINER_PARTIES[0], bt.ENTRY)
		for a in bt.TRAINER_PARTIES:
			n.write(a + bt.ENTRY, first)
			n.w32(a - 4, 2)
	if label in SEEDS:
		n.w32(bt.BATTLE_RNG, SEEDS[label])
	sides = {"own": (0,), "foe": (1,)}.get(label.split("-")[0], (0, 1)) if label in SHOWN else range(len(c.speeds))
	for b in range(len(c.speeds)):
		at = bt.BATTLERS + bt.BATTLER_SIZE * b
		move = c.foe_move if b % 2 else next((SKY[h] for h in c.hurts if h in SKY), c.own_move)
		n.write(at + MOVES, struct.pack("<4H", *[move] * 4))
		n.write(at + PP, bytes([35] * 4))
		n.write(at + SPEED, bt.u16(c.speeds[b]))
		if c.max_hp:
			n.write(at + bt.MAX_HP, bt.u16(c.max_hp))
		n.write(at + bt.HP, bt.u16(c.hp[b] if c.hp else n.u16(at + bt.MAX_HP) - 4))
		if c.ability:
			n.write(at + bt.ABILITY, bytes([c.ability]))
		words = {}
		for hurt in (*(c.hurts if b in sides else ()), *(c.own if b == 0 else ())):
			if hurt in SET:
				offset, value = SET[hurt]
				words[offset] = words.get(offset, 0) | value | (1 - b if hurt == "seed" else 0)
		for offset, value in words.items():
			n.write(at + offset, struct.pack("<I", value))


# A level (docs/design/battle-view.md, A level): the frames from its line's fetch to its jingle and to its window's first
# look. A press's sound comes 1 to 3 frames after the press: two runs gave 3 and 1, then 2 and 2.
LEVEL, JINGLE, PRESSED, WINDOW = "level", 1155, 1500, (134, 56, 250, 152)
LEVEL_WANT, LEVEL_PRESSES, PRESS_MOST = [87, 265], (400, 640), 3


def run_level(rom: str) -> bool:
	n = Nds(rom, rtc=(2026, 1, 1, 12, 5, 0), jit=False)
	prepare(n, LEVEL, ORDERS["foe-falls-trainer"])
	read = []
	n.hook("exec", FETCH, lambda a, s: read.append((n.frame, n.register("r1"))))
	while not any(e == LEVEL_UP for _, e in read):
		picked = any(e == PICK for _, e in read) and read[-1][1] not in MENUS
		n.hold(*(("a",) if n.frame % 24 < 4 and not picked else ()))
		n.run(1)
		if n.frame > MOST["press"] * 20:
			raise SystemExit(f"{LEVEL}: no level, {read}")
	at, heard, got, old = read[-1][0], {s for s, _ in playing(n)}, [], b""
	while n.frame < at + LEVEL_PRESSES[-1] + 40:
		n.hold(*(("a",) if any(0 <= n.frame - at - p < 3 for p in LEVEL_PRESSES) else ()))
		n.run(1, render=1)
		since, now, seen = n.frame - at, {s for s, _ in playing(n)}, cut(n.screens()[:WIDTH * 192 * 3], WINDOW)
		if JINGLE in now - heard:
			got.append(since)
		if len(got) == 1 and old and seen != old and since > LEVEL_WANT[0] + 20:
			got.append(since)
		if PRESSED in now - heard:
			got.append(since - max(p for p in LEVEL_PRESSES if p <= since))
		heard, old = now, seen
	shown, presses = got[:len(LEVEL_WANT)], got[len(LEVEL_WANT):]
	ok = shown == LEVEL_WANT and len(presses) == len(LEVEL_PRESSES) and all(1 <= p <= PRESS_MOST for p in presses)
	print(f"== {LEVEL} {'ok' if ok else 'DIFFERS'}: {got}", flush=True)
	n.close()
	return ok


def run(rom: str, label: str) -> bool:
	if label == LEVEL:
		return run_level(rom)
	c = ORDERS.get(label) or shown_as_order(label)
	n = Nds(rom, rtc=(2026, 1, 1, 12, 5, 0), jit=False)
	prepare(n, label, c)
	if label == SECOND:
		n.write(bt.BATTLERS + MOVES, struct.pack("<4H", WHIRLPOOL, WRAP, SPLASH, SPLASH))
	hp = lambda b: n.u16(bt.BATTLERS + bt.BATTLER_SIZE * b + bt.HP)  # noqa: E731
	read = []
	n.hook("exec", FETCH, lambda a, s: read.append((n.frame, n.register("r1"))))
	k = 0
	count = len(c.speeds)
	opened = [hp(b) for b in range(count)]
	# Until the first move's own line; a double battle, whose menus read more, until the first loss.
	while (not any(e == PICK for _, e in read) or read[-1][1] in (MENU, PICK, 0)) if count == 2 else hp(1) == opened[1]:
		asked = next((f for f, e in read if e == PICK), None) if label == SECOND else None
		if asked is None:
			n.hold(*(("a",) if k % 24 < 4 else ()))
		else:   # to the second move, then use it
			since = n.frame - asked
			n.hold(*(("right",) if 60 <= since < 64 else ("a",) if since >= 120 and since % 40 < 4 else ()))
		n.run(1)
		k += 1
		if k > MOST["press"]:
			raise SystemExit(f"{label}: no move, {read}")
	n.hold()
	begun, base, look = n.frame, len(read) - (count == 2), label in SHOWN
	last, picture, heard = opened, None, {s for s, _ in playing(n)}
	hurt, sounds, moved = [], [], {0: [], 1: []}
	ends = {MENU} if look else {MENU, SEND, LOST, BEATEN}
	left, over = c.turns, None
	while n.frame < begun + MOST["turn"] * c.turns and over is None:
		menus = [i for i, (_, e) in enumerate(read) if i >= base and e == MENU]
		if left > 1 and menus:   # the same moves again, until a line that is no menu's
			said = [i for i in range(menus[0], len(read)) if read[i][1] not in MENUS]
			n.hold(*(("a",) if n.frame % 24 < 4 and not said else ()))
			if said:
				left, base = left - 1, said[0]
		if any(e == LEVEL_UP for _, e in read[base:]):   # the level's windows wait for a key
			n.hold(*(("a",) if n.frame % 24 < 4 else ()))
		n.run(1, render=1 if look else 0)
		over = next((e for _, e in read[base:] if e in ends and (e != MENU or left == 1)), None)
		for b in range(count):
			now = hp(b)
			if now > max(c.max_hp, 999):   # the battle's memory is another's
				over = OVER
				break
			if now != last[b]:
				hurt.append((b, now))
				last[b] = now
		if look:
			boxes = [cut(n.screens()[:WIDTH * 192 * 3], BOX[b]) for b in (0, 1)]
			for b in (0, 1):
				if picture and boxes[b] != picture[b]:
					moved[b].append(n.frame)
			picture = boxes
			now = {s for s, _ in playing(n)}
			sounds += [(n.frame, s) for s in now - heard]
			heard = now
	if look:
		want = SHOWN[label]
		entries = {e for losses in SHOWN.values() for _, e, *_ in losses}
		lines = [(f, e) for f, e in read[base:] if e in entries]
		near = lambda frames, f, at: min((g - f for g in frames), key=lambda d: abs(d - at), default=None)  # noqa: E731
		got = [(b, e, number, near([g for g, s in sounds if s == number], f, at), near(starts(moved[b]), f, bar) if bar is not None else None)
		       for (f, e), (b, _, number, at, bar) in zip(lines, want)]
		ok = len(lines) == len(want) and got == want
	else:
		got, ok = (hurt, over), hurt == c.want and over == c.then
	print(f"== {label} {'ok' if ok else 'DIFFERS'}: {got}", flush=True)
	n.close()
	return ok


def main() -> int:
	rom, names = sys.argv[1], sys.argv[2:]
	if len(names) == 1:
		return 0 if run(rom, names[0]) else 1
	bad = [name for name in names or (*CASES, LEVEL)   # one emulator a process
	       if subprocess.run([sys.executable, __file__, rom, name], check=False).returncode != 0]
	print("view_battle_end:", f"differ: {bad}" if bad else "all ok")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
