#!/usr/bin/env python3
"""Two commands of the Contest Hall's script (script-commands/200-299.md, The Contest Hall; 100-199.md, Command 188),
from the house state of script_commands.py: the test-bed script after its 73 is rewritten to the case's commands and a
cry. Checked, each from a fresh load:
- `40 0x8004 N` then `255 0x8004 S` for (N, S) = (4, 1), (7, 1) and (4, 0): the runs are the same but for the
  number and the slot, so main RAM is compared between them. Where (4, 1) holds one character then 0xFFFF, (7, 1) holds
  that character + 3 (one digit: the number is the first operand, a value); one such place is not so in (4, 0), which
  holds the digit in another slot (the slot is the second operand). The places and the character are printed;
- `188 6 1 20 0` then `189`: the cry comes, and the top screen is then black, as after `188 6 1 0 0` (kind 0, a fade
  out); the frames from 188 to the cry are printed for both.
About 1 min. usage: run.sh script_contest_words.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

CRY_OF = words(76, 0x8004, 0, 2)
MAIN, END = 0x02000000, 0xFFFF
VARIABLE, SET_NUMBER = 0x8004, 40
DARK, BLACK_SHARE = 16, 0.95  # an RGB channel below DARK; the share of the top screen's pixels that must be so


def ran(nds: Nds, patch: bytes, first: int, frames: int = 400) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], {}

    def on73(addr, size):
        if "patched" not in log:
            log["patched"] = frame[0]
            nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + CRY_OF)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, first): lambda a, n: log.setdefault("start", frame[0]),
             sc.CRY: lambda a, n: log.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in log:
            nds.run(2, render=2)
            log["screens"] = nds.screens()
            log["after"] = bytes(nds.region("main"))
            break
    nds.hold()
    for a in hooks:
        nds.hook("exec", a, None)
    return log


def digits_at(four: bytes, seven: bytes) -> list[tuple[int, int]]:
    """Places where `four` holds a character then 0xFFFF and `seven` that character + 3 then 0xFFFF."""
    out = []
    for at in range(0, len(four) - 4, 2):
        c = int.from_bytes(four[at:at + 2], "little")
        if int.from_bytes(four[at + 2:at + 4], "little") == END and c != END \
                and int.from_bytes(seven[at:at + 2], "little") == c + 3 \
                and int.from_bytes(seven[at + 2:at + 4], "little") == END:
            out.append((MAIN + at, c))
    return out


def black(screens: bytes) -> float:
    top = screens[:len(screens) // 2]
    pixels = len(top) // 3
    return sum(1 for p in range(pixels) if max(top[3 * p:3 * p + 3]) < DARK) / pixels


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {what}", flush=True)

    runs = {k: ran(nds, words(SET_NUMBER, VARIABLE, k[0], 255, VARIABLE, k[1]), 255) for k in ((4, 1), (7, 1), (4, 0))}
    check(all("cry" in r for r in runs.values()), "the three runs of 255 reach the cry")
    if failed:
        return 1
    one = digits_at(runs[(4, 1)]["after"], runs[(7, 1)]["after"])
    copies = {a for a, _ in digits_at(runs[(4, 0)]["after"], runs[(7, 1)]["after"])}  # not the slot's own
    slot = [(a, c) for a, c in one if a not in copies]
    check(len(slot) == 1, f"4 and 7 give one character + 3 at {[(hex(a), hex(c)) for a, c in one]}, of which "
          f"{[hex(a) for a, _ in slot]} only with slot 1")
    for kind in (20, 0):
        log = ran(nds, words(188, 6, 1, kind, 0, 189), 188)
        share = black(log["screens"]) if "cry" in log else 0.0
        frames = log["cry"] - log["start"] if "cry" in log and "start" in log else None
        check(share >= BLACK_SHARE, f"188 kind {kind}: the cry {frames} frames after 188, top screen {share:.0%} black")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
