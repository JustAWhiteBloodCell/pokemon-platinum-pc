"""The pictures of the twelve species with forms (docs/design/battle-view.md, Forms): a wild battle of each is started by
command 292 from the test-bed script, and the routines that name a picture's archive and members (0x02075FB4) and read
its height (0x02076648) are given the species' last form for the front. Checked: the members named are the table's, and
with only the 3D layer drawn that picture, in those colours, stands at x 152 on the row its height (height_o.narc) and
rise give.

usage: run.sh view_battle_forms.py ROM   about 6 min"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import Nds  # noqa: E402

LEVEL, WILD_BATTLE, NAMES, HEIGHT = 5, 292, 0x02075FB4, 0x02076648
FRONT, BACK_FRONT, BACKS_FIRST, OTHER_ARCHIVE = 2, 0, 1, 117
# Species, its forms, form 0's back picture, the pictures' order; form 0's plain colours, a step a form, a step for shiny.
FORMS = ((386, 4, 0, BACK_FRONT, 154, 0, 1), (201, 28, 8, BACK_FRONT, 156, 0, 1), (351, 4, 64, BACKS_FIRST, 158, 1, 4),
         (412, 3, 72, BACK_FRONT, 166, 2, 1), (413, 3, 78, BACK_FRONT, 172, 2, 1), (422, 2, 84, BACKS_FIRST, 178, 2, 1),
         (423, 2, 88, BACKS_FIRST, 182, 2, 1), (421, 2, 92, BACKS_FIRST, 186, 1, 2), (493, 18, 96, BACK_FRONT, 190, 2, 1),
         (492, 2, 134, BACK_FRONT, 228, 2, 1), (479, 6, 138, BACK_FRONT, 232, 2, 1), (487, 2, 150, BACK_FRONT, 244, 2, 1))
LATER_FROM, LATER = 134, 2  # height_o.narc's members from Shaymin's pictures on
RECORD, RISE_AT, SIDE, SHEET = 0x59, 0x56, 80, 160
LEFT, TOP, FULL = 152, 11, 0.95  # a shadowed pixel may differ
READY = 900  # frames from the script's battle to the command menu
DISPCNT, LAYERS, ONLY_3D = 0x04000000, 0x1F00, 0x0100


def signed(v):
    return v - 256 if v > 127 else v


def front(files, picture, palette):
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
    files = {"pic": file("pokegra/pl_otherpoke.narc"), "height": file("pokegra/height_o.narc")}
    rises = file("poke_edit/pl_poke_data.narc").member(0)
    nds, bad = Nds(sys.argv[1], jit=False), 0
    for species, forms, picture0, order, colors0, by_form, by_shiny in FORMS:
        form, named, colours = forms - 1, [], []

        def on_names(_a, _n, species=species, form=form, named=named, colours=colours):
            """r0 where the names go, r1 the species, r2 its gender, r3 the side; shiny and the form on the stack."""
            if nds.register("r1") & 0xFFFF != species or nds.register("r3") & 0xFF != FRONT:
                return
            sp, to, back = nds.register("r13"), nds.register("r0"), nds.register("r14") & ~1
            nds.write(sp + 4, struct.pack("<I", form))
            colours.append(nds.u32(sp) & 1)

            def on_return(_a, _n):
                named[:] = named or [nds.u16(to + 2 * k) for k in range(3)]
                nds.hook("exec", back, None)

            nds.hook("exec", back, on_return)

        def on_height(_a, _n, species=species, form=form):
            """r0 the species, r1 its gender, r2 the side, r3 the form."""
            if nds.register("r0") & 0xFFFF == species and nds.register("r2") & 0xFF == FRONT:
                nds.set_register("r3", form)

        nds.hook("exec", NAMES, on_names)
        nds.hook("exec", HEIGHT, on_height)
        sc.patched(nds, sc.words(WILD_BATTLE, species, LEVEL))
        nds.run(READY)
        nds.hook("exec", NAMES, None)
        nds.hook("exec", HEIGHT, None)
        shiny = colours[0] if colours else 0
        picture = picture0 + (2 * form + 1 if order == BACK_FRONT else form + forms)
        palette = colors0 + by_form * form + by_shiny * shiny
        height = files["height"].member(picture + (LATER if picture >= LATER_FROM else 0))[0]
        row = TOP + height - signed(rises[RECORD * species + RISE_AT])
        pixel, pixels = shot(nds), front(files, picture, palette)
        fits = [(sum(0 <= top + y < 144 and pixel(LEFT + x, top + y) == c for x, y, c in pixels) / len(pixels), top)
                for top in range(-10, 70)]
        fit, top = max(fits)
        ok = named == [OTHER_ARCHIVE, picture, palette] and fit >= FULL and top == row
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'} species {species} form {form}: names {named}, the table {picture}, {palette}; "
              f"{fit:.2f} of the picture at row {top}, expected {row}", flush=True)
    nds.close()
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
