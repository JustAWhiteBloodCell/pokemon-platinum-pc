"""Command 618 (script-commands/600-699.md), a person blinking, from the house state of script_commands.py: the
test-bed script after 73 is rewritten to `618 0 N T` and a cry, and the test-bed person's flag word (her record +
0; bit 0x200 hides her, script_person_bit.py) is read each frame. Checked, each from a fresh load, for (N, T) of
(3, 4), (0, 2), (5, 0) and (2, 7), with P = 2 (T + 1): she is shown from 618's frame, and her bit changes P + 1 frames
after it and every P frames after that, N times, so she stays hidden after an odd N and shown after an even one;
the cry (the script going on) comes (N + 1) P - 1 frames after 618's frame.
About 1 min. usage: run.sh script_person_blink.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLINK, CRY = 618, 76
HIDDEN = 0x200
FRAMES = 120


def ran(nds: Nds, n: int, t: int) -> tuple[int, int | None, str]:
    """73's frame, the cry's frame, and her hidden bit each frame from 73's ('#' hidden, '.' shown)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(a, size):
        got.setdefault("73", frame[0])
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(BLINK, 0, n, t) + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, s: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    bits = []
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "73" in got:
            bits.append("#" if nds.u32(sc.HER_RECORD) & HIDDEN else ".")
    for a in hooks:
        nds.hook("exec", a, None)
    return got["73"], got.get("cry"), "".join(bits)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False
    for n, t in ((3, 4), (0, 2), (5, 0), (2, 7)):
        at, cry, bits = ran(nds, n, t)
        p = 2 * (t + 1)
        want = "".join("#" if sum(1 for k in range(1, n + 1) if i >= k * p + 1) % 2 else "." for i in range(len(bits)))
        ok = bits == want and cry is not None and cry - at == (n + 1) * p - 1
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: N {n} T {t}: cry {cry - at if cry else None} frames on; {bits[:60]}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
