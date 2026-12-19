"""The Pokétch's paging and pedometer (docs/design/poketch.md, Harness checks a and c), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after it is rewritten to 305 (give the Pokétch)
and 307 for apps 1, 3 and 4, or for the steps to 305, 307 3 and field_trigger.py's warp next to Iron Island's lift
trigger, zone 291 (11, 23), which runs 604 while variable 0x4000 is 0. Save section 5 is read at RAM 0x0227F310:
+2 the app shown, +0x24 the steps. Checked:
- a. with apps 0, 1, 3 and 4 held, touching the lower side button (240, 122) five times shows 1, 3, 4, 0, 1 and the
  upper one (240, 70) 4, 3, 1, 0, 4: the lower button is next, the upper previous;
- c. with app 3 held: from (11, 22) one step down onto the trigger, the variable 1, counts 1; the same step with the
  variable 0 runs 604 and counts 0; from (11, 20) three steps down, the variable 1, count 3.
About 1 min. usage: run.sh poketch_checks.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_trigger as ft  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SECTION5 = 0x0227F310
SHOWN, STEPS = 2, 0x24
BUTTON_X, UPPER_Y, LOWER_Y = 240, 70, 122
TOUCH_FRAMES, SETTLE_FRAMES = 6, 120
STEP_FRAMES = 16  # one tile's walk


def scripted(nds: Nds, patch: bytes, until_cry: bool) -> list:
    """Runs the test-bed script with `patch` after its 73; returns the hooks' list to clear."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    cried = []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + (words(76, 25, 0, 2) if until_cry else words(2)))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", sc.CRY, lambda a, n: cried.append(1))
    nds.hold("a")
    f = 0
    while f < (1200 if until_cry else 204) and not (until_cry and cried):
        if f == 4:
            nds.hold()
        nds.run(1)
        f += 1
    nds.run(60)
    nds.hook("exec", sc.handler(nds, 73), None)
    nds.hook("exec", sc.CRY, None)
    return cried


def paged(nds: Nds, y: int) -> list[int]:
    scripted(nds, words(305) + words(307, 1) + words(307, 3) + words(307, 4), until_cry=False)
    shown = []
    for _ in range(5):
        nds.touch(BUTTON_X, y)
        nds.run(TOUCH_FRAMES)
        nds.touch(None)
        nds.run(SETTLE_FRAMES)
        shown.append(nds.u8(SECTION5 + SHOWN))
    return shown


def stepped(nds: Nds, value: int, start_z: int, tiles: int) -> tuple[int, int]:
    """The steps counted and 604's runs, walking `tiles` down from (11, start_z) with the variable at `value`."""
    scripted(nds, words(305) + words(307, 3) + words(190, ft.ZONE, 0, ft.X, start_z, 1), until_cry=True)
    nds.write(ft.variable_at(ft.VARIABLE), value.to_bytes(2, "little"))
    rides = []
    nds.hook("exec", sc.handler(nds, ft.RIDE), lambda a, n: rides.append(1))
    before = nds.u32(SECTION5 + STEPS)
    nds.hold("down")
    nds.run(STEP_FRAMES * tiles)
    nds.hold()
    nds.run(60)
    nds.hook("exec", sc.handler(nds, ft.RIDE), None)
    return nds.u32(SECTION5 + STEPS) - before, len(rides)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    checks = [
        ("a: lower button", paged(nds, LOWER_Y), [1, 3, 4, 0, 1]),
        ("a: upper button", paged(nds, UPPER_Y), [4, 3, 1, 0, 4]),
        ("c: onto the trigger, off", stepped(nds, 1, ft.Z - 1, 1), (1, 0)),
        ("c: onto the trigger, on", stepped(nds, 0, ft.Z - 1, 1), (0, 1)),
        ("c: three plain steps", stepped(nds, 1, ft.Z - 3, 3), (3, 0)),
    ]
    failed = 0
    for name, got, want in checks:
        failed += got != want
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
