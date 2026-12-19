"""The marking map's places (docs/re/poketch-art.md, The marking map's places), from the house state of
script_commands.py with the test-bed script's 73 rewritten to 305 and 307 12 (the marking map), paged to with the
upper side button. Checked:
- overlay 25's tables as the running map holds them in RAM (the overlay at 0x02253CE0) are the bytes of the overlay's
  file at the offsets src/apps/poketch_places.cpp reads;
- over 60 frames (the player's square blinks), a 16 x 16 sprite of the lower screen (sub OAM, 0x07000400) is centred
  on a block's place: x a column of the table, y a row (the player's square; the house state's player came in from
  Twinleaf);
- with roamer record 0 (save section 0x19 + 0xD0, RAM 0x022861A4) given zone 342 and made active (+0x12 = 1), after
  eight steps (the map reads an active record's zone on a step, from the fifth after it opens) a 32 x 32 sprite is
  centred on the roamers' table place for zone 342, and none is with the record inactive.
About 30 s. usage: run.sh poketch_places.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import poketch_checks as pc  # noqa: E402
from ndsfs import Rom  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

OVERLAY, OVERLAY_RAM = 25, 0x02253CE0
TABLES = [(0x23B0, 32), (0x23D0, 60), (0x240C, 66), (0x244E, 29 * 4)]  # markers, columns, rows, roamers
ROAMER0, ACTIVE, ZONE = 0x022861A4, 0x12, 342
SUB_OAM, SPRITES = 0x07000400, 128
HIDDEN, HALF, ROAMER_HALF = 2 << 8, 8, 16
SAMPLE_FRAMES = 60
WALK_STEPS = 8


def sprites(nds: Nds) -> list[tuple[int, int]]:
    out = []
    for k in range(SPRITES):
        a0, a1 = struct.unpack("<HH", nds.read(SUB_OAM + 8 * k, 4))
        if a0 & 0x300 != HIDDEN:
            out.append((a1 & 0x1FF, a0 & 0xFF))
    return out


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    code = rom.file(rom.overlays[OVERLAY].file_id)
    nds = Nds(sys.argv[1], jit=False)
    ok = True
    place = None
    for active in (0, 1):
        pc.scripted(nds, words(305) + words(307, 12), until_cry=False)
        nds.write(ROAMER0, struct.pack("<I", ZONE))
        nds.write(ROAMER0 + ACTIVE, bytes([active]))
        nds.touch(pc.BUTTON_X, pc.UPPER_Y)
        nds.run(pc.TOUCH_FRAMES)
        nds.touch(None)
        nds.run(pc.SETTLE_FRAMES)
        for k in range(WALK_STEPS):  # the map reads a record's zone on step frames, from the fifth on
            nds.hold("left" if k % 2 == 0 else "right")
            nds.run(pc.STEP_FRAMES)
        nds.hold()
        nds.run(pc.SETTLE_FRAMES)
        same = all(nds.read(OVERLAY_RAM + at, n) == code[at:at + n] for at, n in TABLES)
        rows = [struct.unpack_from("<HBB", code, 0x244E + 4 * k) for k in range(29)]
        place = next((x, y) for z, x, y in rows if z == ZONE)
        seen = set()
        for _ in range(SAMPLE_FRAMES):  # the player's square blinks
            nds.run(1)
            seen |= set(sprites(nds))
        near = sorted((x + ROAMER_HALF, y + ROAMER_HALF) for x, y in seen if (x + ROAMER_HALF, y + ROAMER_HALF) == place)
        print(f"app {nds.u8(pc.SECTION5 + pc.SHOWN)}, roamer active {active}: tables as the file {same}; "
              f"zone {ZONE}'s place {place}; a dot centred there {near}")
        columns = struct.unpack_from("<30H", code, 0x23D0)
        rows16 = struct.unpack_from("<33H", code, 0x240C)
        centred = sorted((x + HALF, y + HALF) for x, y in seen if x + HALF in columns and y + HALF in rows16)
        print(f"sprites centred on a block's place: {centred}")
        ok = ok and same and bool(centred) and bool(near) == bool(active)
    print("ok" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
