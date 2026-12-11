"""Commands 180 and 181, the starter screen (script-commands/100-199.md, Commands 180 and 181), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `180`, `181`, a cry of 0x4030
(76 0x4030 0) and 2. From frame 100 A is pressed for 4 frames in every 40 until the cry, which takes the screen to
its close with the cursor on the first case. As the screen closes it maps its cursor to a species with the routine
PICK (the explainer's pointer, overlay 78); the case sets that routine's argument, r0, to `cursor`. Checked, each
from a fresh load:
- with no press the cry does not come in 600 frames: 180 waits while the screen is open;
- as found (r0 0) the cry is 387; with r0 set to 1, 390; to 2, 393: 181 writes the pick's species to 0x4030;
- 180 runs once.
About 2 min. usage: run.sh script_starter.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PICK = 0x021D291C


def ran(nds: Nds, press: bool, cursor: int | None = None, frames: int = 2400) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"180": []}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(180, 181, 76, 0x4030, 0, 2))

    def onpick(addr, size):
        got["was"] = nds.register("r0")
        if cursor is not None:
            nds.set_register("r0", cursor)

    hooks = {PICK: onpick, sc.handler(nds, 73): on73, sc.handler(nds, 180): lambda a, n: got["180"].append(frame[0]),
             sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        if press and f >= 100:
            nds.hold("a") if (f - 100) % 40 < 4 else nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    nds.hold()
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    g = ran(nds, False, frames=600)
    check("no press: 180 waits", "cry" not in g and len(g["180"]) == 1, g)
    for cursor, species in ((None, 387), (1, 390), (2, 393)):
        g = ran(nds, True, cursor)
        check(f"cursor {cursor}: {species}", g.get("cry", (0, 0))[1] == species and g.get("was") == 0
              and len(g["180"]) == 1, g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
