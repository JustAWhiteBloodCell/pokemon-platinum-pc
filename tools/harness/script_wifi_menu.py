"""Command 179 with no Wi-Fi profile (game-scripts.md, The link desks with no link), from the house state of
script_commands.py: the test-bed script after 73 rewritten to `179 0x8000` with 0x8000 set to 0x55 first and a cry
of 0x8000 after. B is pressed every 20 frames from frame 120, or from frame 400. Checked: the script waits at 179
until B (no cry before it), then goes on about 22 frames after the first B, with 0x8000 still 0x55.
About 1 min. usage: run.sh script_wifi_menu.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

KEPT = 0x55
SLACK = 40  # frames after the first B within which the script must go on


def ran(nds: Nds, first_b: int) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        patch = words(40, 0x8000, KEPT) + words(179, 0x8000) + words(76, 0x8000, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, s: log.append((frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(first_b + 200):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f >= first_b and f % 20 == 0:
            nds.hold("b")
        elif f >= first_b and f % 20 == 4:
            nds.hold()
        nds.run(1)
        if log:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return log[0] if log else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False
    for first_b in (120, 400):
        at, value = ran(nds, first_b)
        ok = at is not None and first_b < at <= first_b + SLACK and value == KEPT
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: B from frame {first_b}: cry at {at}, 0x8000 {value}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
