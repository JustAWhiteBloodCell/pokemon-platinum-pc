"""The Villa's commands 760, 761, 762, 764, 781 and 807 (script-commands/700-799.md, The Villa), from the house state
of script_commands.py: the test-bed script after its 73 is rewritten to the case's commands and a cry of 0x8004, so the
cry's argument is the answer; frames are counted from the first command's handler. Checked, each from a fresh load:
- 762 gives the music playing now, a sequence number; after `761 v` it gives v (761 0x8004 puts it back);
- 760, 761 and 781 each go on a frame later (760 and 761) or in the same frame (781), the cry's frame telling;
- 764 gives 1 with A or B held as it runs, 0 with neither (a wait of 30 frames first, with the key held from frame 20);
- 807 shows the list 69 and 70 set up (10 rows, B cancels) and waits as 71 does: A gives row 0's value, down and A
  row 1's, nine downs and A row 9's (the list scrolls), B 0xFFFE.
usage: run.sh script_villa.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SCENE, PLAY, MUSIC, HELD, RECORD, LIST, WAIT = 760, 761, 762, 764, 781, 807, 3
CRY_OF = words(76, 0x8004, 0, 2)
CANCELLED = 0xFFFE
ROWS = 10
WIDTH = 18


def ran(nds: Nds, patch: bytes, first: int, presses=(), held=None, frames=200) -> tuple:
    """The cry's argument and its frame after `first`'s handler; `presses` are (frame after it, key), held 2 frames."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + CRY_OF)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, first): lambda a, n: log.setdefault("start", frame[0]),
             sc.CRY: lambda a, n: log.setdefault("cry", (frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        start = log.get("start")
        if start is not None:
            if held and f == start + 20:
                nds.hold(held)
            for at, key in presses:
                if f == start + at:
                    nds.hold(key)
                if f == start + at + 2:
                    nds.hold()
        nds.run(1)
        if "cry" in log:
            break
    nds.hold()
    for a in hooks:
        nds.hook("exec", a, None)
    if "cry" not in log or "start" not in log:
        return None, None
    return log["cry"][1], log["cry"][0] - log["start"]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {what}", flush=True)

    music, at = ran(nds, words(MUSIC, 0x8004), MUSIC)
    check(music is not None and 1000 <= music < 1300 and at == 0, f"762 gave {music}, the cry {at} frames after")
    other = music + 1
    back, _ = ran(nds, words(40, 0x8005, other, PLAY, 0x8005, MUSIC, 0x8004), PLAY)
    check(back == other, f"761 {other} then 762 gave {back}")
    for name, patch, first, want in (("760", words(SCENE), SCENE, 1), ("761", words(MUSIC, 0x8004, PLAY, 0x8004), PLAY, 1),
                                     ("781", words(RECORD, 3), RECORD, 0)):
        _, at = ran(nds, patch, first)
        check(at == want, f"{name}: the cry {at} frames after it, want {want}")
    for key, want in ((None, 0), ("a", 1), ("b", 1)):
        got, _ = ran(nds, words(WAIT, 30, 0x800C, HELD, 0x8004), WAIT, held=key)
        check(got == want, f"764 with {key or 'no key'} held gave {got}")
    head = struct.pack("<HBBBBH", 69, 1, 1, 0, 1, 0x8004)
    rows = b"".join(words(70, 0, 0xFF, 100 + k) for k in range(ROWS)) + words(LIST, WIDTH)
    downs = [(10 + 6 * k, "down") for k in range(ROWS - 1)]
    for presses, want in (([(20, "a")], 100), ([(10, "down"), (20, "a")], 101),
                          (downs + [(10 + 6 * (ROWS - 1) + 6, "a")], 100 + ROWS - 1), ([(20, "b")], CANCELLED)):
        got, _ = ran(nds, head + rows, LIST, presses)
        check(got == want, f"807 after {[k for _, k in presses][-3:]} gave {got}, want {want}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
