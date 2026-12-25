"""A move that a level brings to a Pokémon that knows four, in battle (docs/re/battle.md, A fifth move). From
two-wild-interp.dst, evolution_battle.py's bed: member 0 is a Turtwig one point short of level 9, which brings Absorb,
with four moves, and the wild one has 1 HP. A is pressed again and again, but in the questions the case's keys. Printed:
the entries of bank 368 read, from the experience's line on; the member's moves, PP and PP Ups and the battler's moves as
1192 or 1188 is read, and before; the entry after the battle. Checked: the entry's moves, and the order of the entries.
Interpreter, a process a case, about 20 s. With SHOTS=N a picture of both screens every N frames of the questions goes
to the folder OUT.
usage: run.sh battle_fifth_move.py ROM [CASE ...]
"""
import os
import struct
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(1, str(Path(__file__).resolve().parents[1] / "re"))
import battle_turns as bt  # noqa: E402
import evolution_battle as eb  # noqa: E402
from battle_doubles import MOVES, PP  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Rom  # noqa: E402

FETCH = 0x0200B1EC     # a message's reading: bank data, entry
TURTWIG, LEVEL, ABSORB = 387, 9, 71
KNOWN = (33, 110, 45, 98)
CUT = 15
GAINED, GREW = 1, 3
WANTS, FOUR, ASK, YES, NO, WHICH, STOP, SURE, GIVE_UP, KEEP_ON, NOT_LEARNT, POOF, FORGOT, AND, LEARNT = range(1178, 1193)
ENTRIES = {GAINED, GREW, 4, *range(1178, 1203)}
PPUPS_AT = 0x0C        # in the entry's section B, after the moves and their PP
PULSE, DOWN = 24, 6    # a key is down DOWN frames of PULSE
SETTLE = 40            # frames after an entry is read before the case's keys start
LIST_SETTLE = 240      # the same after 1183, until the list is up
FRAMES = 4000


class Case(NamedTuple):
	keys: dict                   # by the entry last read: the keys pressed one a pulse, then A again and again
	moves: tuple                 # the entry's after the battle
	order: list                  # the entries read after the level's line, a button's left out
	known: tuple = KNOWN
	ups: int = 0                 # PP Ups of every slot


LEARNS = [WANTS, FOUR, ASK, WHICH, POOF, FORGOT, AND, LEARNT]
LEAVES = [STOP, SURE]
CASES = {
	"first": Case({}, (ABSORB, 110, 45, 98), LEARNS, ups=3),
	"third": Case({WHICH: ("down", "down")}, (33, 110, ABSORB, 98), LEARNS, ups=3),   # the first press shows the cursor
	"new": Case({WHICH: ("down", "down", "down")}, KNOWN, [WANTS, FOUR, ASK, WHICH, *LEAVES, NOT_LEARNT]),
	"hm": Case({}, (CUT, *KNOWN[1:]), [WANTS, FOUR, ASK, WHICH], known=(CUT, *KNOWN[1:])),   # A on Cut to the last frame
	"give-up": Case({NO: ("b",)}, KNOWN, [WANTS, FOUR, ASK, *LEAVES, NOT_LEARNT]),
	"round": Case({NO: ("b", "b"), KEEP_ON: ("b",)}, KNOWN, [WANTS, FOUR, ASK, *LEAVES, WANTS, FOUR, ASK, *LEAVES, NOT_LEARNT]),
	"cancel": Case({WHICH: ("down", "b")}, KNOWN, [WANTS, FOUR, ASK, WHICH, *LEAVES, NOT_LEARNT]),
}


def entry(n: Nds) -> str:
	b = eb.decoded(n, eb.PARTY)[2]["B"]
	return f"{struct.unpack_from('<4H', b)} pp {tuple(b[8:12])} ups {tuple(b[PPUPS_AT:PPUPS_AT + 4])}"


def copies(n: Nds) -> str:
	b = bt.BATTLERS
	out = [f"battler {struct.unpack('<4H', n.read(b + MOVES, 8))} pp {tuple(n.read(b + PP, 4))}"]
	for at in bt.party_copies(n):
		if n.u32(at - 4) <= 6:
			s = eb.decoded(n, at)[2]["B"]
			out.append(f"{at:#x} {struct.unpack_from('<4H', s)} pp {tuple(s[8:12])} ups {tuple(s[PPUPS_AT:PPUPS_AT + 4])}")
	return "; ".join(out)


def run(path: str, label: str) -> bool:
	c, rom = CASES[label], Rom(Path(path).read_bytes())
	n = Nds(path, rtc=(2026, 1, 1, 12, 5, 0), jit=False)
	n.load(bt.STATES / bt.TWO)
	bed = eb.Case(TURTWIG, LEVEL, TURTWIG, moves=c.known)
	hp = (n.u16(bt.BATTLERS + bt.HP), n.u16(bt.BATTLERS + bt.MAX_HP))
	for at in bt.party_copies(n):
		if n.u32(at - 4) <= 6:
			eb.member(n, at, bed, rom, TURTWIG, hp)
			pid, flags, s, v = eb.decoded(n, at)
			s["B"][PPUPS_AT:PPUPS_AT + 4] = bytes([c.ups] * 4)
			eb.encode(n, at, pid, flags, s, v)
	n.write(bt.BATTLERS, bt.u16(TURTWIG))
	n.write(bt.BATTLERS + bt.LEVEL, bytes([LEVEL - 1]))
	n.write(bt.BATTLERS + MOVES, struct.pack("<4H", *c.known))
	n.write(bt.BATTLERS + PP, bytes([35] * 4))
	n.write(bt.BATTLERS + bt.BATTLER_SIZE + bt.HP, bt.u16(1))
	frame, read, draws = [0], [], []

	def fetched(_a, _s):
		e = n.register("r1")
		if e in ENTRIES and (read or e == GAINED):
			read.append((frame[0], e))
	n.hook("exec", FETCH, fetched)
	n.hook("write", eb.FIELD_RNG, lambda a, _s: draws.append(n.register("r14")), size=4)
	used, shown = {}, 0
	for f in range(FRAMES):
		frame[0] = f
		at, last = read[-1] if read else (0, 0)
		since = f - at - (LIST_SETTLE if last == WHICH else SETTLE)
		wants = c.keys.get(last, ())
		turn = used.setdefault(last, 0)
		key = "a"
		if last >= WANTS and since < 0:
			key = None
		elif turn < len(wants):
			key = wants[turn]
			if since % PULSE == DOWN:
				used[last] = turn + 1
		phase = since % PULSE if last >= WANTS else f % PULSE
		n.hold(*((key,) if key and phase < DOWN else ()))
		n.run(1)
		for t, e in read[shown:]:
			if e >= WANTS:
				print(f"   {t} entry {e}: {copies(n)}")
		shown = len(read)
		if last >= WANTS and os.environ.get("SHOTS") and f % int(os.environ["SHOTS"]) == 0:
			n.run(1, render=1)
			for screen in ("top", "bottom"):
				n.screenshot(Path(os.environ.get("OUT", ".")) / f"{label}-{f:05d}-{screen}.png", screen)
		if read and eb.BACK_LR in draws[-8:]:
			break
	n.hold()
	n.run(120)
	order = [e for _, e in read if e >= WANTS and e not in (YES, NO, GIVE_UP, KEEP_ON)]
	moves = struct.unpack_from("<4H", eb.decoded(n, eb.PARTY)[2]["B"])
	ok = moves == c.moves and order == c.order
	print(f"== {label} {'ok' if ok else 'DIFFERS'} after {frame[0]} frames: {entry(n)}; read {read}", flush=True)
	n.close()
	return ok


def main() -> int:
	rom, names = sys.argv[1], sys.argv[2:]
	if len(names) == 1:
		return 0 if run(rom, names[0]) else 1
	bad = [name for name in names or CASES   # one emulator a process
	       if subprocess.run([sys.executable, __file__, rom, name], check=False).returncode != 0]
	print("battle_fifth_move:", f"differ: {bad}" if bad else "all ok")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
