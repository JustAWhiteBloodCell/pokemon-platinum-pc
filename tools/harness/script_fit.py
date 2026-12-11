"""Command 411, a count of the party's Pokémon that can fight with one slot left out (script-commands/400-499.md, Command 411),
from the house state of script_commands.py: as the test-bed script's 73 starts, a party is written to save section 2 (the
save, block 0 - 0x14, + 0x14 + the word at save + 0x2002C + 16 x 2: +0 the capacity, +4 the count, slots of 0xEC
bytes from +8, each with PID 0 and u16 +4 bit 0 set so that it is read unencrypted; the egg bit is bit 30 of the word
at slot +0x38, the HP the u16 at slot +0x8E) and the test-bed script after 73 rewritten to `411 0x8004 s` and a cry of 0x8004.
Checked, each from a fresh load:
- slots (HP 20), (HP 0), (egg, HP 15): s 6 gives 1, s 0 gives 0, s 1 gives 1;
- with slot 1 at HP 5: s 6 gives 2, s 1 gives 1;
- with slot 0's u16 +4 at 5 (marked bad, which reads as an egg): s 6 gives 0;
- an empty party (count 0): 0;
- s may be a variable;
- the cry comes in 411's frame.
About 2 min. usage: run.sh script_fit.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SLOT = 0xEC


def counted(nds: Nds, party: list[tuple], s: int, through_variable=False) -> tuple:
    """411's answer for `party`, a list of (egg, hp, flags word at +4), leaving slot `s` out, and the frames from 411
    to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 2)

    def on73(addr, size):
        nds.w32(section, 6)
        nds.w32(section + 4, len(party))
        for i, (egg, hp, flags) in enumerate(party):
            at = section + 8 + SLOT * i
            nds.write(at, bytes(SLOT))
            nds.w16(at + 4, flags)
            nds.w32(at + 0x38, 0x40000000 if egg else 0)
            nds.w16(at + 0x8E, hp)
        if through_variable:
            patch = words(40, 0x8005, s) + words(411, 0x8004, 0x8005)
        else:
            patch = words(411, 0x8004, s)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x8004, 0x77) + patch + words(76, 0x8004, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 411): lambda a, n: log.append(("411", frame[0], 0)),
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "411"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - start) if cry and start is not None else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    three = [(False, 20, 1), (False, 0, 1), (True, 15, 1)]
    got = [counted(nds, three, s) for s in (6, 0, 1)]
    check("one fainted, one egg: s 6, 0, 1", got == [(1, 0), (0, 0), (1, 0)], got)
    healed = [(False, 20, 1), (False, 5, 1), (True, 15, 1)]
    got = [counted(nds, healed, s) for s in (6, 1)]
    check("slot 1 at HP 5: s 6, 1", got == [(2, 0), (1, 0)], got)
    got = counted(nds, [(False, 20, 5)] + three[1:], 6)
    check("slot 0 marked bad", got == (0, 0), got)
    got = counted(nds, [], 6)
    check("no party", got == (0, 0), got)
    got = counted(nds, healed, 1, through_variable=True)
    check("s through a variable", got == (1, 0), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
