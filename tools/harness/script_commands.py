#!/usr/bin/env python3
"""Confirms the meanings of script commands by changing memory and seeing the predicted effect
(docs/re/game-scripts.md, Variables and flags; Commands confirmed).

The script: the friend's mother's, in the friend's house (field_timing.py makes that state), started by walking to the
tile below her and pressing A. It opens with command 73 (operand 1500), then tests flag 0x90 (32, then 28 on equal),
compares variable 0x4095 with 1 (17, then 28 on greater or equal), and tests flags 0x6E and 0xEA, the second leading
to command 30 on flag 0x6E. Each case changes one thing and checks what the game's own routines are called with:

- the sound routine (ARM9 0x02005748) for command 73's operand;
- the flag test (0x020507F0) and the saved variable lookup (0x020508B8) for which tests run, so which branch was
  taken; the comparison (0x0203F808) for the values compared.

Runs without the JIT (exec hooks need the interpreter), so the house state is loaded into that mode; every case starts
from the same load. Prints one line a case, exits 1 if any differs. About 60 s. usage: run.sh
tools/harness/script_commands.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from field_timing import HOUSE, make_house  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

# The saved variables and flags (one block, found as the first argument of the lookups below in this state): variable
# 0x4000 + n at BLOCK + 2n, flag n at bit n % 8 of BLOCK + 0x240 + n / 8.
BLOCK = 0x0227EF5C
COMMAND_73, SOUND, FLAG_TEST, SAVED_VARIABLE, COMPARE = 0x020483F4, 0x02005748, 0x020507F0, 0x020508B8, 0x0203F808
# The field's own checks every frame, not the script's.
BACKGROUND_FLAGS = {0x961, 0x962, 0x967, 0x96D, 0x979}
BACKGROUND_VARIABLES = {0x4033, 0x4034, 0x403A, 0x404A}
TO_HER = "none:4,left:24,none:10,up:60,none:10"
TALK = "a:4,none:60"


def variable(n: int) -> int:
    return BLOCK + 2 * (n - 0x4000)


def flag(n: int) -> tuple[int, int]:
    return BLOCK + 0x240 + n // 8, 1 << (n % 8)


def keys(nds: Nds, spec: str) -> None:
    for part in spec.split(","):
        key, frames = part.split(":")
        if key == "none":
            nds.hold()
        else:
            nds.hold(*key.split("+"))
        nds.run(int(frames))


def talk(nds: Nds, before=None, operand=None) -> list[tuple]:
    """The calls the script makes, from command 73 on. `before(nds)` changes memory before A is pressed; `operand`
    replaces command 73's operand in the loaded script, at the moment its handler starts."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    if before:
        before(nds)
    log, started = [], [False]

    def on73(addr, size):
        started[0] = True
        log.append(("73",))
        if operand is not None:
            # The context's word at +8 is the script position: here, command 73's operand.
            nds.w16(nds.u32(nds.register("r0") + 8), operand)

    def call(name, regs):
        def f(addr, size):
            if started[0]:
                log.append((name, *(nds.register(r) for r in regs)))
        return f

    nds.hook("exec", COMMAND_73, on73)
    nds.hook("exec", SOUND, call("sound", ["r0"]))
    nds.hook("exec", FLAG_TEST, call("flag", ["r1"]))
    nds.hook("exec", SAVED_VARIABLE, call("variable", ["r1"]))
    nds.hook("exec", COMPARE, call("compare", ["r0", "r1"]))
    keys(nds, TALK)
    for a in (COMMAND_73, SOUND, FLAG_TEST, SAVED_VARIABLE, COMPARE):
        nds.hook("exec", a, None)
    return [e for e in log if not (e[0] == "flag" and e[1] in BACKGROUND_FLAGS)
            and not (e[0] == "variable" and e[1] in BACKGROUND_VARIABLES)]


def set_flag(n: int):
    def f(nds: Nds):
        at, bit = flag(n)
        nds.write(at, bytes([nds.u8(at) | bit]))
    return f


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    if not HOUSE.exists():
        make_house(Nds(sys.argv[1], battery=ROOT / ".harness/battery/field_timing"))
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    base = talk(nds)
    check("as found", base[:8] == [("73",), ("sound", 1500), ("flag", 0x90), ("variable", 0x4095), ("compare", 0, 1),
                                   ("flag", 0x6E), ("flag", 0xEA), ("compare", 0, 0)], base[:8])
    # 73: the operand is what the sound routine is called with; an operand naming a variable passes its value.
    got = talk(nds, operand=1501)
    check("73 passes its number", got[1] == ("sound", 1501), got[:2])
    got = talk(nds, before=lambda d: d.w16(variable(0x4095), 1502), operand=0x4095)
    check("73 looks a variable up", got[1:3] == [("variable", 0x4095), ("sound", 1502)], got[:3])
    # 32 then 28 on equal: with flag 0x90 set the script jumps away, and no later test runs.
    got = talk(nds, before=set_flag(0x90))
    check("32 tests a flag, 28 jumps on it", got[2:] == [("flag", 0x90)], got[2:6])
    # 17 then 28 on greater or equal: variable 0x4095 at 1 compares equal with 1, and the script jumps past the tests.
    got = talk(nds, before=lambda d: d.w16(variable(0x4095), 1))
    check("17 compares a variable, 28 on >=", got[2:5] == [("flag", 0x90), ("variable", 0x4095), ("compare", 1, 1)]
          and ("flag", 0x6E) not in got, got[2:6])
    # 30: with flag 0xEA set, the branch that sets flag 0x6E runs; the flag is clear as found.
    at, bit = flag(0x6E)
    talk(nds)
    before = nds.u8(at) & bit
    talk(nds, before=set_flag(0xEA))
    after = nds.u8(at) & bit
    check("30 sets a flag", not before and after, f"flag 0x6E {bool(before)} -> {bool(after)}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
