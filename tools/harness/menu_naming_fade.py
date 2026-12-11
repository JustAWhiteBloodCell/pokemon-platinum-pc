"""Command 187's screen: its fades and when it first takes keys (script-commands/100-199.md, Command 187), from the
house state of script_commands.py, as script_naming.py: the test-bed script's 73 is followed by `150 175 5 0 0x800C`
(a gift in slot 0), `187 0 0x800C`, then a cry of 0x800C and 2. Frames are counted from the state's load; 187 runs
on frame 4.
- Fades: both engines' master brightness (0x0400006C, 0x0400106C) is read after each frame, with START on 160 and A
  on 180 (OK). Checked: both are 15 sixteenths toward black after frame 29 and a sixteenth lighter every 2 frames, 0
  after 59; after OK the top screen's engine (B while the screen is up) darkens a sixteenth every 2 frames from 1
  after 183 to 16 after 213, then the bottom one's (A) from 1 after 217 to 16 after 247; the script goes on (the cry)
  on 307.
- Keys: A held for 4 frames from frame F, then A on 200, START on 220 and A on 240. The first A that the screen
  takes only shows the cursor, so the A on 200 types a letter (the cry's answer 0) only if the A from F was taken.
  Checked: F 73 (its last held frame 76) is not taken and F 74 is, so the screen first reads keys on frame 77, 73
  frames after 187.
About 1 minute. usage: run.sh menu_naming_fade.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BRIGHTNESS = (0x0400006C, 0x0400106C)  # engines A and B
BLACK = 0x8010                         # darken mode, 16 sixteenths
FRAMES = 400


def ran(nds: Nds, plan: dict[int, str], log: dict | None = None) -> tuple | None:
    """Runs the case with `plan` (frame: key held for 4 frames); returns the cry's (frame, answer)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(150, 175, 5, 0, 0x800C, 187, 0, 0x800C, 76, 0x800C, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, s: got.setdefault("cry", (frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f in plan:
            nds.hold(plan[f])
        elif f - 4 in plan:
            nds.hold()
        nds.run(1)
        if log is not None:
            log[f] = tuple(nds.u16(a) for a in BRIGHTNESS)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got.get("cry")


def level(v: int) -> int:
    return v & 0x1F if v & 0x8000 else 0


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    log = {}
    cry = ran(nds, {160: "start", 180: "a"}, log)
    a = {f: level(v[0]) for f, v in log.items()}
    b = {f: level(v[1]) for f, v in log.items()}
    fade_in = [a.get(f) for f in range(29, 61)]
    want_in = [max(0, 15 - (f - 29) // 2) for f in range(29, 61)]
    check("fade in", fade_in == want_in and all(b.get(f) == a.get(f) for f in range(29, 61)), fade_in)
    top = [b.get(f) for f in range(182, 216)]
    bottom = [a.get(f) for f in range(182, 250)]
    want_top = [0] + [min(16, (f - 183) // 2 + 1) for f in range(183, 216)]
    want_bottom = [0 if f < 217 else min(16, (f - 217) // 2 + 1) for f in range(182, 250)]
    check("fade out", top == want_top and bottom == want_bottom, {"top": top, "bottom": bottom})
    check("goes on", cry == (307, 1), cry)
    late, taken = (ran(nds, {first: "a", 200: "a", 220: "start", 240: "a"}) for first in (73, 74))
    check("keys from frame 77", late is not None and late[1] == 1 and taken is not None and taken[1] == 0,
          {"A from 73": late, "A from 74": taken})
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
