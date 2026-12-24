"""The colours a wild Pokémon's front picture is drawn in (docs/design/battle-view.md): wild battles started by command 292
from the test-bed script, with only the 3D layer drawn. Checked: a species in its plain colours; the same Pokémon, the
player's trainer id written so that the four halves of the id and the personality xor to under 8, in its shiny ones; one
at exactly 8 in its plain ones; and Spinda with its four spots, read from the arm9's lists (0x021007A4) and shifted by
the bytes of its personality.

usage: run.sh view_battle_colours.py ROM   about 2 min"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
from battle_force import BATTLERS, BATTLER_SIZE  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import Nds  # noqa: E402

LEVEL, WILD_BATTLE, CONTROL, SPINDA = 5, 292, 396, 327
TRAINER_ID, PERSONALITY = 0x0227E1B0 + 0x78, 0x68
SPOT_LISTS, SPOTS, LIST_END, SPOTTED = 0x021007A4, 4, 0xFF, 5
SIDE, SHEET = 80, 160
LEFT, FULL = 152, 0.98
READY = 900  # frames from the script's battle to the command menu
DISPCNT, LAYERS, ONLY_3D = 0x04000000, 0x1F00, 0x0100


def front(files, picture, palette, spots=()):
    """The picture's (x, y, 5-bit colour) of its drawn pixels, unscrambled forward from the first word."""
    data = files["pic"].member(picture)
    at = data.find(b"RAHC") + 8 + 0x18
    words = list(struct.unpack_from(f"<{SHEET * SIDE // 4}H", data, at))
    key = words[0]
    for i, w in enumerate(words):
        words[i] = w ^ key & 0xFFFF
        key = (key * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
    colors = files["pic"].member(palette)
    row = struct.unpack_from("<16H", colors, colors.find(b"TTLP") + 8 + 0x10)
    out = []
    for y in range(SIDE):
        for x in range(SIDE):
            v = words[(y * SHEET + x) // 4] >> 4 * (x % 4) & 15
            v += SPOTTED if (x, y) in spots and 1 <= v <= 3 else 0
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


def spots_of(nds, personality):
    """Every pixel of the four spots: byte k of the personality shifts spot k, its low half in x and its high half in y."""
    out = set()
    for k in range(SPOTS):
        at, by = nds.u32(SPOT_LISTS + 4 * k), personality >> 8 * k & 0xFF
        while nds.u8(at) != LIST_END:
            out.add((nds.u8(at) + (by & 15) - 8, nds.u8(at + 1) + (by >> 4) - 8))
            at += 2
    return out


def met(nds, species, trainer):
    """The battle with the wild `species` up, the player's trainer id `trainer` if given: its personality and the id."""
    def before(m):
        if trainer is not None:
            m.write(TRAINER_ID, struct.pack("<I", trainer))
    sc.patched(nds, sc.words(WILD_BATTLE, species, LEVEL), before=before)
    nds.run(READY)
    return nds.u32(BATTLERS + BATTLER_SIZE + PERSONALITY), nds.u32(TRAINER_ID)


def best(pixel, picture):
    return max((sum(0 <= top + y < 144 and pixel(LEFT + x, top + y) == c for x, y, c in picture) / len(picture), top)
               for top in range(-10, 70))


def halves(v):
    return (v ^ v >> 16) & 0xFFFF


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    files = {"pic": Narc(rom.file({n: k for k, n in rom.names.items()}["poketool/pokegra/pl_pokegra.narc"]))}
    nds, bad = Nds(sys.argv[1], jit=False), 0
    first, own = met(nds, CONTROL, None)
    for name, xored in (("as met", None), ("xor 7", 7), ("xor 8", 8)):
        trainer = own if xored is None else halves(first) ^ xored
        personality, held = met(nds, CONTROL, trainer)
        shiny = (halves(personality) ^ halves(held)) < 8
        pixel = shot(nds)
        fits = {(female, s): best(pixel, front(files, CONTROL * 6 + (2 if female else 3), CONTROL * 6 + 4 + s))[0]
                for female in (0, 1) for s in (0, 1)}
        drawn = max(fits, key=fits.get)
        ok = held == trainer and shiny == (xored == 7) and drawn[1] == shiny and fits[drawn] >= FULL
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: personality {personality:#x}, id {held:#x}, "
              f"{'shiny' if shiny else 'plain'}; drawn {fits}", flush=True)
    personality, _ = met(nds, SPINDA, None)
    pixel, spots = shot(nds), spots_of(nds, personality)
    fits = {(female, with_spots): best(pixel, front(files, SPINDA * 6 + (2 if female else 3), SPINDA * 6 + 4,
                                                    spots if with_spots else ()))[0]
            for female in (0, 1) for with_spots in (0, 1)}
    ok = max(fits, key=fits.get)[1] == 1 and max(fits.values()) >= FULL
    bad += not ok
    print(f"{'ok  ' if ok else 'FAIL'} Spinda, personality {personality:#x}: drawn (female, spots) {fits}", flush=True)
    nds.close()
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
