#!/usr/bin/env python3
"""The sounds of the scripts' menus (docs/design/play-audio.md, Menus), from the house state of script_commands.py: the
test-bed script after its 73 is rewritten to a menu, and an exec hook on the sequence start (0x02005748) logs each
sequence with its frame from the menu's command. Keys are held 2 frames each at the frames given, counted from it.

- yes/no: `62 0x8004`;
- menu: `64`, three `66` options and `67`; columns: the same with `72 2`;
- list: `68`, three `70` options and `71`; long: a list of ten; kept: a menu that B does not cancel.
Prints each case's log and one line a claim; exits 1 if one fails. Interpreter, about 30 s.
usage: run.sh tools/harness/audio_menus.py ROM"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SEQUENCE = 0x02005748
MOVE = 1500
UNREACHED = 400


def menu(first: int, option: bytes, shown: bytes, count=3, cancel=1) -> bytes:
	head = struct.pack("<HBBBBH", first, 1, 1, 0, cancel, 0x8004)
	return head + b"".join(option + struct.pack("<H", k) if first == 68 else option + struct.pack("<B", k)
						   for k in range(count)) + shown


YES_NO = (62, words(62, 0x8004))
PLAIN = (67, menu(64, struct.pack("<HB", 66, 0), words(67)))
KEPT = (67, menu(64, struct.pack("<HB", 66, 0), words(67), cancel=0))
COLUMNS = (72, menu(64, struct.pack("<HB", 66, 0), struct.pack("<HB", 72, 2), 6))
LIST = (71, menu(68, struct.pack("<HHH", 70, 0, 0xFF), words(71)))
LONG = (71, menu(68, struct.pack("<HHH", 70, 0, 0xFF), words(71), 10))


def heard(nds: Nds, case: tuple[int, bytes], presses: list[tuple[int, str]], frames=90) -> list[tuple[int, int]]:
	"""(frame from the menu's command, sequence) of each sequence started from its frame on."""
	command, patch = case
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	log, opened = [], []
	hooks = {sc.handler(nds, 73): lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(2)),
			 sc.handler(nds, command): lambda a, n: opened.append(nds.frame),
			 SEQUENCE: lambda a, n: opened and log.append((nds.frame - opened[0], nds.register("r0")))}
	for at, call in hooks.items():
		nds.hook("exec", at, call)
	nds.hold("a")
	for f in range(UNREACHED):
		if f == 4:
			nds.hold()
		if opened:
			break
		nds.run(1)
	start = opened[0] if opened else nds.frame
	while nds.frame < start + frames:
		held = [k for at, k in presses if at <= nds.frame - start < at + 2]
		nds.hold(*held)
		nds.run(1)
	nds.hold()
	for at in hooks:
		nds.hook("exec", at, None)
	return log


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	failed = False
	one, two = [MOVE], [MOVE, MOVE]
	# name: (menu, the keys, the sequences each key starts, 1 or 2 frames after it)
	cases = {
		"yes/no: a move and A play it once": (YES_NO, [(20, "down"), (32, "up"), (44, "a")], [one, one, one]),
		"yes/no: a key that moves nothing plays none": (YES_NO, [(20, "up"), (32, "down"), (44, "down")], [[], one, []]),
		"yes/no: B plays it once": (YES_NO, [(20, "b")], [one]),
		"menu: a move plays it once, A twice": (PLAIN, [(20, "down"), (32, "up"), (44, "a")], [one, one, two]),
		"menu: up at the top plays none": (PLAIN, [(20, "up")], [[]]),
		"menu: B plays it twice": (PLAIN, [(20, "b")], [two]),
		"menu: B that does not cancel plays it once": (KEPT, [(20, "b")], [one]),
		"columns: a move plays it once, A twice": (COLUMNS, [(30, "right"), (42, "left"), (54, "a")], [one, one, two]),
		"columns: right past the last plays none": (COLUMNS, [(30, "right"), (42, "right")], [one, []]),
		"columns: left at the first plays none": (COLUMNS, [(30, "left")], [[]]),
		"list: a move plays it once, A twice": (LIST, [(20, "down"), (32, "up"), (44, "a")], [one, one, two]),
		"list: up at the top plays none": (LIST, [(20, "up")], [[]]),
		"list: B plays it twice": (LIST, [(20, "b")], [two]),
		"long list: right and left play it once": (LONG, [(20, "right"), (40, "left")], [one, one]),
	}
	for name, (case, presses, wanted) in cases.items():
		log = heard(nds, case, presses)
		want = [(at + gap, s) for (at, _), started in zip(presses, wanted) for s in started for gap in (1, 2)]
		ok = [s for _, s in log] == [s for started in wanted for s in started] and all(e in want for e in log)
		failed = failed or not ok
		print("ok  " if ok else "FAIL", f"{name}: {log}", flush=True)
	nds.close()
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
