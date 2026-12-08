"""Commands 329 and 330, opening a shop of goods (game-scripts.md, Commands 329 and 330), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to the command and a cry, and
the shop routine (overlay 7, 0x0224CDA4) is hooked as it is called, as script_shop.py does for 328. Checked, each from
a fresh load:
- the ARM9's word table at 0x02100AF8 holds 2 lists for 329 and, from 0x02100B00, 7 for 330, each of u16 numbers ended
  by 0xFFFF;
- 329 with 0 and 1, and 330 with 0 to 6, call the routine in the command's frame with r2 the list's word and r3 1 for
  329 and 2 for 330;
- with no key the cry does not come in 300 frames; with B pressed every 20 frames from frame 60 the shop closes and
  the cry comes (329 with 1 and 330 with 0).
About 3 min. usage: run.sh script_goods_shop.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_shop as shop  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GOODS_TABLE = 0x02100AF8
SHOPS = {329: (0, 2, 1), 330: (2, 7, 2)}  # command: its first word in the table, its lists, its shop kind


def opened(nds: Nds, command: int, list_: int, close: bool) -> tuple:
    """The command's frame, the routine's call as (frame, r2, r3, the list's numbers), and the cry's frame."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(command, list_) + words(76, 25, 0, 2))

    def on_open(addr, size):
        at = nds.register("r2")
        n = shop.length(nds, at) or 0
        log.append(("open", frame[0], at, nds.register("r3"), [nds.u16(at + 2 * i) for i in range(n)]))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, n: log.append(("cmd", frame[0])),
             shop.OPEN: on_open, sc.CRY: lambda a, n: log.append(("cry", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(300):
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
    first = lambda kind: next((e[1:] for e in log if e[0] == kind), None)  # noqa: E731
    return first("cmd"), first("open"), first("cry")


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    failed = 0
    for command, (first, lists, kind) in SHOPS.items():
        words_at = [nds.u32(GOODS_TABLE + 4 * (first + k)) for k in range(lists)]
        sizes = [shop.length(nds, at) for at in words_at]
        ok = None not in sizes
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {command}'s {lists} lists end by 0xFFFF: {sizes}", flush=True)
        for k in range(lists):
            close = k == (1 if command == 329 else 0)
            start, call, cry = opened(nds, command, k, close)
            ok = (start is not None and call is not None and call[:3] == (start[0], words_at[k], kind) and
                  (cry is not None) == close)
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} {command} {k}{' closed by B' if close else ''}: {start} {call} {cry}",
                  flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
