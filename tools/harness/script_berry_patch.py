"""The berry patch commands (script-commands/300-399.md, Commands 376-378, 381-386 and 389), from the house state of
script_commands.py, as script_party_dex.py runs a case: the script after the test-bed script's 73 is rewritten to
the case, then a cry and 2. As 73 starts, the test-bed person's parameter 0 (object record 1 + 0x38) is set to patch
5, and patch record 5 (save section 10, 14 bytes; docs/design/berries.md) is written. Results go to saved variables
from 0x4050. Checked, each from a fresh load:
- 381-385 on berry 3 at stage 4, moisture 60, mulch 2 with 7 ready give 4, 151 (berry + 148), 96 (mulch + 94), 2
  and 7; on an empty record all give 0;
- 384 gives 0 for moisture 0, 1 for 1 and 50, 2 for 51 and 100;
- `386 97` sets the mulch byte to 3, which 383 then gives as 97; `386 0` sets it to 0;
- `378 P V` gives 1 when pocket P (0, 4, 7) holds an item, in one slot or two, and 0 when only another does;
- `387 151` counts game record 4 once more (and plants, script_plant_berry.py);
- `389` on a patch of berry 3 with 7 ready gives the bag's Berries pocket 7 of item 151, adds 1 to the score (game
  record 1, event 0's points) and clears the whole record, mulch too;
- each goes on in its own frame;
- `376 B` opens the bag and `377 V` gives the item picked: with item 96 first in the Items pocket and 151 first in
  the Berries pocket, A on the first line gives 96 for B 0 and 151 for B 1, and B (cancel) gives 0; the bag keeps
  both items.
The explainer named the routines. About 2 min. usage: run.sh script_berry_patch.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_egg_waiting as ew  # noqa: E402
import script_party_dex as pd  # noqa: E402
import script_records as srec  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORDS, RECORD_SIZE, HER, PARAMETER = 0x022A1A18, 0x128, 1, 0x38
PATCHES, PATCH_SIZE, PATCH = 10, 14, 5
BAG = 0x0227E1B0 + 0x630
POCKETS = [0x000, 0x51C, 0x6BC, 0x35C, 0x5BC, 0x4EC, 0x6F8, 0x294]  # saves.md, The bag
ITEMS, BERRIES, KEY_ITEMS = 0, 4, 7
OUT = 0x4050
DAMP_MULCH, PECHA = 96, 151
RIPE = bytes([3, 4]) + struct.pack("<HHHH", 100, 0, 1, 7) + bytes([60, 5, 2, 1])


def ripe(moisture: int) -> bytes:
    return RIPE[:0xA] + bytes([moisture]) + RIPE[0xB:]


def ran(nds: Nds, patch: bytes, record: bytes, bag=()) -> dict:
    got = {}

    def at73(n: Nds) -> None:
        n.write(RECORDS + RECORD_SIZE * HER + PARAMETER, struct.pack("<I", PATCH))
        got["at"] = ew.SAVE + 0x14 + n.u32(ew.SAVE + 0x2002C + 16 * PATCHES) + PATCH_SIZE * PATCH
        n.write(got["at"], record)
        for pocket, slots in bag:
            n.write(BAG + POCKETS[pocket], b"".join(struct.pack("<HH", *s) for s in slots))
        got["score"], got["planted"] = srec.record(n, 1), srec.record(n, 4)

    log = pd.ran(nds, patch + words(76, 25, 0, 2), patch[0] | patch[1] << 8, at73=at73, frames=20)
    got["record"] = nds.read(got["at"], PATCH_SIZE)
    got["out"] = list(struct.unpack("<8H", nds.read(sc.BLOCK + 2 * (OUT - 0x4000), 16)))
    got["berries"] = list(struct.unpack("<4H", nds.read(BAG + POCKETS[BERRIES], 8)))
    got["score"], got["planted"] = srec.record(nds, 1) - got["score"], srec.record(nds, 4) - got["planted"]
    start = next((e[1] for e in log if e[0] != "cry"), None)
    cry = next((e[1] for e in log if e[0] == "cry"), None)
    got["frames"] = cry - start if None not in (cry, start) else None
    return got


def picked(nds: Nds, mode: int, key: str) -> tuple:
    """376 mode, then 377 into OUT, with the key pressed every 20 frames from frame 110: OUT and the bag's two slots."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done = []

    def on73(a, s):
        nds.write(sc.BLOCK + 2 * (OUT - 0x4000), struct.pack("<H", 0x1234))
        nds.write(BAG + POCKETS[ITEMS], struct.pack("<HH", DAMP_MULCH, 2))
        nds.write(BAG + POCKETS[BERRIES], struct.pack("<HH", PECHA, 3))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(376) + bytes([mode]) + words(377, OUT, 76, 25, 0, 2))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", sc.CRY, lambda a, s: done.append(1))
    nds.hold("a")
    for f in range(400):
        if f == 4:
            nds.hold()
        if f >= 110 and f % 20 == 10:
            nds.hold(key)
        if f >= 110 and f % 20 == 13:
            nds.hold()
        nds.run(1)
        if done:
            break
    nds.hook("exec", sc.handler(nds, 73), None)
    nds.hook("exec", sc.CRY, None)
    slots = (struct.unpack("<HH", nds.read(BAG + POCKETS[ITEMS], 4)), struct.unpack("<HH", nds.read(BAG + POCKETS[BERRIES], 4)))
    return nds.u16(sc.BLOCK + 2 * (OUT - 0x4000)), slots


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    reads = words(381, OUT, 382, OUT + 1, 383, OUT + 2, 384, OUT + 3, 385, OUT + 4)
    g = ran(nds, reads, RIPE)
    check("381-385 on berry 3, stage 4", (g["out"][:5], g["frames"]), ([4, PECHA, DAMP_MULCH, 2, 7], 0))
    g = ran(nds, reads, bytes(PATCH_SIZE))
    check("381-385 on an empty record", (g["out"][:5], g["frames"]), ([0] * 5, 0))
    for moisture, want in ((0, 0), (1, 1), (50, 1), (51, 2), (100, 2)):
        check(f"384 at moisture {moisture}", ran(nds, words(384, OUT), ripe(moisture))["out"][0], want)
    g = ran(nds, words(386, 97, 383, OUT), RIPE)
    check("386 97, then 383", (g["record"][0xC], g["out"][0], g["frames"]), (3, 97, 0))
    check("386 0", ran(nds, words(386, 0), RIPE)["record"][0xC], 0)
    for pocket in (ITEMS, BERRIES, KEY_ITEMS):
        one = ran(nds, words(378, pocket, OUT), bytes(PATCH_SIZE), [(pocket, [(PECHA, 3)])])
        two = ran(nds, words(378, pocket, OUT), bytes(PATCH_SIZE), [(pocket, [(PECHA, 3), (PECHA + 1, 2)])])
        check(f"378 {pocket}, one slot and two", (one["out"][0], two["out"][0], one["frames"]), (1, 1, 0))
    g = ran(nds, words(378, BERRIES, OUT), bytes(PATCH_SIZE), [(ITEMS, [(PECHA, 3)])])
    check("378 4, only the Items pocket holding", g["out"][0], 0)
    g = ran(nds, words(387, PECHA), bytes(PATCH_SIZE))
    check("387 151: record 4 gained", (g["planted"], g["frames"]), (1, 0))
    g = ran(nds, words(389), RIPE)
    check("389: berries, score, record", (g["berries"][:2], g["score"], list(g["record"]), g["frames"]),
          ([PECHA, 7], 1, [0] * PATCH_SIZE, 0))
    for mode, want in ((0, DAMP_MULCH), (1, PECHA)):
        check(f"376 {mode}, A on the first line", picked(nds, mode, "a"), (want, ((DAMP_MULCH, 2), (PECHA, 3))))
    check("376 1, B", picked(nds, 1, "b"), (0, ((DAMP_MULCH, 2), (PECHA, 3))))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
