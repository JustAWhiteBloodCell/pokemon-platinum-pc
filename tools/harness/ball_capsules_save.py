"""The Ball Capsules of a save our engine wrote, loaded and saved again by the game (docs/design/ball-capsules.md).

usage: run.sh ball_capsules_save.py ROM DIR
DIR holds capsules.sav, written by play_test with PT_PLACE_SAVES=DIR: a capsule of three seals, two kinds of seals in the
case, two members, the second with the capsule. After Continue the game's RAM has the file's section 21 and each member's
capsule number and own design; the game's own save then has the same bytes. Prints a line each, exits 1 if any differs.
About 40 s.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_center as center  # noqa: E402
import map_block_save as boot  # noqa: E402
import shop_goods_buy as shop  # noqa: E402
from ball_capsules import COUNTS, SECTION, held  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from save_edit import HALF  # noqa: E402

CAPSULES, SEALS, PARTY = 0x6374, 80, 0xA0  # section 21 and the party's first entry in a half (saves.md)
ENTRY, MEMBERS = 0xEC, 2
SCENE = (*[("a", 150)] * 8, ("b", 600))  # the blank file starts the opening scene in the player's room: its text, its end
FOLDER = ROOT / ".harness/battery/ball_capsules_save"


def of_file(data: bytes) -> tuple[bytes, bytes]:
	base = boot.loaded_half(data) * HALF
	return (bytes(data[base + CAPSULES:base + CAPSULES + COUNTS + SEALS]),
	        bytes(data[base + PARTY:base + PARTY + ENTRY * MEMBERS]))


def main() -> int:
	data = bytearray((Path(sys.argv[2]) / "capsules.sav").read_bytes()[:boot.CHIP])
	section, party = of_file(data)
	nds, written = boot.continued(sys.argv[1], FOLDER, data)
	in_ram = nds.read(shop.section(nds, SECTION), COUNTS + SEALS), nds.read(center.PARTY, ENTRY * MEMBERS)
	members = list(held(nds, MEMBERS))
	for key, wait in SCENE:
		nds.press(key)
		nds.run(wait)
	boot.save_from_menu(nds)
	after = written.read_bytes()[:boot.CHIP]
	bad = 0
	for what, ok in (("the file holds a capsule and a member's number", any(section[:COUNTS]) and any(n for n, _ in members)),
	                 ("section 21 in RAM is the file's", in_ram[0] == section),
	                 ("the party in RAM is the file's", in_ram[1] == party),
	                 ("the game saved", after != bytes(data)),
	                 ("the game's save has the same section 21 and party", of_file(after) == (section, party))):
		bad += not ok
		print("ok  " if ok else "FAIL", what, flush=True)
	print("members:", [(n, d.hex()) for n, d in members])
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
