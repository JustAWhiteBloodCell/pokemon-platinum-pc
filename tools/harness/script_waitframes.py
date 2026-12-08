#!/usr/bin/env python3
"""The frames around the waits of commands 20/21 and 94/95 (docs/open-items.md, O37 and O40), as
script_talkframes.py does for 96. From the house state of script_commands.py, the player talks to the rival's
mother; after her script's 73 a patch is written:

- call: 20 1, then 76 25. The called context is sent to 76 54, 49 (a press), 21, 2; A is pressed at frame PRESS.
- move: 94 0 with a one-entry list (action 12, a walk), 95, then 76 25; given a count, a 3 of that count first, so
  the 94 runs in a later pass.

Every command handler of the table is hooked; prints, by frame, each command's number with the context it runs in
(its address's low bits), the pad reads (one a pass), and at the end of each frame the environment's bytes +0x06
(running movements) and +0x07 (a call waiting). Prints numbers only. Interpreter; about 1 min a case.

	run.sh script_waitframes.py ROM call [press] | move [count]"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

COMMANDS = 850  # past the table's last command
CODE = range(0x02000000, 0x02400000)
PAD_READ = 0x02017B9C  # the pass's first call (explainer, talk-timing-O34: likely)
ENV = sc.ENVIRONMENT


def patch_call(n: Nds, contexts: list[int]):
	def on73(addr, size):
		context = n.register("r0")
		if not contexts:
			at = n.u32(context + 8)
			contexts.append(at)
			n.write(at + 2, sc.words(20, 1, 76, 25, 0, 2))
			n.write(at + 18, sc.words(1500, 76, 54, 0, 49, 21, 2))
		else:
			n.w32(context + 8, contexts[0] + 18)
	return on73


def patch_move(n: Nds, count: int):
	def on73(addr, size):
		at = n.u32(n.register("r0") + 8)
		# A count wait first (3 count 0x8004), so the 94 runs in a later pass; none with a count of 0.
		delay = sc.words(3, count, 0x8004) if count else b""
		# 94 ends 10 bytes on; then 95 (2), 76 25 0 (6) and 2 (2): the list is 10 bytes after the 94's end.
		n.write(at + 2, delay + struct.pack("<HHi", 94, 0, 10) + sc.words(95, 76, 25, 0, 2)
		        + struct.pack("<HHHH", 12, 1, 0xFE, 0))
	return on73


def main() -> int:
	case = sys.argv[2]
	press = int(sys.argv[3]) if len(sys.argv) > 3 else 30
	frames = press + 20 if case == "call" else 50
	n = Nds(sys.argv[1], jit=False)
	n.load(str(sc.HOUSE))
	sc.keys(n, sc.TO_HER)
	first: dict[int, int] = {}
	for k in range(COMMANDS):
		if (a := sc.handler(n, k)) in CODE:
			first.setdefault(a, k)
	frame, log, contexts = [0], [], []
	on73 = patch_call(n, contexts) if case == "call" else patch_move(n, press if len(sys.argv) > 3 else 0)
	cmd73 = sc.handler(n, 73)

	def on_command(addr, _):
		if addr == cmd73:
			on73(addr, _)
		log.append((frame[0], f"{first[addr]} ctx {n.register('r0') & 0xFFFF:#x}"))

	for a in first:
		n.hook("exec", a, on_command)
	n.hook("exec", sc.CRY, lambda a, _: log.append((frame[0], f"cry {n.register('r0')}")))
	n.hook("exec", PAD_READ, lambda a, _: log.append((frame[0], "pass")))
	n.hold("a")
	for f in range(frames):
		frame[0] = f
		if f == 4 or f == press + 4:
			n.hold()
		if case == "call" and f == press:
			n.hold("a")
		n.run(1)
		log.append((f, f"env06 {n.u8(ENV + 6)} env07 {n.u8(ENV + 7)}"))
	for f, what in log:
		print(f, what, flush=True)
	n.close()
	return 0


if __name__ == "__main__":
	sys.exit(main())
