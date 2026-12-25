"""The picture's shake on a step where poison hurts (docs/re/field-movement.md, Poison), from field_poison.py's start: one
member with poison and 20 HP, the player walks left and right in the house. Each write to the main screen's layer 0
scroll (0x04000010) is taken with its screen line from r0, as the store runs; a store in the pause after a line counts from
the next line. Prints each frame's bands from the step that hurts. Checked: the bands are BAND lines high, the first has
the negative value and they change by turns, by SHIFTS, a frame each, from 4 frames after the HP falls. Rendered
pictures showed the same shifts, 2026-12-25.
About 1 min. usage: run.sh poison_shake.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import box_deposit as bd  # noqa: E402
import field_poison as fp  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

SCROLL, LINE = 0x04000010, 0x04000006
BAND, SHIFTS = 10, [1, 0, 2, 0, 3, 0, 2, 0, 1]


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=bd.ROOT / ".harness/battery/field_timing")
	bd.start(nds, [387], [])
	fp.set_member(nds, 0, fp.POISON, 20)
	seen: list[tuple[int, int, int]] = []
	frame = [0]

	def wrote(addr: int, size: int) -> None:
		seen.append((frame[0], nds.u16(LINE), (nds.register("r0") + 256 & 511) - 256))

	nds.hook("write", SCROLL, wrote)
	hurt, hp = None, 20
	for f in range(900):
		nds.hold("left" if (f // fp.TURN_FRAMES) % 2 == 0 else "right")
		frame[0] = f
		nds.run(1)
		now = fp.member(nds, 0)[1]
		if now < hp and hurt is None:
			hurt = f
		if hurt is not None and f > hurt + 20:
			break
	nds.hold()
	shifts = []
	for f in range(hurt, hurt + 16):
		lines = {(line + 1) % 263: value for g, line, value in seen if g == f and line < 191}
		if not lines:
			continue
		amount = max(abs(v) for v in lines.values())
		by_turns = all(v == (-amount if line // BAND % 2 == 0 else amount) for line, v in lines.items())
		shifts.append((f - hurt, amount, by_turns, len(lines)))
		print(f"\nframe {f - hurt}: {amount} pixels, by turns {by_turns}, {len(lines)} lines", flush=True)
	first = next((f for f, amount, _, _ in shifts if amount), 0)
	moved = [amount for f, amount, _, _ in shifts if f >= first][:len(SHIFTS)]
	still = not any(amount for f, amount, _, _ in shifts if f >= first + len(SHIFTS))
	ok = first == 4 and moved == SHIFTS and still and all(s[2] for s in shifts)
	print(f"\n{'ok  ' if ok else 'FAIL'} bands of {BAND} lines by {moved}, from frame {first}", flush=True)
	nds.close()
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main())
