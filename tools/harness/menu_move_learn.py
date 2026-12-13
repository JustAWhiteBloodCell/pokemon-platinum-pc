"""The move-learning screen 548 opens (field-menus.md, The move-learning screen), from script_teach_move.py's set-up: a
level-5 Turtwig given, `548 slot 14` (Swords Dance), `549 0x8001`, a cry and 2. Frames are counted from 548's handler.
A is held for 2 frames at each of KEYS: +60 picks Swords Dance, +140 comes while its question prints, +200 answers
YES, +240 and +280 come while "learned" prints, +320 answers its page wait. Logged each frame: both engines' master
brightness (0x0400006C, 0x0400106C) and sound effects (0x02005748, r0). Checked:
- the field shows until +6; black (16) from +7, then 13, 10, 8, 5, 2, 0 at +36 to +46, every 2 frames;
- the sounds are 0x5DD at +60 (the pick), 0x5DC at +200 (YES) and at +320 (the page wait), and nothing else: a
  press while letters print plays nothing;
- after +320 the brightness goes 2, 5, 7, 10, 13, 16 from +328, every 2 frames, and the script goes on at +348.
With PICTURES (a folder), both screens each frame the picture changes, as FRAME.ppm (256 x 384), for pt_menu --learn
to be compared with. These are the game's pictures: they stay outside the repository. About 10 s. usage: run.sh
menu_move_learn.py ROM [PICTURES]
"""
import hashlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_teach_move as tm  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PLAY_SOUND = 0x02005748
BRIGHT_MAIN, BRIGHT_SUB = 0x0400006C, 0x0400106C
KEYS, PRESS_FOR, FRAMES = [60, 140, 200, 240, 280, 320], 2, 520
PICK, ANSWER = 0x5DD, 0x5DC
SOUNDS = [(60, PICK), (200, ANSWER), (320, ANSWER)]
BLACK_AT, FADE_IN_AT, FADE_EVERY = 7, 36, 2
FADE_IN = [13, 10, 8, 5, 2, 0]
FADE_OUT_AT, FADE_OUT = 328, [2, 5, 7, 10, 13, 16]
GOES_ON = 348


def level(word: int) -> int:
    """The darkening steps of a master brightness word, 0 when it does not darken."""
    return word & 0x1F if word >> 14 == 2 else 0


def ran(nds: Nds, pictures: Path | None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"sounds": [], "bright": []}
    t = lambda: frame[0] - got["548"] if "548" in got else None

    def on73(addr, size):
        if "slot" in got:
            return
        got["slot"] = nds.u32(tm.BLOCK0 + tm.PARTY_COUNT)
        script = words(150, tm.TURTWIG, 5, 0, 0x800C) + words(548, got["slot"], tm.SWORDS_DANCE) + words(549, 0x8001)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script + words(76, 0x8001, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 548): lambda a, n: got.setdefault("548", frame[0]),
             PLAY_SOUND: lambda a, s: t() is not None and got["sounds"].append((t(), nds.register("r0"))),
             sc.CRY: lambda a, s: got.setdefault("cry", t())}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    last_bright, last_picture = None, None
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        now = t()
        if now is not None:
            nds.hold(*(["a"] if any(0 <= now - k < PRESS_FOR for k in KEYS) else []))
        nds.run(1, render=2 if pictures and now is not None else 0)
        if now is None:
            continue
        b = (level(nds.u16(BRIGHT_MAIN)), level(nds.u16(BRIGHT_SUB)))
        if b != last_bright:
            got["bright"].append((now, *b))
            last_bright = b
        if pictures:
            screens = bytes(nds.screens())
            h = hashlib.md5(screens).hexdigest()
            if h != last_picture:
                last_picture = h
                (pictures / f"{now:04d}.ppm").write_bytes(b"P6\n256 384\n255\n" + screens[:256 * 384 * 3])
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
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
    fade_in = [(BLACK_AT, 16, 16)] + [(FADE_IN_AT + FADE_EVERY * i, v, v) for i, v in enumerate(FADE_IN)]
    check("black from +7, faded in from +36 to +46", [b for b in bright if BLACK_AT <= b[0] <= FADE_IN_AT + 10] == fade_in,
          bright[:8])
    check("0x5DD at the pick, 0x5DC at YES and at the page wait, no other sound", got["sounds"] == SOUNDS,
          got["sounds"])
    fade_out = [(FADE_OUT_AT + FADE_EVERY * i, v, v) for i, v in enumerate(FADE_OUT)]
    check("faded to black from +328, the script goes on at +348",
          [b for b in bright if b[0] > KEYS[-1]] == fade_out and got.get("cry") == GOES_ON, (bright[-6:], got.get("cry")))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
