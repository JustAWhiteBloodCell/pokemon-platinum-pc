"""Command 669, a choice option from values (game-scripts.md, Choice menus), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `40 0x8005 n` and
`40 0x8006 k`, `64 20 1 0 1 0x8004`, `669 entry value` for each option (each a number or 0x8005 / 0x8006), `67` and a
cry of 0x8004, so the cry's argument is the answer. The add routine (0x021DC1A4) is hooked to log its arguments.
Checked, each from a fresh load:
- `669 20 7`, `669 21 9`: A gives 7, down and A give 9; the routine gets entries 20 and 21 and values 7 and 9;
- `669 0x8005 0x8006` with 0x8005 = 279 and 0x8006 = 0x0123: the routine gets entry 279 and value 0x0123, and A
  gives 0x0123: neither is cut to a byte;
- the cry comes as many frames after A as with 66.
About 1 min. usage: run.sh script_menu_values.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ADD = 0x021DC1A4
SET, OPTION, SHOW, CRY = 40, 669, 67, 76
ENTRY_VAR, VALUE_VAR, ANSWER = 0x8005, 0x8006, 0x8004


def menu(options, n=0, k=0, command=OPTION):
    head = words(SET, ENTRY_VAR, n, SET, VALUE_VAR, k) + struct.pack("<HBBBBH", 64, 20, 1, 0, 1, ANSWER)
    return head + b"".join(words(OPTION, e, v) if command == OPTION else struct.pack("<HBB", command, e, v)
                   for e, v in options) + words(SHOW, CRY, ANSWER, 0, 2)


def asked(nds: Nds, patch: bytes, presses) -> tuple:
    """The cry's argument, the routine's (r1, r2) calls and the frames from 67 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, calls = [0], [], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, SHOW): lambda a, n: log.append(("67", frame[0], 0)),
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0"))),
             ADD: lambda a, n: calls.append((nds.register("r1"), nds.register("r2")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(120):
        frame[0] = f
        if f == 4:
            nds.hold()
        start = next((e[1] for e in log if e[0] == "67"), None)
        if start is not None:
            for at, key in presses:
                if f == start + at:
                    nds.hold(key)
                if f == start + at + 2:
                    nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "67"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2] if cry else None), calls, (cry[1] - start if cry and start is not None else None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    two = [(20, 7), (21, 9)]
    got = asked(nds, menu(two), [(20, "a")])
    with66 = asked(nds, menu(two, command=66), [(20, "a")])
    check("669 numbers: A gives the first, the routine gets them, the cry as late as with 66",
          got[0] == 7 and got[1] == two and got[2] == with66[2] and with66[1] == two, (got, with66))
    got = asked(nds, menu(two), [(10, "down"), (20, "a")])
    check("down and A give the second", got[0] == 9, got)
    got = asked(nds, menu([(ENTRY_VAR, VALUE_VAR), (21, 9)], 279, 0x0123), [(20, "a")])
    check("669 variables: entry 279 and value 0x123 stay whole", got[0] == 0x0123 and got[1][0] == (279, 0x0123), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
