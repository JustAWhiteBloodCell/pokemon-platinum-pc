"""Commands 349, 288 and 199, counts and a state read into a variable (script-commands/300-399.md, Commands 349, 288 and 199),
from the house state of script_commands.py: as the test-bed script's 73 starts, save block 0's badge byte (+ 0x82),
the Pokédex's seen bits (+ 0x136C) or the player record's state word (the field system + 0x3C, then + 0x1C) is
written as each case says, and the
script after 73 is rewritten to the command into 0x800C, a cry of 0x800C and 2; the cry's species is the answer.
Checked, each from a fresh load:
- 349 with badges 0x05, 0xFF and 0: 2, 8 and 0;
- 288 with seen bits for species 1 and 6 only: 2; with every bit of species 1-493: 493; with the caught bits set and
  no seen bits: 0;
- 199 with the state word 0 (on foot, as found): 0; with 1 (the bicycle): 1; with 2 (surfing): 0;
- each answer comes in the command's frame.
About 1 min. usage: run.sh script_counts.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
BADGES = BLOCK0 + 0x82
CAUGHT, SEEN, DEX_BYTES = BLOCK0 + 0x132C, BLOCK0 + 0x136C, 0x40
FIELD_SYSTEM, PLAYER, PLAYER_STATE = 0x80, 0x3C, 0x1C  # context -> field system -> player record -> state word
LAST_SPECIES = 493


def bits(species: list[int]) -> bytes:
	out = bytearray(DEX_BYTES)
	for s in species:
		out[(s - 1) // 8] |= 1 << (s - 1) % 8
	return bytes(out)


def ran(nds: Nds, command: int, writes: list[tuple[int, bytes]]) -> dict:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, got = [0], {}

	def on73(addr, size):
		for at, data in writes:
			if at == PLAYER_STATE:  # an offset, not an address: the record is found through the context
				at = nds.u32(nds.u32(nds.register("r0") + FIELD_SYSTEM) + PLAYER) + PLAYER_STATE
				got["state was"] = nds.u32(at)
			nds.write(at, data)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, words(command, 0x800C, 76, 0x800C, 0, 2))

	def oncry(addr, size):
		got.setdefault("cry", (frame[0], nds.register("r0")))

	hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry,
	         sc.handler(nds, command): lambda a, n: got.setdefault("cmd", frame[0])}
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

	def check(name, got, want):
		nonlocal failed
		cry = got.get("cry", (None, None))
		ok = cry[1] == want and cry[0] == got.get("cmd")
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got} (want {want})", flush=True)

	for badges, want in ((0x05, 2), (0xFF, 8), (0, 0)):
		check(f"349 with badges {badges:#x}", ran(nds, 349, [(BADGES, bytes([badges]))]), want)
	check("288 with species 1 and 6 seen", ran(nds, 288, [(SEEN, bits([1, 6]))]), 2)
	check("288 with every species seen", ran(nds, 288, [(SEEN, bits(list(range(1, LAST_SPECIES + 1))))]), LAST_SPECIES)
	everyone = bits(list(range(1, LAST_SPECIES + 1)))
	check("288 with only caught bits", ran(nds, 288, [(SEEN, bytes(DEX_BYTES)), (CAUGHT, everyone)]), 0)
	check("199 on foot", ran(nds, 199, [(PLAYER_STATE, (0).to_bytes(4, "little"))]), 0)
	check("199 on the bicycle", ran(nds, 199, [(PLAYER_STATE, (1).to_bytes(4, "little"))]), 1)
	check("199 surfing", ran(nds, 199, [(PLAYER_STATE, (2).to_bytes(4, "little"))]), 0)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
