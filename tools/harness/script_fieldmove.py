"""Commands 154, 214 and 197 (script-commands/100-199.md, Commands 154, 214 and 197), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's commands
and a cry, with Turtwig (387) and Piplup (390), level 5, given first by 150 (script_gift.py). Turtwig knows moves 33
and 110, Piplup neither; neither knows 1, 15 or 45. The error routine (0x02022974) is hooked. Checked, each from a fresh
load:
- `154 0x800C M` gives the lowest slot with move M, or 6: 33 gives 0 (1 with Piplup first), 110 0, 15 and 45 6, and
  6 with no party; M from a variable holding 33 gives 0; with Turtwig's egg bit set as 154 starts, 33 and 110 give 6;
- `214 B V` copies the name of party entry V (RAM 0x0227E250 + 236 V, the routine 0x0200B5CC watched) into buffer B,
  V a number or a variable; V of 2, past the two members, calls the error routine;
- `197 V` lets the script go on 122 frames after it, and plays the cry of slot V's species 73 frames after it, or
  both a frame sooner: `197 1` with Turtwig and Piplup given goes on after 121, the same with V from a variable after
  122, so the frame is not the slot's or the species'; V past the party calls the error routine and plays a cry of
  species 0.
About 1 min. usage: run.sh script_fieldmove.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_party_dex as pd  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

NAME = 0x0200B5CC
PARTY = 0x0227E250
TURTWIG, PIPLUP = words(150, 387, 5, 0, 0x800D), words(150, 390, 5, 0, 0x800D)
TP, PT = TURTWIG + PIPLUP, PIPLUP + TURTWIG
END = words(76, 25, 0, 2)


def find(m: int) -> bytes:
    return words(154, 0x800C, m) + pd.to_cry(0x800C)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for name, patch, slot, at in [
        ("154 33, no party", find(33), 6, None), ("154 33", TP + find(33), 0, None),
        ("154 33, Piplup first", PT + find(33), 1, None), ("154 110", TP + find(110), 0, None),
        ("154 15", TP + find(15), 6, None), ("154 45", TP + find(45), 6, None),
        ("154 variable", TP + words(40, 0x8004, 33) + words(154, 0x800C, 0x8004) + pd.to_cry(0x800C), 0, None),
        ("154 33, egg", TP + find(33), 6, pd.egg), ("154 110, egg", TP + find(110), 6, pd.egg)]:
        got = pd.ran(nds, patch, 154, at_command=at)
        check(name, [g for g in got if g[0] == "cry"] == [("cry", got[0][1], slot + 1)], got)

    names = []
    nds.hook("exec", NAME, lambda a, n: names.append((nds.register("r1"), nds.register("r2"))))
    for name, patch, want, error in [
        ("214 0 0", words(214)[:2] + bytes([0]) + words(0), (0, PARTY), False),
        ("214 1 1", words(214)[:2] + bytes([1]) + words(1), (1, PARTY + 236), False),
        ("214 0 variable", words(40, 0x8000, 1) + words(214)[:2] + bytes([0]) + words(0x8000), (0, PARTY + 236), False),
        ("214 0 2", words(214)[:2] + bytes([0]) + words(2), (0, PARTY + 2 * 236), True)]:
        names.clear()
        got = pd.ran(nds, TP + patch + END, 214)
        check(name, names == [want] and any(g[0] == "error" for g in got) == error, (names, got))
    nds.hook("exec", NAME, None)

    for name, patch, species, error in [
        ("197 0", TP + words(197, 0), 387, False), ("197 1", TP + words(197, 1), 390, False),
        ("197 variable 1", TP + words(40, 0x8000, 1) + words(197, 0x8000), 390, False),
        ("197 0, Piplup first", PT + words(197, 0), 390, False),
        ("197 1, Piplup first", PT + words(197, 1), 387, False),
        ("197 2", TP + words(197, 2), 0, True)]:
        got = pd.ran(nds, patch + END, 197, frames=160)
        at = got[0][1]
        cries = [(f - at, s) for k, f, *s in (g for g in got if g[0] == "cry") for s in s]
        ok = cries in ([(73, species), (122, 25)], [(72, species), (121, 25)]) and any(g[0] == "error" for g in got) == error
        check(name, ok, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
