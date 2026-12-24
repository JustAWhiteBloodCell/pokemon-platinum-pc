"""The credits after 176's Hall of Fame (field-menus.md, The credits), from menu_fame.py's set-up: A held 2 frames in
every 30 from frame 900 through the Hall of Fame and the save, until music 0x4A2 starts the credits. From there the
credits run without a key to the reset. Logged: each pass of the credits' main (an exec hook on overlay 99's main,
0x021D1028), the lower screen's writes of DISPCNT, BLDY and BG3X (0x04000000, 0x04000054, 0x04000038) and the
upper engine's master brightness (0x0400106C), which FIN's screen uses once the screens swap. Each change is turned
into the number of passes before it. Checked against credits_screen.cpp's passes:
- a pass every 2 frames after the second: at least 98% of them (DeSmuME sometimes takes 3 or more);
- the scenes' first passes: 1857, 4817, 6027, 6964, 8006 and 8204 (DISPCNT), within one pass;
- each picture's BG3X at its first pass: -32 at 2322, -16 at 2723, ..., -30 at 6693;
- the fades in and out ending (BLDY 0 or 16) at the passes credits_screen.cpp uses, within one pass;
- FIN's fade in done at 8234 and its fade out from 10085, and the reset at about 10127.
With PICTURES (a folder), both screens at the passes in SHOTS as credits-PASS.ppm. These are the game's pictures:
they stay in build/. The state at the credits' start is saved to .harness/states/credits-start-interp.dst and used
when it is there. About 12 min; run it in the background. usage: run.sh menu_credits.py ROM [PICTURES]
"""
import bisect
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

MUSIC, MAIN, RESET = 0x02004550, 0x021D1028, 0x020C3EE4
DISPCNT, BG3X, BLDY, BRIGHT_SUB = 0x04000000, 0x04000038, 0x04000054, 0x0400106C
CREDITS_MUSIC = 0x4A2
STATE = ROOT / ".harness/states/credits-start-interp.dst"
SCENES = [1857, 4817, 6027, 6964, 8006, 8204]
PICTURES = {2322: -32, 2723: -16, 3124: -42, 3525: -8, 3926: -50, 4327: -40, 6392: -44, 6693: -30}
FADED_IN = [26, 1881, 2353, 4358, 4842, 6051, 6989]
FADED_OUT = [1855, 2290, 4696, 6025, 6962, 8005]
SHOTS = (146, 1654, 2071, 2490, 5233, 6486, 7023, 7850, 8087, 8327)
TOO_LONG = 26000


def reach_credits(nds, before=b"", state=STATE):
    """From the house, through the Hall of Fame and the save, to the frame music 0x4A2 starts; `before` is script run
    ahead of 176."""
    started = [False]

    def on_script(a, n):
        party = words(150, 387, 5, 0, 0x800C) + words(151, 390, 11) + words(150, 390, 7, 0, 0x800C)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, party + before + words(176) + words(2))

    def on_music(a, n):
        if nds.register("r1") == CREDITS_MUSIC:
            started[0] = True

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    nds.hook("exec", sc.handler(nds, 73), on_script)
    nds.hook("exec", MUSIC, on_music)
    nds.hold("a")
    for f in range(TOO_LONG):
        if f == 4:
            nds.hold()
        if f >= 900 and f % 30 == 0:
            nds.hold("a")
        if f >= 900 and f % 30 == 2:
            nds.hold()
        nds.run(1)
        if started[0]:
            nds.hold()
            nds.hook("exec", sc.handler(nds, 73), None)
            nds.hook("exec", MUSIC, None)
            nds.save(str(state))
            return
    raise SystemExit("the credits did not start")


def main():
    pictures = Path(sys.argv[2]) if len(sys.argv) > 2 and sys.argv[2] else None
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    if STATE.exists():
        nds.load(str(STATE))
    else:
        reach_credits(nds)
    frame, passes, reset = [0], [], [None]
    nds.hook("exec", MAIN, lambda a, n: passes.append(frame[0]))
    nds.hook("exec", RESET, lambda a, n: reset.__setitem__(0, reset[0] or frame[0]))
    nds.watch("write", DISPCNT, 4)
    nds.watch("write", BG3X, 4)
    nds.watch("write", BLDY, 2)
    nds.hits()
    changes, last, bright = [], {}, None
    for f in range(1, TOO_LONG):
        frame[0] = f
        shot = pictures is not None and len(passes) + 1 in SHOTS and (not passes or passes[-1] != f - 1)
        nds.run(1, render=2 if shot else 0)
        if shot:
            pictures.mkdir(parents=True, exist_ok=True)
            (pictures / f"credits-{len(passes)}.ppm").write_bytes(b"P6\n256 384\n255\n" + bytes(nds.screens()))
        for h in nds.hits():
            key = (h.addr, h.value & 0xFFFF)
            if last.get(h.addr) != key[1]:
                changes.append((f, h.addr, key[1]))
                last[h.addr] = key[1]
        b = nds.u16(BRIGHT_SUB)
        if b != bright:
            changes.append((f, BRIGHT_SUB, b))
            bright = b
        if reset[0] is not None:
            break

    def pass_of(f):
        return bisect.bisect_right(passes, f)

    def at(addr, value=None):
        return [pass_of(f) for f, a, v in changes if a == addr and (value is None or v == value)]

    def near(p, seen):
        return any(abs(p - s) <= 1 for s in seen)

    def check(what, ok):
        print(("ok   " if ok else "FAIL ") + what)
        return ok

    gaps = [b - a for a, b in zip(passes[1:], passes[2:])]
    bg3x = {pass_of(f): v for f, a, v in changes if a == BG3X}
    fin = [(pass_of(f), v & 0x1F) for f, a, v in changes if a == BRIGHT_SUB and pass_of(f) >= SCENES[-1]]
    shown = next((p for p, v in fin if v == 0), None)
    leaving = next((p for p, v in fin if shown is not None and p > shown and v != 0), None)
    print("passes", len(passes), "reset at pass", pass_of(reset[0] or frame[0]))
    fine = [
        check("a pass every 2 frames after the second, 98% of them", gaps.count(2) >= 0.98 * len(gaps)),
        check(f"scenes from passes {SCENES}", all(near(p, at(DISPCNT)) for p in SCENES)),
        check("each picture's BG3X at its first pass",
              all(any(abs(p - q) <= 1 and v == (x * 256) & 0xFFFF for q, v in bg3x.items())
                  for p, x in PICTURES.items())),
        check(f"faded in at {FADED_IN}", all(near(p, at(BLDY, 0)) for p in FADED_IN)),
        check(f"faded out at {FADED_OUT}", all(near(p, at(BLDY, 16)) for p in FADED_OUT)),
        check(f"FIN shown at 8234 (seen {shown}), its fade out from 10085 (seen {leaving})",
              shown is not None and abs(shown - 8234) <= 1 and leaving is not None and abs(leaving - 10085) <= 2),
        check("the reset at about pass 10127", abs(pass_of(reset[0] or frame[0]) - 10127) <= 3),
    ]
    print("all ok" if all(fine) else "some checks failed")


if __name__ == "__main__":
    main()
