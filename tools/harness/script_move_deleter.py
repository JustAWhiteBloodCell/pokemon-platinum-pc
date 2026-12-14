"""Commands 454-459, Canalave City's move deleter (script-commands/400-499.md, Commands 454-459), from the house state
of script_commands.py: as the test-bed script's 73 starts, the field generator is pinned and the script after 73
rewritten to a gift (150) of a Turtwig at level 22, then one of:
- `456 0x8000 0` and a cry of 0x8000: the count of known moves;
- `458 0x8000 0 s` and a cry: the move in slot s;
- `457 0 1`, `456 0x8000 0` and a cry: slot 1 forgotten; at the cry the member's moves and PP are decoded (section
  B + 0 and + 8);
- `459 1 0 2` and a cry: buffer 1 gets the name of the move in slot 2 (read as 212 would fill it: not checked here
  beyond the script going on);
- `454 0`, `455 0x8000` and a cry, with B pressed every 20 frames from frame 120: the summary screen backed out of
  (it plays the member's cry too, so the last cry is the script's).
Checked: 456 gives 4; 458 gives each slot's move; after 457 the moves after slot 1 move up with their PP, slot 3 is
0 with 0 PP, and 456 gives 3; 455 gives 0xFF after B.
usage: run.sh script_move_deleter.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

GIVE, COUNT, FORGET, MOVE_AT, NAME, SUMMARY, PICKED, CRY = 150, 456, 457, 458, 459, 454, 455, 76
TURTWIG, LEVEL = 387, 22
FIRST_B, FRAMES = 120, 900
NOT_PICKED = 0xFF


def moves(nds: Nds) -> tuple:
    e = nds.read(bt.PARTY, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    s = bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)
    b = 16 * bt.ORDERS[(pid >> 13 & 31) % 24].index("B")
    pp = [s[b + 4] & 0xFF, s[b + 4] >> 8, s[b + 5] & 0xFF, s[b + 5] >> 8]
    return s[b:b + 4], pp


def ran(nds: Nds, tail: bytes, press_b: bool = False) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {}

    def on73(addr, size):
        nds.pin_rng(1)
        patch = words(GIVE, TURTWIG, LEVEL, 0, 0x800C) + tail + words(CRY, 0x8000, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def oncry(addr, size):
        got.setdefault("cries", []).append(nds.register("r0"))
        if "moves" not in got:
            got["moves"] = moves(nds)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES if press_b else 40):
        if f == 4:
            nds.hold()
        if press_b and f >= FIRST_B and f % 20 == 0:
            nds.hold("b")
        elif press_b and f >= FIRST_B and f % 20 == 2:
            nds.hold()
        nds.run(1)
        if got.get("cries") and not press_b:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return (got["cries"][-1] if got.get("cries") else None), got.get("moves"), got.get("cries", [])


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {what}", flush=True)

    count, (known, pp), _ = ran(nds, words(COUNT, 0x8000, 0))
    check(count == 4, f"456 gave {count}; moves {known}, PP {pp}")
    for s in range(4):
        at, _, _ = ran(nds, words(MOVE_AT, 0x8000, 0, s))
        check(at == known[s], f"458 slot {s} gave {at}, want {known[s]}")
    after, (left, left_pp), _ = ran(nds, words(FORGET, 0, 1) + words(COUNT, 0x8000, 0))
    want = ([known[0], known[2], known[3], 0], [pp[0], pp[2], pp[3], 0])
    check(after == 3 and (left, left_pp) == want, f"457 0 1 left {left}, PP {left_pp}; 456 then gave {after}")
    named, _, _ = ran(nds, struct.pack("<HBHH", NAME, 1, 0, 2))
    check(named is not None, f"459 1 0 2 went on to the cry ({named})")
    picked, _, cries = ran(nds, words(SUMMARY, 0) + words(PICKED, 0x8000), press_b=True)
    check(picked == NOT_PICKED, f"454 then 455 after B gave {picked} (cries {cries}: the summary's own first)")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
