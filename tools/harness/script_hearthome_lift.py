"""Commands 369, 367, 372, 371 and 752, which reset the map block (script-commands/300-399.md, Command 369), from the
house state of
script_commands.py: as the test-bed script's 73 starts, save section 10's map block (+ 0x700, as script_gym.py finds
it) is filled with a kind of 7 and data bytes of 0x5A, and the script after 73 is rewritten to the case's commands, a
cry and 2. Checked, each from a fresh load:
- `369`: the block's kind word is 2 and its 0x20 data bytes 0, and the cry comes in 369's frame;
- `367`: kind 1, data byte 0 is 1 and the rest 0 (the Pastoria Gym's water level, by the explainer's reading); `372`:
  kind 4 and every data byte 0; each in its own frame;
- `371`: kind 3, data word 0 the 24 bytes of the ARM9 table at 0x020F04CC read as bits (bit i set where byte i is
  not 0) and the other data bytes 0, in its frame;
- `752`: kind 10 and every data byte 0, in its frame;
- no 369 (the control): the block is as written.
About 20 s. usage: run.sh script_hearthome_lift.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
DATA_BYTES = 0x20
FILLED_KIND, FILL = 7, 0x5A
LIFT_KIND = 2
WATER_KIND, CLEARED_KIND, BITS_KIND, KIND_TEN = 1, 4, 3, 10
BITS_TABLE, BITS = 0x020F04CC, 24


def ran(nds: Nds, commands: list) -> dict:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, got = [0], {}
	block = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 10) + 0x700

	def on73(addr, size):
		nds.w32(block, FILLED_KIND)
		nds.write(block + 4, bytes([FILL]) * DATA_BYTES)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, words(*commands, 76, 0x800C, 0, 2))

	def oncry(addr, size):
		if "cry" not in got:
			got["cry"] = frame[0]
			got["kind"] = nds.u32(block)
			got["data"] = nds.read(block + 4, DATA_BYTES)

	hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry}
	if commands:
		hooks[sc.handler(nds, commands[0])] = lambda a, n: got.setdefault("cmd", frame[0])
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	for f in range(12):
		frame[0] = f
		if f == 4:
			nds.hold()
		nds.run(1)
	for a in hooks:
		nds.hook("exec", a, None)
	return got


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	failed = 0

	def check(name, ok, got):
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	reset = ran(nds, [369])
	check("369 zeroes the block with kind 2", reset.get("kind") == LIFT_KIND and reset.get("data") == bytes(DATA_BYTES)
	      and reset.get("cry") == reset.get("cmd"), {k: reset.get(k) for k in ("kind", "cmd", "cry")})
	water = ran(nds, [367])
	check("367 writes kind 1 and level 1", water.get("kind") == WATER_KIND
	      and water.get("data") == bytes([1]) + bytes(DATA_BYTES - 1) and water.get("cry") == water.get("cmd"),
	      {"kind": water.get("kind"), "data": water.get("data", b"").hex(" "), "cmd": water.get("cmd"),
	       "cry": water.get("cry")})
	cleared = ran(nds, [372])
	check("372 writes kind 4 and data word 0", cleared.get("kind") == CLEARED_KIND
	      and cleared.get("data") == bytes(DATA_BYTES) and cleared.get("cry") == cleared.get("cmd"),
	      {"kind": cleared.get("kind"), "data": cleared.get("data", b"").hex(" "), "cmd": cleared.get("cmd"),
	       "cry": cleared.get("cry")})
	bits = ran(nds, [371])
	table = nds.read(BITS_TABLE, BITS)
	word = sum(1 << i for i, b in enumerate(table) if b)
	check("371 writes kind 3 and the table's bits", bits.get("kind") == BITS_KIND
	      and bits.get("data") == word.to_bytes(4, "little") + bytes(DATA_BYTES - 4) and bits.get("cry") == bits.get("cmd"),
	      {"kind": bits.get("kind"), "bits": bin(word).count("1"), "cmd": bits.get("cmd"), "cry": bits.get("cry")})
	ten = ran(nds, [752])
	check("752 writes kind 10 and data 0", ten.get("kind") == KIND_TEN and ten.get("data") == bytes(DATA_BYTES)
	      and ten.get("cry") == ten.get("cmd"), {k: ten.get(k) for k in ("kind", "cmd", "cry")})
	control = ran(nds, [])
	check("control: the block as written", control.get("kind") == FILLED_KIND and control.get("data") == bytes([FILL]) * DATA_BYTES,
	      control.get("kind"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
