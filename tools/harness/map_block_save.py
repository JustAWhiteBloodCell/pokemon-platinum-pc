"""Where the game puts the player at Continue, from saves our engine wrote (map-blocks.md, In a save; saves.md, The
player's place at Continue).

usage: run.sh map_block_save.py ROM DIR
DIR holds gym.sav and bridge.sav, written by play_test with PT_PLACE_SAVES=DIR: the first in the Canalave Gym at (22,
12) on slider 14, 20 tiles up; the second on Route 210 on ground that has two heights. Copies of gym.sav with fields
cleared show what each field does. Each case boots in its own process:
- gym: the player's height is the file's and the block the file's kind 3 and bits; a step off the slider and one back
  on ride it to (7, 12) and flip its bit;
- gym without the block: kind 0, and no ride; without the height: height 0; without the count of half tiles: as gym;
- gym-saved: after the ride, the game's own save has the player's tile, height, half tiles and the block; it is kept
  as .harness/battery/map_block_save/gym-saved.sav, for pt_play --save;
- gym with the location's warp number (0x1284) 0: off the slider, but no step back on; the game's own save then has
  0xFFFFFFFF there again;
- bridge: the player's height is the file's.
Prints one line a case, exits 1 if any differs. About 10 s a case.
"""
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import map_block_canalave as gym  # noqa: E402
import save_boot as sb  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from save_edit import BLOCKS, FOOTER, HALF, crc16, footer, valid  # noqa: E402

CHIP = 0x80000
FOLDER = ROOT / ".harness/battery/map_block_save"
FOOTED = ROOT / ".harness/battery/field_timing/desmume"  # a battery DeSmuME wrote: its footer names the chip's kind
WARP, TILE, BLOCK, HALVES, HEIGHT = 0x1284, 0x287E, 0x27C4, 0x2880, 0x2884
NO_WARP = 0xFFFFFFFF
SLIDER, OTHER_END = 14, (7, 12)
SETTLE, MOST_HELD, STEP, SLIDE = 600, 60, 40, 140  # the screen is still black 200 frames after Continue
TO_SAVE = (("x", 60), ("up", 20), ("up", 20), ("up", 20), *[("a", 150)] * 8, ("b", 600))  # the menu's third from below
# name: (the file, the fields cleared in it as (offset, bytes))
CASES = {"gym": ("gym", []), "gym-no-block": ("gym", [(BLOCK, 0x24)]), "gym-no-height": ("gym", [(HEIGHT, 4)]),
         "gym-no-halves": ("gym", [(HALVES, 2)]), "gym-warp-0": ("gym", [(WARP, 4)]),
         "gym-saved": ("gym", []), "gym-warp-0-saved": ("gym", [(WARP, 4)]),
         "bridge": ("bridge", [])}


def loaded_half(data: bytes) -> int:
    """The half of block 0 the game loads: the later by both counters of its footer."""
    return max((h for h in (0, 1) if valid(data, h, 0)), key=lambda h: footer(data, h, 0)[:2])


def continued(rom: str, battery: Path, data: bytes) -> tuple[Nds, Path]:
    """The game after Continue on the chip `data`, in a fresh folder `battery`, and the file its own save writes."""
    shutil.rmtree(battery, ignore_errors=True)
    file = battery / "desmume" / f"{Path(rom).stem}.dsv"
    file.parent.mkdir(parents=True)
    file.write_bytes(bytes(data) + next(FOOTED.glob("*.dsv")).read_bytes()[CHIP:])
    nds = Nds(rom, battery=str(battery))
    for keys, frames in sb.STEPS:
        nds.hold(*keys)
        nds.run(frames)
        nds.hold()
    nds.run(SETTLE)
    return nds, file


def save_from_menu(nds: Nds) -> None:
    for key, wait in TO_SAVE:
        nds.press(key)
        nds.run(wait)


def saved_by_the_game(nds: Nds, name: str, file: Path, before: bytes) -> bool:
    """Saves from the game's menu where the player stands, and compares the half it wrote with the RAM."""
    at, high, block = gym.tile(nds), gym.height(nds), gym.block(nds)
    held = nds.u32(block), nds.u32(block + 4)
    save_from_menu(nds)
    data = file.read_bytes()[:CHIP]
    base = loaded_half(data) * HALF
    kept = (struct.unpack_from("<HxxH", data, base + TILE), struct.unpack_from("<i", data, base + HEIGHT)[0] / gym.ONE,
            struct.unpack_from("<H", data, base + HALVES)[0] / 2, struct.unpack_from("<II", data, base + BLOCK),
            struct.unpack_from("<I", data, base + WARP)[0])
    ok = data != bytes(before) and kept == (at, high, high, held, NO_WARP)
    (FOLDER / f"{name}.sav").write_bytes(data)
    print(f"{'ok  ' if ok else 'FAIL'} {name}: at {at}, height {high}, block {held[0]}, {held[1]:#x}; the file {kept}",
          flush=True)
    return ok


def case(rom: str, folder: Path, name: str) -> bool:
    file, cleared = CASES[name]
    data = bytearray((folder / f"{file}.sav").read_bytes()[:CHIP])
    half = loaded_half(data)
    base, size = half * HALF, BLOCKS[0][1]
    want = struct.unpack_from("<i", data, base + HEIGHT)[0] / gym.ONE
    kind, bits = struct.unpack_from("<II", data, base + BLOCK)
    for at, n in cleared:
        data[base + at:base + at + n] = bytes(n)
    struct.pack_into("<H", data, base + size - 2, crc16(data[base:base + size - FOOTER]))
    nds, written = continued(rom, FOLDER / name, data)
    at, high = gym.tile(nds), gym.height(nds)
    block = gym.block(nds)
    got = nds.u32(block), nds.u32(block + 4)
    if file == "bridge":
        ok = high == want
        print(f"{'ok  ' if ok else 'FAIL'} {name}: at {at}, height {high}, the file's {want}", flush=True)
        return ok
    for key, wait in (("right", STEP), ("left", SLIDE)):
        before = gym.tile(nds)
        nds.hold(key)
        for _ in range(MOST_HELD):  # the first press may only turn the player
            nds.run(1)
            if gym.tile(nds) != before:
                break
        else:
            if not (key == "left" and (WARP, 4) in cleared):
                print(f"FAIL {name}: no step {key} from {before}", flush=True)
                return False
        nds.hold()
        nds.run(wait)
    end, after = gym.tile(nds), nds.u32(block + 4)
    if name.endswith("saved"):
        return saved_by_the_game(nds, name, written, data)
    has_block, has_height = name != "gym-no-block", name != "gym-no-height"
    rides = has_block and has_height and name != "gym-warp-0"
    ok = (high == (want if has_height else 0) and got == ((kind, bits) if has_block else (0, 0))
          and (end == OTHER_END) == rides and (name != "gym-warp-0" or end == before)
          and after == (got[1] ^ 1 << SLIDER if rides else got[1]))
    print(f"{'ok  ' if ok else 'FAIL'} {name}: at {at}, height {high}, kind {got[0]}, bits {got[1]:#x}; off and on "
          f"again: at {end}, bits {after:#x}", flush=True)
    return ok


def main() -> int:
    rom, folder = sys.argv[1], Path(sys.argv[2])
    if len(sys.argv) > 3:
        return 0 if case(rom, folder, sys.argv[3]) else 1
    failed = [n for n in CASES if subprocess.run([sys.executable, "-I", __file__, rom, str(folder), n]).returncode]
    print("failed:", *failed or ["none"])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
