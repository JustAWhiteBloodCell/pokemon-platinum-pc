#!/usr/bin/env python3
"""The frames from a talk's press to its message (docs/open-items.md, O34): from the house state of
script_commands.py, the player walks to the tile below the rival's mother and holds A over frames 1-4. Every
command handler of the table and the text routine are hooked; prints, for frames 1-15, each command's number (or
"text") with the frame it starts in, and at the end of each frame the wait byte of command 96 and the player's and
her flag words. Prints numbers only. Interpreter; about 2 min.

	run.sh script_talkframes.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

COMMANDS = 850  # past the table's last command
FRAMES = 15
PRESS = 4  # A is held over frames 1 to PRESS
CODE = range(0x02000000, 0x02400000)
WAIT_BYTE = 0x021C07E0  # command 96's bits of who is still moving (open-items.md, O34)


def main() -> int:
	n = Nds(sys.argv[1], jit=False)
	n.load(str(sc.HOUSE))
	sc.keys(n, sc.TO_HER)
	first: dict[int, int] = {}
	for k in range(COMMANDS):
		if (a := sc.handler(n, k)) in CODE:
			first.setdefault(a, k)  # commands that share a handler are named by the lowest
	frame, log = [0], []
	for a in first:
		n.hook("exec", a, lambda addr, _: log.append((frame[0], first[addr])))
	n.hook("exec", sc.TEXT, lambda addr, _: log.append((frame[0], "text")))
	for f in range(1, FRAMES + 1):
		frame[0] = f
		n.hold("a") if f <= PRESS else n.hold()
		n.run(1)
		log.append((f, f"wait {n.u8(WAIT_BYTE)} {n.u32(sc.PLAYER_RECORD):#x} {n.u32(sc.HER_RECORD):#x}"))
	for f, what in log:
		print(f, what, flush=True)
	n.close()
	return 0


if __name__ == "__main__":
	sys.exit(main())
