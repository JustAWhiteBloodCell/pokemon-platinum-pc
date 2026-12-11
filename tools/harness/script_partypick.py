"""Command 401, the party screen's pick without 677's check (script-commands/400-499.md, Commands 401 and 403), from
the house
state as script_trade.py: the test-bed script after 73 is rewritten to `150 387 17 0 0x800C`, sometimes an egg
(`151 175 11`), then `401; 403 0x4001`. Checked, each from a fresh load, with the frames 401, 403 and the press start:
- B on the party screen: 0x4001 is 0xFF;
- A: 0x4001 is 0, the member under the cursor;
- with an egg in slot 1, Right then A: 0x4001 is 1 (the egg is picked, no refusal);
- 403 starts 22 frames after the last press, where it starts 23 after 677 (script_trade.py).
Each case runs in its own process. About 1 minute. usage: run.sh script_partypick.py ROM [case]
"""
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

GIVE, EGG = sc.words(150, 387, 17, 0, 0x800C), sc.words(151, 175, 11)
PICK, UNSET = 0x4001, 0x1234
FIRST_PRESS, PRESS_EVERY = 60, 40  # frames after 401 starts
AFTER_PRESS = 22  # frames from the last press to 403; 23 after 677 (Commands 550-554)


def run(rom: str, script: bytes, presses: list[str], frames: int) -> tuple[dict, list, int]:
	nds = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	nds.write(sc.variable(PICK), sc.words(UNSET))
	seen, frame = {}, [0]

	def on73(addr, size):
		nds.write(nds.u32(nds.register("r0") + 8) + 2, script + sc.words(401, 403, PICK, 2))

	hooks = {sc.handler(nds, 73): on73}
	for command in (401, 403):
		hooks[sc.handler(nds, command)] = lambda a, s, c=command: seen.setdefault(c, frame[0])
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	pressed = []
	for f in range(frames):
		frame[0] = f
		if f == 4:
			nds.hold()
		since = f - seen[401] if 401 in seen and 403 not in seen else -1
		if since >= FIRST_PRESS and (since - FIRST_PRESS) % PRESS_EVERY == 0 and len(pressed) < len(presses):
			nds.hold(presses[len(pressed)])
			pressed.append(f)
		elif pressed and f == pressed[-1] + 2:
			nds.hold()
		nds.run(1)
	for a in hooks:
		nds.hook("exec", a, None)
	out = seen, pressed, nds.u16(sc.variable(PICK))
	nds.close()
	return out


def check(name: str, ok: bool, got) -> bool:
	print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)
	return ok


def timed(seen: dict, pressed: list) -> bool:
	return bool(pressed) and seen.get(403) == pressed[-1] + AFTER_PRESS


def case(rom: str, which: int) -> bool:
	if which == 0:
		seen, pressed, slot = run(rom, GIVE, ["b"], 400)
		return check("B leaves: 403 gives 0xFF", slot == 0xFF and timed(seen, pressed), (seen, pressed, slot))
	if which == 1:
		seen, pressed, slot = run(rom, GIVE, ["a"], 400)
		return check("A picks the first member", slot == 0 and timed(seen, pressed), (seen, pressed, slot))
	seen, pressed, slot = run(rom, GIVE + EGG, ["right", "a"], 450)
	return check("Right then A picks the egg", slot == 1 and timed(seen, pressed), (seen, pressed, slot))


CASES = 3


def main() -> int:
	if len(sys.argv) == 3:
		return 0 if case(sys.argv[1], int(sys.argv[2])) else 1
	failed = 0
	for which in range(CASES):
		failed += subprocess.run([sys.executable, "-I", __file__, sys.argv[1], str(which)]).returncode != 0
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
