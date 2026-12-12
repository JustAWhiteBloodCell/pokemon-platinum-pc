"""The hatch scene 428 opens (field-menus.md, The hatch scene), from script_hatch.py's set-up: the house state, the
test-bed script rewritten to `151 387 11`, 428, `40 0x4080 1` and 2, and the egg's counter set to 0 as 428 starts.
Frames are counted from 428's handler. From frame +500, B is held for 2 frames every 30. Logged each frame: both
engines' master brightness (0x0400006C, 0x0400106C), the main engine's place (POWCNT1 bit 15, 1 for the upper
screen) and its layers (DISPCNT bits 8-12); sound effects (0x02005748, r0) and cries. Checked:
- the main engine is on the upper screen, and its brightness goes from black (16) to 0 from +29 to +41 in 6 steps
  of 2 frames: 16, 13, 10, 8, 5, 2, 0;
- sound 0x714 at +97, +123, +159 and +211 (the shakes), 0x707 at +273 (the hatch), the species' cry at +424;
- the main engine's layer 1 (the message window) off from +261 to +337, before the answer;
- the first B that is heard plays 0x5DC (the list's NO); the brightness goes to black 8 frames later in 6 steps of 2
  frames (2, 5, 7, 10, 13, 16), and the script goes on after it with the egg hatched.
With PICTURES (a folder), the upper screen at the frames in SHOTS, as hatch-FRAME.ppm, and at the B's frame + 1 as
hatch-list.ppm. These are the game's pictures: they stay in build/. About 1 min. usage: run.sh menu_hatch.py ROM
[PICTURES]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_hatch as sh  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PLAY_SOUND = 0x02005748
BRIGHT_MAIN, BRIGHT_SUB, POWCNT1, DISPCNT = 0x0400006C, 0x0400106C, 0x04000304, 0x04000000
BLACK = 0x8010  # master brightness: down, 16
FRAMES, PRESS_FROM, PRESS_EVERY, PRESS_FOR = 1200, 500, 30, 2
SHAKE, HATCHED, NO = 0x714, 0x707, 0x5DC
SHAKES, HATCH_AT, CRY_AT = [97, 123, 159, 211], 273, 424
FADE_IN_AT, FADE_STEPS, FADE_EVERY = 29, 6, 2
FADE_IN = [16, 13, 10, 8, 5, 2, 0]
FADE_OUT = [2, 5, 7, 10, 13, 16]
FADE_OUT_AFTER = 8
WINDOW_OFF, WINDOW_ON = 261, 337
WINDOW_LAYER = 1 << 9
SHOTS = [60, 200, 300, 400, 600]


def level(word: int) -> int:
    """The darkening steps of a master brightness word, 0 when it does not darken."""
    return word & 0x1F if word >> 14 == 2 else 0


def ran(nds: Nds, pictures: Path | None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"sounds": [], "cries": [], "bright": [], "layers": [], "top": set()}
    at, frame, done = [None], [0], []
    t = lambda: frame[0] - at[0] if at[0] is not None else None

    def on73(addr, size):
        if not done:
            done.append(1)
            script = words(151, sh.SPECIES, 11, sh.HATCH, sh.SET_VARIABLE, 0x4080, 1, 2)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    def on428(addr, size):
        if at[0] is None:
            at[0] = frame[0]
            place, raw, a = sh.section(nds, "A")
            raw[a + sh.FRIENDSHIP] = 0
            halves = list(struct.unpack("<64H", raw))
            check = sum(halves) & 0xFFFF
            nds.write(place + 6, struct.pack("<H", check))
            nds.write(place + 8, struct.pack("<64H", *sh.bt.crypt(halves, check)))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, sh.HATCH): on428,
             sc.handler(nds, sh.SET_VARIABLE): lambda a, s: got.setdefault("next", t()),
             PLAY_SOUND: lambda a, s: t() is not None and got["sounds"].append((t(), nds.register("r0"))),
             sc.CRY: lambda a, s: t() is not None and got["cries"].append((t(), nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    last = None
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        now = t()
        if now is not None and now >= PRESS_FROM:
            nds.hold(*(["b"] if (now - PRESS_FROM) % PRESS_EVERY < PRESS_FOR else []))
        no = next((s for s, v in got["sounds"] if v == NO), None)
        shot = pictures and now is not None and (now in SHOTS or (no is not None and now == no + 1))
        # The frame before a picture is rendered too: the first rendered after unrendered ones can show an old one.
        warm = pictures and now is not None and now + 1 in SHOTS
        nds.run(1, render=2 if shot or warm else 0)
        if shot:
            name = f"hatch-{now:04d}.ppm" if now in SHOTS else "hatch-list.ppm"
            (pictures / name).write_bytes(b"P6\n256 192\n255\n" + bytes(nds.screens()[:256 * 192 * 3]))
        if now is not None:
            got["top"].add(nds.u16(POWCNT1) >> 15)
            b = (level(nds.u16(BRIGHT_MAIN)), level(nds.u16(BRIGHT_SUB)))
            if b != last:
                got["bright"].append((now, *b))
                last = b
            got["layers"].append((now, nds.u32(DISPCNT) & WINDOW_LAYER != 0))
    for a in hooks:
        nds.hook("exec", a, None)
    got["slot0"] = sh.slot0(nds)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    pictures = Path(sys.argv[2]) if len(sys.argv) > 2 else None
    if pictures:
        pictures.mkdir(parents=True, exist_ok=True)
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    got = ran(nds, pictures)
    bright = got["bright"]
    fade_in = [(FADE_IN_AT + FADE_EVERY * i, v, v) for i, v in enumerate(FADE_IN)]
    check("on the upper screen, faded in from black from +29 to +41", got["top"] == {1}
          and [b for b in bright if FADE_IN_AT <= b[0] <= FADE_IN_AT + FADE_EVERY * FADE_STEPS] == fade_in, bright)
    shakes = [s for s, v in got["sounds"] if v == SHAKE]
    hatched = [s for s, v in got["sounds"] if v == HATCHED]
    check("0x714 at the four shakes, 0x707 at the hatch, the cry", shakes == SHAKES and hatched == [HATCH_AT]
          and got["cries"] == [(CRY_AT, sh.SPECIES)], (got["sounds"], got["cries"]))
    no = next((s for s, v in got["sounds"] if v == NO), None)
    off = [n for n, on in got["layers"] if not on and FADE_IN_AT <= n < (no or FRAMES)]
    check("the message window off from +261 to +337", off == list(range(WINDOW_OFF, WINDOW_ON)), off[:3] + off[-3:])
    fade_out = [(no + FADE_OUT_AFTER + FADE_EVERY * i, v, v) for i, v in enumerate(FADE_OUT)] if no else []
    check("B heard as NO, then faded to black and the script goes on, hatched", no is not None
          and [b for b in bright if no and b[0] > no][:FADE_STEPS] == fade_out and got.get("next", 0) > no
          and got["slot0"]["egg"] == 0, (no, bright[-8:], got.get("next")))
    print("NO at", no, "next at", got.get("next"))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
