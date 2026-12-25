"""What ends a message whose text ends at a wait (0x25BC, docs/re/talking.md, The message's keys): the frame of the
script's next command, for one way of pressing a key a run.
    tools/harness/run.sh tools/harness/field_last_wait.py ROM
Counts first, from the ROM's scripts, the messages shown (44) that end so, and those of them that a wait for a key (48,
49, 50) comes right after. Then field_match.py's walk to the friend's door in Twinleaf Town, whose first message is
one, kept as a state; frames are the walk's. The friend's command after it is 3 at the script's place 0x84. About 1 min.
"""
import collections
import struct
import sys
from pathlib import Path

ROOT_TOOLS = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(Path(__file__).resolve().parent), str(ROOT_TOOLS / "re")]
import check_game_scripts as g  # noqa: E402
import field_match as fm  # noqa: E402
import make_states as ms  # noqa: E402
from check_text import PAGE_WAIT, SCROLL_WAIT, read_bank  # noqa: E402
from nds import DEFAULT_RTC, ROOT  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

READ, PLAY = 0x0203E838, 0x02005748     # a script's 2-byte operand or command; a sound asked for
BEFORE, MESSAGE, END = 5262, 5271, 5420  # the state's frame, the message's, the last run
WAIT_KEY, SHOW, PAGE_SOUND = (48, 49, 50), 44, 1500
NEXT = 3                                 # the command after the message
# Way: (key, first frame held, frame let go). With no key the last letter prints at 5291 and the arrow shows at 5295;
# with one at 5278, at 5283 and 5287.
EARLY = ("a", 5278, 5282)
RUNS = {
	"no key": (), "A held from 5264": (("a", 5264, END),), "B held from 5272": (("b", 5272, END),),
	"A held from 5280, let go at 5320, again at 5340": (("a", 5280, 5320), ("a", 5340, 5344)),
	"X at 5320": (("x", 5320, 5324),), "down at 5320": (("down", 5320, 5324),),
	**{f"{key} at {f}": ((key, f, f + 4),) for key in "ab" for f in (*range(5290, 5306), 5320)},
	"A at 5320 for a frame": (("a", 5320, 5321),),
	**{f"A at 5278, {key} at {f}": (EARLY, (key, f, f + 4)) for key in "ab" for f in (5284, 5286, 5288, 5320)},
}


def count(path: str) -> None:
	rom = Rom(Path(path).read_bytes())
	ids = {p: i for i, p in rom.names.items()}
	lengths, modes, ranges = g.source_tables()
	h = rom.header
	arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
	banks = collections.defaultdict(set)
	for z in range(g.ZONES):
		at = g.ZONE_TABLE - h.arm9[2] + g.ZONE_SIZE * z
		banks[struct.unpack_from("<H", arm9, at + 4)[0]].add(struct.unpack_from("<H", arm9, at + 8)[0])
	for _, f, b in ranges:
		banks[f].add(b)
	texts, scripts = Narc(rom.file(ids["msgdata/pl_msg.narc"])), Narc(rom.file(ids[g.SCRIPTS]))
	ends = {b: [len(w) > 1 and w[-2] in (PAGE_WAIT, SCROLL_WAIT) for w in read_bank(texts.member(b))[1]]
	        for b in set().union(*banks.values())}
	shown = collections.Counter()
	for i in range(scripts.count):
		try:
			s = g.Script(scripts.member(i), lengths, modes)
			s.account()
		except ValueError:
			continue
		order = sorted(s.commands)
		for j, o in enumerate(order[:-1]):
			if s.commands[o][0] != SHOW or len(banks[i]) != 1:
				continue
			bank = ends[next(iter(banks[i]))]
			waits = s.m[o + 2] < len(bank) and bank[s.m[o + 2]]
			shown[waits, s.commands[order[j + 1]][0] in WAIT_KEY] += 1
	print(f"44 with a message that ends at a wait: {shown[True, True] + shown[True, False]}, "
	      f"a wait for a key right after {shown[True, True]}")
	print(f"44 with another message: {shown[False, True] + shown[False, False]}, a wait for a key right after {shown[False, True]}")


def main() -> int:
	count(sys.argv[1])
	n = fm.Logged(sys.argv[1], jit=False, rtc=DEFAULT_RTC, battery=str(ROOT / ".harness/battery/field_match"))
	n.load(ms.STATES / "newgame-jit.dst")
	kept = ROOT / ".harness/scratch/ec/last_wait.dst"
	with open("/dev/null", "w") as nowhere:
		n.start, n.stop, n.out = n.frame, BEFORE, nowhere
		try:
			ms.battle(fm.Steps(n))
		except fm.Enough:
			pass
		n.out = None
	start = n.start
	late = n.now() - BEFORE
	n.save(kept)
	commands, sounds = [], []

	def read(_a: int, _s: int) -> None:
		commands.append((n.now(), n.u16(n.u32(n.register("r0") + 8))))
	n.hook("exec", READ, read, 2)
	n.hook("exec", PLAY, lambda _a, _s: sounds.append((n.now(), n.register("r0"))), 2)
	for name, presses in RUNS.items():
		n.load(kept)
		n.start = start
		commands.clear()
		sounds.clear()
		for f in range(BEFORE + late, END):
			fm.Nds.hold(n, *(k for k, a, b in presses if a <= f < b))
			fm.Nds.run(n, 1)
		after = [f for f, v in commands if f > MESSAGE and v == NEXT]
		print(f"{name}: the next command at {after[0] if after else 'none'}; "
		      f"page sound at {[f for f, v in sounds if v == PAGE_SOUND]}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
