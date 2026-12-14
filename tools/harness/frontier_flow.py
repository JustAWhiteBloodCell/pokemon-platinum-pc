"""The Frontier engine's first commands (docs/re/frontier-scripts.md, The engine), from the house state of
script_commands.py. As the test-bed script's 73 starts, the script after it is rewritten to 504 (close the map),
708 3 (the Battle Factory's scene, file 1) and 2. The field variables that file 1 reads first (0x40B8, 0x40B9 and
0x4003) and the profile's gender byte are set at the same moment. From then on every command the Frontier engine
runs is logged by an exec hook on its handler in overlay 104's table, until command 34 (a list of the scene's
objects, which the engine does not play yet) or 400 frames. At the first 32, after 64, the script's variable 0x8007
is read from its context (the handler's first argument, its own variables at +8): 0 for a male player, 0x61 for a
female one.

Each case predicts the order of commands from the engine's rules: 62 reads each variable; 0x40B8 at 2 or 3 jumps
past the first lists (11 1 after 32 against 2, then 3), and anything else does not; 74 runs only on the jump.
About 30 s. usage: run.sh frontier_flow.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

CLOSE_MAP, FRONTIER, END = 504, 708, 2
FACTORY_SCENE = 3
OVERLAY, COMMAND_TABLE, COMMANDS = 104, 0x0223F674, 204
LIST, COMPARE = 34, 32
LOCALS, PLAYER_OBJECT = 8, 0x8007
LEVEL, MODE, STREAK = 0x40B8, 0x40B9, 0x4003

# The commands file 1 runs from entry 0 up to its first list, by the value of 0x40B8 (frontier-scripts.md).
JUMPS = [62, 62, 62, 64, 32, 11, 74, 6, 34]
FALLS = [62, 62, 62, 64, 32, 11, 32, 11, 6, 34]
CASES = [
	("0x40B8 = 2", {LEVEL: 2}, 0, JUMPS, 0),
	("0x40B8 = 3", {LEVEL: 3}, 0, [62, 62, 62, 64, 32, 11, 32, 11, 74, 6, 34], 0),
	("0x40B8 = 0", {LEVEL: 0}, 0, FALLS, 0),
	("0x40B8 = 5, female", {LEVEL: 5}, 1, FALLS, 0x61),
]


def handlers(rom: bytes) -> dict:
	"""Each command's handler address in overlay 104, read from the ROM's copy of the overlay."""
	ovt, = struct.unpack_from("<I", rom, 0x50)
	entry = struct.unpack_from("<8I", rom, ovt + 32 * OVERLAY)
	fat, = struct.unpack_from("<I", rom, 0x48)
	start, end = struct.unpack_from("<II", rom, fat + 8 * entry[6])
	code, base = rom[start:end], entry[1]
	table = [struct.unpack_from("<I", code, COMMAND_TABLE - base + 4 * k)[0] & ~1 for k in range(COMMANDS)]
	return {address: k for k, address in enumerate(table)}


def ran(nds: Nds, by_address: dict, values: dict, gender: int) -> list:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	got = {"log": [], "on": False}

	def on73(addr, size):
		if got["on"]:
			return
		for v, x in values.items():
			nds.w16(sc.variable(v), x)
		nds.write(sc.GENDER, bytes([gender]))
		script = words(CLOSE_MAP, FRONTIER) + bytes([FACTORY_SCENE]) + words(END)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

	def on708(addr, size):
		got["on"] = True

	def command(addr, size):
		if not got["on"]:
			return
		got["log"].append(by_address[addr])
		if by_address[addr] == COMPARE and "object" not in got:
			# The script context is the handler's first argument; its eight own variables start at +8.
			got["object"] = nds.u16(nds.register("r0") + LOCALS + 2 * (PLAYER_OBJECT - 0x8000))

	hooks = {sc.handler(nds, 73): on73, sc.handler(nds, FRONTIER): on708}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	for a in by_address:
		nds.hook("exec", a, command)
	nds.hold("a")
	for frame in range(400):
		if frame == 4:
			nds.hold()
		nds.run(1)
		if LIST in got["log"]:
			break
	for a in list(hooks) + list(by_address):
		nds.hook("exec", a, None)
	return got["log"], got.get("object")


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	by_address = handlers(Path(sys.argv[1]).read_bytes())
	failed = 0
	for name, values, gender, want, object_id in CASES:
		log, got = ran(nds, by_address, values, gender)
		ok = log == want and got == object_id
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {log}, 0x8007 = {got}", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
