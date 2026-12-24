"""How high a Pokémon stands in battle (docs/design/battle-view.md, Placement): a wild battle is started by command 292
from the test-bed script for species whose rise differs between pokegra/poke_yofs.narc and poke_edit/pl_poke_data.narc
(0x59 bytes a species, the signed byte at + 0x56), with only the 3D layer drawn. The species' front picture (pl_pokegra
member species x 6 + 3 or 2, frame 0) is looked for at x 152 on every row: it must fit on row 11 + its height less
pl_poke_data's rise. Species 396, whose rises are the same, is the control.

usage: run.sh view_battle_rise.py ROM   about 2 min"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
from battle_force import BATTLERS, BATTLER_SIZE  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import Nds  # noqa: E402

SPECIES, LEVEL, WILD_BATTLE = (396, 130, 109, 20), 5, 292
RECORD, RISE_AT, SIDE, SHEET = 0x59, 0x56, 80, 160
LEFT, TOP, FULL = 152, 11, 0.95  # a shiny or a shadowed pixel may differ
READY = 900  # frames from the script's battle to the command menu
DISPCNT, LAYERS, ONLY_3D = 0x04000000, 0x1F00, 0x0100


def signed(v):
    return v - 256 if v > 127 else v


def front(files, species, female, shiny):
    """The picture's (x, y, 5-bit colour) of its drawn pixels, unscrambled forward from the first word."""
    data = files["pic"].member(species * 6 + (2 if female else 3))
    at = data.find(b"RAHC") + 8 + 0x18
    words = list(struct.unpack_from(f"<{SHEET * SIDE // 4}H", data, at))
    key = words[0]
    for i, w in enumerate(words):
        words[i] = w ^ key & 0xFFFF
        key = (key * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
    colors = files["pic"].member(species * 6 + 4 + shiny)
    row = struct.unpack_from("<16H", colors, colors.find(b"TTLP") + 8 + 0x10)
    out = []
    for y in range(SIDE):
        for x in range(SIDE):
            v = words[(y * SHEET + x) // 4] >> 4 * (x % 4) & 15
            if v:
                out.append((x, y, row[v] & 0x7FFF))
    return out


def shot(nds):
    """The 3D layer alone, as 5-bit colours by (x, y)."""
    dispcnt = nds.u32(DISPCNT)
    for _ in range(4):  # the layer shows only after a few frames drawn in a row
        nds.w32(DISPCNT, (dispcnt & ~LAYERS) | ONLY_3D)
        nds.run(1, render=1)
    top = nds.screens()
    return lambda x, y: sum((top[(y * 256 + x) * 3 + k] >> 3) << 5 * k for k in range(3))


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    at = {name: k for k, name in rom.names.items()}
    file = lambda name: Narc(rom.file(at["poketool/" + name]))  # noqa: E731
    files = {"pic": file("pokegra/pl_pokegra.narc"), "height": file("pokegra/height.narc")}
    old, new = file("pokegra/poke_yofs.narc").member(0), file("poke_edit/pl_poke_data.narc").member(0)
    nds, bad = Nds(sys.argv[1], jit=False), 0
    for species in SPECIES:
        sc.patched(nds, sc.words(WILD_BATTLE, species, LEVEL))
        nds.run(READY)
        met = nds.u16(BATTLERS + BATTLER_SIZE)
        pixel, best = shot(nds), (0, 0, None)
        for female in (False, True):
            for shiny in (0, 1):
                picture = front(files, species, female, shiny)
                height = files["height"].member(species * 4 + (2 if female else 3))
                for top in range(-10, 60) if picture and height else ():
                    fit = sum(0 <= top + y < 144 and pixel(LEFT + x, top + y) == c for x, y, c in picture) / len(picture)
                    best = max(best, (fit, top, height[0]), key=lambda b: b[0])
        fit, top, height = best
        rises = signed(old[species]), signed(new[RECORD * species + RISE_AT])
        ok = met == species and fit >= FULL and top == TOP + height - rises[1]
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'} species {met}: {fit:.2f} of the picture at row {top}, height {height}, "
              f"rise {None if height is None else TOP + height - top}; poke_yofs {rises[0]}, pl_poke_data {rises[1]}", flush=True)
    nds.close()
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
