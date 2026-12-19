#!/usr/bin/env python3
"""Checks the engine's picture of the Pokédex's list page or entry page (docs/design/pokedex-screen.md) against the
game's. From a save state, the Pokédex is given (block 0 + 0x1328 + 0x31A); X and A open it, Down is pressed DOWNS
times, with ENTRY A opens that row's entry page, and the upper screen is taken 30 frames after. Every pixel of the engine's picture (dex_screen_view with the state's seen and caught
species and --cursor DOWNS) must equal the game's at 5 bits a colour, but for the boxes SKIP=X0,Y0,X1,Y1 (repeatable).
Two frames are rendered, so the game's 3D layer (the Pokémon's picture) shows. With SIZE (after ENTRY), a touch on (145, 22)
opens the size page's height check, and the screen is taken 130 frames after; SCALE=S:A,B,C,D first puts the
Pokémon's scale and y offset and the trainer's (zukan_data.narc members 6, 10, 5 and 9 as the entry page has loaded
them for a boy) in place of species S's own, for dex_screen_view --size with --scale A --offset B --trainer-scale C --trainer-offset D.
With CRY (after ENTRY), a touch on (106, 22) opens the cry page, and the screen is taken 150 frames after, for
dex_screen_view --cry. With FORMS (after ENTRY), the record's forms page byte (+0x318) is set, a touch on (188, 22)
opens the forms page, and the screen is taken 150 frames after, for dex_screen_view --forms. With WEIGHT (after SIZE), a touch on (190, 120) opens the weight check, and the screen is taken 200 frames after, the
seesaw settled; MASS=S:HG first weighs species S at HG hectograms (zukan_data.narc member 1 as the page has loaded
it), for dex_screen_view --weight with --mass HG.
DIFF.ppm, if given, shows the game's screen with
differing pixels in magenta; GAME=PATH.ppm, the game's screen as it is. SEEN=A,B,... and CAUGHT=A,B,... mark more species before;
NATIONAL sets the national flag (+0x31B); RECORD=OFF:V puts byte V at the record's OFF (both hex). With AREA (after ENTRY), a touch on (69, 22) opens the area page, and the
screen is taken on the first frame from 150 frames after on which the lit areas' layer (BG1) shows at BLEND=N
sixteenths (BLDALPHA's EVA; without BLEND, the first frame); the engine's picture is dex_screen_view --area with
--blend N. With MARKS, the frame is one where BG1 is off and EVA is N (2 or more: the markers' turn), and the engine's
picture has --marks 1. With BLINK, no picture is compared: from the first frame with BG1 on at EVA 0, 256 frames of
DISPCNT's BG1 bit, BLDALPHA's EVA and whether a semi-transparent sprite shows must follow pokedex-screen.md's blink
(PICTURE.ppm is not read). HOUR=N sets the game clock's hour (save section 0 + 0x24) before the Pokédex opens. With
--lists, prints the
caught and seen species for dex_screen_view and stops.

Prints the count and exits 1 if any differs. About 20 s, without the JIT.
usage: run.sh tools/harness/dexscreen_picture.py ROM STATE.dst (--lists | PICTURE.ppm DOWNS [ENTRY [AREA [BLEND=N] [MARKS] [BLINK] | SIZE [SCALE=S:A,B,C,D] [WEIGHT [MASS=S:HG]] | CRY | FORMS]] [DIFF.ppm] [GAME=...] [SKIP=...] [NATIONAL])
       [SEEN=...] [CAUGHT=...] [HOUR=N] [RECORD=OFF:V]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402

DEX = 0x0227F4D8  # the Pokédex's section in block 0
SAVE = 0x0227E1B0 - 0x14  # as script_period.py finds section 0
CAUGHT, SEEN, FORMS_PAGE, GIVEN, NATIONAL = 0x04, 0x44, 0x318, 0x31A, 0x31B
# Where the entry page has loaded zukan_data.narc members 6, 10, 5 and 9 for a boy (a u16 a species), found by
# searching RAM.
SIZE_VALUES = (0x022C4924, 0x022C412C, 0x022C4528, 0x022C3D30)
# Where the entry page has loaded member 1, the weights (a u32 a species).
WEIGHTS = 0x022C3558


def species(record: bytes, at: int) -> list[int]:
    return [s for s in range(1, 494) if record[at + (s - 1) // 8] >> (s - 1) % 8 & 1]


def main() -> int:
    rom, state = sys.argv[1], sys.argv[2]
    nds = Nds(rom, jit=False)
    nds.load(state)
    nds.run(2)
    for arg in sys.argv[3:]:
        for key, offsets in (("SEEN=", (SEEN,)), ("CAUGHT=", (SEEN, CAUGHT))):
            if arg.startswith(key):
                for s in map(int, arg[len(key):].split(",")):
                    for at in offsets:
                        a = DEX + at + (s - 1) // 8
                        nds.write(a, bytes([nds.u8(a) | 1 << (s - 1) % 8]))
        if arg.startswith("HOUR="):
            nds.w32(SAVE + 0x14 + nds.u32(SAVE + 0x2002C) + 0x24, int(arg[5:]))
    options = [a for a in sys.argv[3:] if not a.startswith(("SEEN=", "CAUGHT=", "HOUR=", "RECORD=")) and a != "NATIONAL"]
    if "NATIONAL" in sys.argv[3:]:
        nds.write(DEX + NATIONAL, b"\x01")
    if options[0] == "--lists":
        record = nds.read(DEX, 0x100)
        caught = species(record, CAUGHT)
        seen = [s for s in species(record, SEEN) if s not in caught]
        print("--caught", ",".join(map(str, caught)) or "0", "--seen", ",".join(map(str, seen)) or "0")
        nds.close()
        return 0
    blink = "BLINK" in options[2:]
    w, h, rgb = read_ppm(options[0]) if not blink else (0, 0, b"")
    downs = int(options[1])
    entry = "ENTRY" in options[2:]
    area = "AREA" in options[2:]
    size = "SIZE" in options[2:]
    scale = next((a[6:] for a in options[2:] if a.startswith("SCALE=")), None)
    weight = "WEIGHT" in options[2:]
    cry = "CRY" in options[2:]
    forms = "FORMS" in options[2:]
    mass = next((a[5:] for a in options[2:] if a.startswith("MASS=")), None)
    marks = "MARKS" in options[2:]
    blend = next((int(a[6:]) for a in options[2:] if a.startswith("BLEND=")), None)
    game = next((a[5:] for a in options[2:] if a.startswith("GAME=")), None)
    diff = next((a for a in options[2:] if not a.startswith(("SKIP=", "GAME=", "BLEND=", "SCALE=", "MASS="))
                 and a not in ("ENTRY", "AREA", "MARKS", "BLINK", "SIZE", "WEIGHT", "CRY", "FORMS")), None)
    skips = [tuple(int(v) for v in a[5:].split(",")) for a in options[2:] if a.startswith("SKIP=")]
    nds.write(DEX + GIVEN, b"\x01")
    for a in sys.argv[3:]:
        if a.startswith("RECORD="):
            at, value = (int(v, 16) for v in a[7:].split(":"))
            nds.write(DEX + at, bytes([value]))
    if forms:
        nds.write(DEX + FORMS_PAGE, b"\x01")
    nds.press("x", frames=4, release=40)
    nds.press("a", frames=4, release=200)
    for _ in range(downs):
        nds.press("down", frames=4, release=40)
    if entry:
        nds.press("a", frames=4, release=200)
    if size:
        if scale:
            number, values = scale.split(":")
            for at, value in zip(SIZE_VALUES, map(int, values.split(","))):
                nds.w16(at + 2 * int(number), value & 0xFFFF)
        nds.touch(145, 22)
        nds.run(4)
        nds.touch(None)
        nds.run(130)
        if weight:
            if mass:
                number, value = mass.split(":")
                nds.w32(WEIGHTS + 4 * int(number), int(value))
            nds.touch(190, 120)
            nds.run(4)
            nds.touch(None)
            nds.run(200)
        nds.run(2, render=2)  # every frame drawn, so the 3D layer (the two pictures) shows
    elif cry or forms:
        nds.touch(188 if forms else 106, 22)
        nds.run(4)
        nds.touch(None)
        nds.run(150)
        nds.run(2, render=2)  # every frame drawn, so the 3D layer (the Pokémon's picture) shows
    elif area:
        nds.touch(69, 22)
        nds.run(6)
        nds.touch(None)
        nds.run(150)
        if blink:
            return check_blink(nds)
        for i in range(200):
            # The registers as a frame starts are the ones it is drawn with.
            lit, eva = nds.u16(0x04000000) >> 9 & 1, nds.u16(0x04000052) & 0x1F
            nds.run(1, render=1)  # every frame drawn, so the 3D layer (the Pokémon's picture, a frame late) shows
            if i > 0 and (blend is None or (lit != marks and eva == blend)):
                break
        else:
            print("the", "markers" if marks else "lit areas", "never showed at", blend)
            return 1
    elif not size and not cry and not forms:
        nds.run(30, render=2)  # two frames: the 3D layer (the Pokémon's picture) shows a frame late
    top = bytearray(nds.screens()[:256 * 192 * 3])
    if game:
        Path(game).write_bytes(b"P6\n256 192\n255\n" + bytes(top))
    shown = differ = 0
    for y in range(h):
        for x in range(w):
            if any(x0 <= x < x1 and y0 <= y < y1 for x0, y0, x1, y1 in skips):
                continue
            ours, o = rgb[3 * (y * w + x):3 * (y * w + x) + 3], 3 * (y * 256 + x)
            shown += 1
            if any(a >> 3 != b >> 3 for a, b in zip(ours, top[o:o + 3])):
                differ += 1
                top[o:o + 3] = b"\xff\x00\xff"
    page = 'forms' if forms else 'cry' if cry else 'weight' if weight else 'size' if size else 'area' if area else 'entry' if entry else 'list'
    print(f"pokedex {page} page: {differ} of {shown} pixels differ")
    if diff:
        Path(diff).write_bytes(b"P6\n256 192\n255\n" + bytes(top))
    nds.close()
    return 1 if differ or not shown else 0


def check_blink(nds):
    def seen():
        # The registers and OAM as a frame starts are the ones it is drawn with.
        oam = nds.read(0x07000000, 128 * 8)
        marked = any(oam[i + 1] >> 2 & 3 == 1 and oam[i] < 192 for i in range(0, len(oam), 8))
        return nds.u16(0x04000000) >> 9 & 1 == 1, nds.u16(0x04000052) & 0x1F, marked
    for _ in range(200):
        if seen()[:2] == (True, 0):
            break
        nds.run(1)
    else:
        print("the blink never started a lit cycle")
        return 1
    wrong = 0
    for f in range(256):
        step, now = f // 2, seen()
        c, odd = step % 32, step // 32 % 2 == 1
        want = (not odd and c != 31, c if c <= 16 else 32 - c, odd and c != 0)
        if now != want:
            wrong += 1
            print(f"frame {f}: game {now}, model {want}")
        nds.run(1)
    print(f"pokedex area page blink: {wrong} of 256 frames differ")
    nds.close()
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
