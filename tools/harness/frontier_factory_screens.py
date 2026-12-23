"""The Battle Factory's rental (95) and swap (98) screens' keys (frontier-factory.md, The screens): each case presses
keys on the open screen and checks the answers the game writes to W + 0x4DC on close. The rental screen is reached
as in frontier_factory_cases.py, by the scene's own script; the swap screen by overwriting its first 103 with
103 19, 93 0, 99 (the rentals 5, 0, 2), 102, 103 14, 100 and 98. A key is pressed for 4 frames, then 20 run; `wN`
runs N frames, for the screen's slides between sides.
About 3 min. usage: run.sh frontier_factory_screens.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import frontier_factory_cases as fc  # noqa: E402
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

RENTAL, SWAP, TAKE, SWAP_FROM, NEW_SET, NEXT_FOE = 95, 98, 99, 101, 102, 100
WORK_AT = 0x02233BAC  # a Factory routine whose r0 is the work block W
PICKS = 0x4DC
TAKEN_FIRST = (5, 0, 2)

CASES = [
    # The rental: A opens a ball's menu, its second row rents; three taken, YES.
    (RENTAL, "w60,a,down,a,right,right,a,down,a,right,a,down,a,w80,w80,a,w80", (0, 2, 3, 0, 0, 0)),
    # NO at the confirm keeps the screen open: no answers yet.
    (RENTAL, "w60,a,down,a,right,right,a,down,a,right,a,down,a,w80,w80,down,a,w80", (0, 0, 0, 0, 0, 0)),
    # The swap: the player's third for the foe's third; the second for the first; B then YES cancels.
    (SWAP, "w60,right,right,a,down,a,w80,w80,w80,right,right,a,w20,a,w80", (2, 2, 0, 0, 0, 0)),
    (SWAP, "w60,right,a,down,a,w80,w80,w80,a,w20,a,w80", (1, 0, 0, 0, 0, 0)),
    (SWAP, "w60,b,w60,a,w60", (0xFF, 0xFF, 0, 0, 0, 0)),
]


def opened(nds: Nds, at: dict, screen: int) -> int:
    """Runs from the house to the screen open and settled; W's address."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"on": False, "done": False, "frame": 0}

    def on73(addr, size):
        if got["on"]:
            return
        got["on"] = True
        for v in (0x40B8, 0x40B9, 0x4003):
            nds.w16(sc.variable(v), 0)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(504, fc.SCENE) + bytes([fc.FACTORY]) + words(fc.END))

    def on103(addr, size):
        if got["done"] or screen != SWAP:
            return
        got["done"] = True
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == fc.CASE)
        nds.write(pc - 2, words(fc.CASE) + bytes([19, 0, 0]) + words(0x8007, 93, 0, TAKE, NEW_SET, fc.CASE)
                  + bytes([14, 0, 0]) + words(0x8007, NEXT_FOE, SWAP, SWAP_FROM, NEW_SET, fc.END, 1))

    def on_work(addr, size):
        got.setdefault("w", nds.register("r0"))

    def on_take(addr, size):
        nds.write(got["w"] + PICKS, struct.pack("<3H", *TAKEN_FIRST))

    def on_screen(addr, size):
        got.setdefault("open", got["frame"])

    hooks = {sc.handler(nds, 73): on73, at[fc.CASE]: on103, WORK_AT: on_work, at[TAKE]: on_take, at[screen]: on_screen}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    for f in range(3000):
        got["frame"] = f
        # The rental is reached through the counter's talk: A every 30 frames until it opens.
        if "open" not in got and (f < 4 or (screen == RENTAL and f % 30 < 3)):
            nds.hold("a")
        else:
            nds.hold()
        nds.run(1)
        if "open" in got and f > got["open"] + 150:
            break
    nds.hold()
    for a in hooks:
        nds.hook("exec", a, None)
    if "open" not in got:
        raise RuntimeError(f"{screen} did not open")
    return got["w"]


def main() -> int:
    at = {k: a for a, k in ff.handlers(Path(sys.argv[1]).read_bytes()).items()}
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for screen, keys, want in CASES:
        w = opened(nds, at, screen)
        for k in keys.split(","):
            if k.startswith("w"):
                nds.run(int(k[1:]))
            else:
                nds.press(k)
                nds.run(20)
        got = struct.unpack("<6H", nds.read(w + PICKS, 12))
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {screen} {keys}: {[hex(v) for v in got]}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
