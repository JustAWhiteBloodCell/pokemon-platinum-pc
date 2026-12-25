"""The clock of the field's weather (docs/re/field-weather.md, Its clock): it goes a step every second frame.

Routes 206 and 207 (zones 350 and 353) get weather words in their headers, and the player walks over the edge between
them and back. Checked, in frames, from BLDALPHA, DISP3DCNT and the main screen's sprites:
- a layer comes and goes a sixteenth at a time over twice its row's frames (kinds 8, 13 and 14);
- the fog's bit goes off 254 frames after the old weather begins to go (2, 6, 8 and 14);
- a new weather begins about 31 frames after the word changes;
- the sprites change every second frame (2, 3, 5, 6, 9, 11 and 12).
About 6 min. usage: run.sh weather_steps.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_snow_ice as fs  # noqa: E402
from nds import Nds  # noqa: E402

HEADERS, HEADER, WEATHER, WORD = 0x020E601C, 24, 0x14, 0x0227F496
BLEND, CONTROL, FOG_BIT, SPRITES = 0x04000052, 0x04000060, 1 << 7, 0x07000000
NORTH, SOUTH, TILE = 350, 353, (302, 701)
WALK, WATCHED = 80, 620
LAYERS = {8: 60, 13: 16, 14: 60}  # the frames a fade takes
FOGS, FALLS = (2, 6, 8, 14), (2, 3, 5, 6, 9, 11, 12)
FOG_OUT, START, NEAR = 254, 31, 8


def cross(nds: Nds, way: str) -> tuple[int, list[tuple[int, int, bytes]]]:
    """The frame the word changes on, and each frame's layer strength, fog bit and sprites."""
    first, at, rows = nds.u16(WORD), -1, []
    for f in range(WATCHED):
        nds.hold(*((way,) if f < WALK else ()))
        nds.run(1, render=1)
        if at < 0 and nds.u16(WORD) != first:
            at = f
        rows.append((nds.u16(BLEND) & 31, nds.u16(CONTROL) & FOG_BIT, nds.read(SPRITES, 0x400)))
    return at, rows


def main() -> int:
    nds, results = Nds(sys.argv[1], jit=False), []
    load, kind = nds.load, 0

    def loaded(path):
        load(path)
        nds.write(HEADERS + HEADER * NORTH + WEATHER, b"\0")
        nds.write(HEADERS + HEADER * SOUTH + WEATHER, bytes([kind]))

    def check(name, ok, got):
        results.append(ok)
        print(f"{'ok  ' if ok else 'FAIL'} kind {kind}: {name}: {got}", flush=True)

    nds.load = loaded
    for kind in sorted({*LAYERS, *FOGS, *FALLS}):
        fs.start(nds, NORTH, *TILE)
        at, rows = cross(nds, "down")
        if kind in LAYERS:
            full = rows[-1][0]
            begun = max(i for i, r in enumerate(rows) if r[0] == 0)
            whole = next(i for i in range(begun, WATCHED) if rows[i][0] == full)
            check("the layer comes in over", abs(whole - begun - LAYERS[kind]) <= NEAR, whole - begun)
        if kind in FOGS:
            on = next(i for i, r in enumerate(rows) if r[1])
            check("the fog begins after the word", abs(on - at - START) <= NEAR, on - at)
        if kind in FALLS:
            moved = [i for i in range(WATCHED - 60, WATCHED) if rows[i][2] != rows[i - 1][2]]
            check("the sprites change on frames of one parity", len(moved) > 0 and len({i % 2 for i in moved}) == 1, len(moved))
        at, rows = cross(nds, "up")
        if kind in FOGS:
            off = next((i for i, r in enumerate(rows) if not r[1]), -1)
            check("the fog is off after the word", abs(off - at - FOG_OUT) <= NEAR, off - at)
    nds.close()
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
