"""Commands 328 and 327, opening a shop (script-commands/300-399.md, Command 328), from the house state of
script_commands.py: as the
test-bed script's 73 starts, the test-bed script after 73 is rewritten to `328 list` and a cry. The shop routine (overlay 7, 0x0224CDA4)
is hooked as it is called. Checked, each from a fresh load:
- 328 with list 8, or with 0x8004 holding 8, calls the routine in its own frame with r2 the word at 0x02100B1C + 4 x 8
  (an item list ended by 0xFFFF) and r3 0;
- with no key the cry does not come in 300 frames: the script waits while the shop is open;
- with B pressed every 20 frames from frame 60 the shop closes and the cry comes; for lists 8 and 2 alike;
- 327 calls the same routine with r3 0 and a list built from the badges (the badge byte, block 0 + 0x82, set to 0,
  0b111 and 0xFF): 4, 13 and 19 items, each list the one before with items added; its operand (0 or 9) changes
  nothing; it waits and closes as 328 does.
About 1 min. usage: run.sh script_shop.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TABLE, OPEN = 0x02100B1C, 0x0224CDA4
BADGES = 0x0227E1B0 + 0x82


def length(nds: Nds, at: int) -> int | None:
    """The items in the list at `at` before its 0xFFFF, or None past 64."""
    return next((i for i in range(64) if nds.u16(at + 2 * i) == 0xFFFF), None)


def shopped(nds: Nds, patch: bytes, close: bool, frames=300, badges=None, command=328) -> tuple:
    """The frame of the command, the routine's call as (frame, r2, r3, the list's items), and the frame of the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        if badges is not None:
            nds.write(BADGES, bytes([badges]))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def opened(addr, size):
        at = nds.register("r2")
        n = length(nds, at) or 0
        log.append(("open", frame[0], at, nds.register("r3"), [nds.u16(at + 2 * i) for i in range(n)]))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, n: log.append(("328", frame[0])),
             OPEN: opened,
             sc.CRY: lambda a, n: log.append(("cry", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        if close and f >= 60 and f % 20 == 0:
            nds.hold("b")
        if close and f >= 60 and f % 20 == 2:
            nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "328"), None)
    opened = next((e[1:] for e in log if e[0] == "open"), None)
    cry = next((e[1] for e in log if e[0] == "cry"), None)
    return start, opened, cry


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    nds.load(str(sc.HOUSE))
    lists = [nds.u32(TABLE + 4 * k) for k in range(20)]
    sizes = [length(nds, at) for at in lists]
    check("the table's 20 words are item lists ended by 0xFFFF", None not in sizes, sizes)
    for patch, name in ((words(328, 8), "list 8"), (words(40, 0x8004, 8) + words(328, 0x8004), "8 through 0x8004")):
        start, opened, cry = shopped(nds, patch, False)
        check(f"328 with {name} opens list 8 and waits", opened[:3] == (start, lists[8], 0) and cry is None,
              (start, opened, cry))
    got = [shopped(nds, words(328, k), True) for k in (8, 2)]
    check("B closes the shop and the script goes on", all(o is not None and o[1] == lists[k] and c is not None
                                                          for (s, o, c), k in zip(got, (8, 2))), got)
    got = [shopped(nds, words(327, 0), False, badges=b, command=327) for b in (0, 0b111, 0xFF)]
    stock = [o[3] if o else None for _, o, _ in got]
    ok = (all(o is not None and o[2] == 0 and c is None for _, o, c in got) and [len(s) for s in stock] == [4, 13, 19]
          and all(set(a) <= set(b) for a, b in zip(stock, stock[1:])))
    check("327 builds the list from the badges and waits", ok, [(s, o and o[:3], c) for s, o, c in got])
    got = [shopped(nds, words(327, 9), False, badges=0b111, command=327)[1], shopped(nds, words(327, 0), True,
                                                                                      command=327)[2]]
    check("327's operand changes nothing; B closes it", got[0] is not None and got[0][3] == stock[1] and got[1]
          is not None, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
