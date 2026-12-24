#!/usr/bin/env python3
"""The script commands of Chatot's cry, 89-92 and 652-654 (docs/re/script-commands/000-099.md, Commands 89 to 92, and
600-699.md, Commands 652 to 654), in two ways. Each case is a fresh load; a frame is counted from the script's start.
1. From the state of audio_battle_music.py the script of the woman there is rewritten, and each command's frame logged:
- 89 answers save section 22's word (0, 1); 90 answers 1, 0 while the microphone is on, and 0 with the start routine
  (the explainer's) replaced by one that fails; 91 and 92 go on in the next frame;
- 92 writes section 22 alone: the word 1 and the 2000 signed bytes at 0x021BEBA0, here every value in turn, as
  s / 16 + 8 toward 0, the first of two in the low half;
- 652 marks a given Pokémon's species seen again with its Pokédex cleared, and goes on 6 to 9 frames later; 653 in the
  next; 654 goes on 108 or 109 frames after 653 for five species, and 3 or 4 after itself with no movement running.
2. From `grass-jit.dst` with a Chatot that knows Chatter (448) first in the party, the move is picked in the party menu:
  script 8900 starts, 652's operand is variable 0x8000, which holds 1 for the second member, and the commands come in
  the order written here, by the way the script takes: a recording made, the microphone refused and the question
  answered no, a kept recording answered yes and no. Written as the menu's check of
  the move starts, flags 0x961, 0x967 and 0x979, which stop Teleport, do not stop it (the check gives 0); map kind 9,
  the Distortion World's, does (1, and no script), and kind 3 does not.
About 1 min. usage: run.sh tools/harness/audio_chatot_script.py ROM"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import field_party_use as fp  # noqa: E402
import script_commands as sc  # noqa: E402
from audio_battle_music import Bed  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK, SPAN = 0x0227E1B0, 0xCF2C  # block 0's copy in RAM
RECORDING, SAMPLES = BLOCK + 0x64EC, 1000
BUFFER, HEARD = 0x021BEBA0, 2000  # the microphone's samples, signed bytes
START_MICROPHONE = 0x0200637C
FLAGS, MAP_KIND = sc.BLOCK + 0x240, BLOCK + 0x27C4  # the flags; save section 10 + 0x700 (map-blocks.md)
BLOCKERS = (0x961, 0x967, 0x979)  # flags that stop Teleport
OUT, MARK, END, SLOT = 0x4080, 7, 2, 0x8000
CHATOT, CHATTER, SCRIPT = 441, 448, 8900
CHECK = 0x02071130  # the party menu's check of Chatter (the explainer's); 0 allows it
DEX, DEX_SIZE = 0x1328, 0x340


def run(bed: Bed, script: bytes, frames: int = 400, flag: int = 0, prepare=None, at=None) -> dict:
	"""The starts of the commands as (frame, command), OUT to OUT + 3, and block 0 before and after."""
	nds, began, log, got = bed.nds, [], [], {}
	nds.load(str(bed.state))
	nds.write(RECORDING, bytes([flag, 0, 0, 0]) + bytes([0x5A]) * SAMPLES)
	if prepare:
		prepare(nds)
	names = {sc.handler(nds, c): c for c in (73, 89, 90, 91, 92, 652, 653, 654, 521, 40, END)}

	def start(address, n):
		c = names[address]
		if not began:
			if c == 73:
				began.append(nds.frame)
				nds.write(nds.u32(nds.register("r0") + 8) + 2,
				          words(*(x for k in range(4) for x in (40, OUT + k, MARK))) + script + words(END))
				got["before"] = nds.read(BLOCK, SPAN)
			return
		if at and c in at:
			at[c](nds)
		log.append((nds.frame - began[0], c))
		if c == END and "after" not in got:
			got["after"] = nds.read(BLOCK, SPAN)

	for a in names:
		nds.hook("exec", a, start)
	nds.hold("a")
	for k in range(frames):
		if k == 4:
			nds.hold()
		nds.run(1)
		if "after" in got:
			break
	for a in names:
		nds.hook("exec", a, None)
	got["log"] = [x for x in log if x[1] != 40]
	got["out"] = [nds.u16(sc.variable(OUT + k)) for k in range(4)]
	if "after" in got:
		got["changed"] = [i for i in range(SPAN) if got["before"][i] != got["after"][i]
		                  and not sc.variable(OUT) - BLOCK <= i < sc.variable(OUT + 4) - BLOCK]
	return got


def gift(species: int) -> bytes:
	return words(150, species, 20, 0, 0x800D)


def refuse(nds) -> None:
	nds.write(START_MICROPHONE, bytes.fromhex("01207047"))  # answers 1: not started


def fill(nds) -> None:
	nds.write(BUFFER, bytes(k & 0xFF for k in range(HEARD)))


def frames(got: dict, command: int) -> list:
	return [f for f, c in got["log"] if c == command]


def clear_dex(nds) -> None:
	nds.write(BLOCK + DEX, bytes(DEX_SIZE))


def picked(nds: Nds, flag: int = 0, setup=lambda nds: None, key: str = "a", second: bool = False,
           limit: int = 1500, at_check=lambda nds: None) -> tuple:
	"""Chatter from the party menu: the scripts started, the commands in order, and 652's operand."""
	nds.load(str(ROOT / ".harness/states/grass-jit.dst"))
	chatot = bt.edited(nds.read(fp.PARTY, bt.ENTRY), CHATOT, (CHATTER, 33))
	nds.write(fp.PARTY, chatot)
	if second:
		nds.write(fp.PARTY + bt.ENTRY, chatot)
		nds.write(fp.PARTY - 4, struct.pack("<I", 2))
	nds.write(RECORDING, bytes([flag, 0, 0, 0]) + bytes([0x5A]) * SAMPLES)
	setup(nds)
	names = {sc.handler(nds, c): c for c in (89, 90, 91, 92, 652, 653, 654, 76, 521, END)}
	log, scripts, slots = [], [], []

	def start(address, n):
		log.append(names[address])
		if names[address] == 652:
			at = nds.u32(nds.register("r0") + 8)
			slots.append(nds.u16(at))
			if second:  # the variable is copied in place of what follows
				nds.write(at + 2, words(41, OUT, SLOT, END))

	for a in names:
		nds.hook("exec", a, start)
	nds.hook("exec", fp.START_SCRIPT, lambda a, n: scripts.append(nds.register("r1")))
	checked = {}

	def returned(address, n):
		checked.setdefault("result", nds.register("r0"))

	def entered(address, n):
		if not checked:
			at_check(nds)
			checked["back"] = nds.register("r14") & ~1
			nds.hook("exec", checked["back"], returned)

	nds.hook("exec", CHECK, entered)
	for k, wait in [("x", 40), ("a", 90), *([("right", 20)] if second else []), ("a", 40), ("down", 10)]:
		nds.press(k)
		nds.run(wait)
	clear_dex(nds)
	for f in range(limit):
		nds.hold(*((key if f > 60 else "a",) if f < 4 or f > 60 and f % 30 < 3 else ()))
		nds.run(1)
		if log and log[-1] == END:
			break
	for a in (*names, fp.START_SCRIPT, CHECK, *([checked["back"]] if checked else [])):
		nds.hook("exec", a, None)
	return scripts[:1], log, slots, checked.get("result")


def main() -> int:
	bed, failed = Bed(sys.argv[1]), 0

	def claim(name: str, ok: bool, got) -> None:
		nonlocal failed
		failed += not ok
		print("\nok  " if ok else "\nFAIL", name, got, flush=True)

	for flag in (0, 1):
		g = run(bed, words(89, OUT), flag=flag)
		claim(f"89 with the word {flag}", g["out"][0] == flag and frames(g, END) == [0], (g["out"][0], g["log"]))
	g = run(bed, words(90, OUT, 90, OUT + 1, 91, 90, OUT + 2, 91))
	claim("90, again, and after 91", g["out"][:3] == [1, 0, 1] and frames(g, 90)[2] == 1, (g["out"], g["log"]))
	g = run(bed, words(90, OUT), prepare=refuse)
	claim("90 with no start", g["out"][0] == 0 and frames(g, END) == [0], g["out"][0])
	g = run(bed, words(92), at={92: fill})
	at = RECORDING - BLOCK
	heard = [k - 256 if k > 127 else k for k in (n & 0xFF for n in range(HEARD))]
	codes = [int(s / 16) + 8 for s in heard]
	want = bytes(codes[k] | codes[k + 1] << 4 for k in range(0, HEARD, 2))
	claim("92 packs the samples", g["after"][at:at + 4 + SAMPLES] == b"\1\0\0\0" + want and frames(g, END) == [1]
	      and all(at <= i < at + 4 + SAMPLES for i in g["changed"]), (len(g["changed"]), g["log"]))
	for species in (CHATOT, 25, 129, 387, 487):
		g = run(bed, gift(species) + words(652, 0, 653, 654, OUT, 521), at={652: clear_dex})
		dex = [i - DEX for i in range(DEX, DEX + DEX_SIZE) if g["after"][i]]
		show, move, close = frames(g, 652)[0], frames(g, 653)[0], frames(g, 521)[0]
		claim(f"652-654 with species {species}", 6 <= move - show <= 9 and close - move in (108, 109)
		      and frames(g, 654)[0] - move <= 1 and 0x40 + (species - 1) // 8 + 4 in dex, (g["log"], [hex(i) for i in dex]))
	for name, script, by in (("after 652 alone", words(652, 0, 654, OUT, 521), 3),
	                         ("after the movement", words(652, 0, 653, 3, 150, OUT + 1, 654, OUT, 521), 4)):
		g = run(bed, gift(CHATOT) + script)
		claim(f"654 {name}", frames(g, 521)[0] - frames(g, 654)[0] == by, g["log"])

	made = [90, 91, 92, 653, 654, 76, 521, END]
	for name, args, want in (
	        ("a recording made", {}, [652, 89, *made]),
	        ("no microphone, then no", {"setup": refuse, "key": "b"}, [652, 89, 90, 521, END]),
	        ("a kept recording, yes", {"flag": 1}, [652, 89, *made]),
	        ("a kept recording, no", {"flag": 1, "key": "b"}, [652, 89, 521, END])):
		scripts, log, slots, _ = picked(bed.nds, **args)
		claim(name, scripts == [SCRIPT] and log == want and slots == [SLOT], (scripts, log))
	def flag(n: int):
		return lambda nds: nds.write(FLAGS + n // 8, bytes([nds.u8(FLAGS + n // 8) | 1 << n % 8]))

	for name, setup, want in (*((f"flag {n:#x}", flag(n), [SCRIPT]) for n in BLOCKERS),
	                          ("map kind 9", lambda nds: nds.w32(MAP_KIND, 9), []),
	                          ("map kind 3", lambda nds: nds.w32(MAP_KIND, 3), [SCRIPT])):
		scripts, log, _, result = picked(bed.nds, at_check=setup, key="b", limit=200)
		claim(name, scripts == want and result == (0 if want else 1), (result, scripts, log))
	scripts, log, slots, _ = picked(bed.nds, second=True)
	member = bed.nds.u16(sc.variable(OUT))
	claim("the second member's slot", scripts == [SCRIPT] and member == 1, (scripts, log, member))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
