#!/usr/bin/env python3
"""Confirms the meanings of script commands by changing memory and seeing the predicted effect
(docs/re/game-scripts.md, Variables and flags; Commands confirmed).

The script: the friend's mother's, in the friend's house (field_timing.py makes that state), started by walking to the
tile below her and pressing A. It opens with command 73 (operand 1500), then tests flag 0x90 (32, then 28 on equal),
compares variable 0x4095 with 1 (17, then 28 on greater or equal), and tests flags 0x6E and 0xEA, the second leading
to command 30 on flag 0x6E. Each case changes one thing and checks what the game's own routines are called with:

- the sound routine (ARM9 0x02005748) for command 73's operand;
- the flag test (0x020507F0) and the saved variable lookup (0x020508B8) for which tests run, so which branch was
  taken; the comparison (0x0203F808) for the values compared;
- her record's facing word for command 104, talked to from below, from her left and from her right;
- the text routine (overlay 5, 0x021DD444) and the drawn top screen for command 44's byte;
- which of 49, 52, 97 and the end run after the message, with A held through its pages and then not pressed, then
  pressed: 49 waits for the press. The player's record word +0x100 is logged at each, for 96's and 97's bit 0x40.

Runs without the JIT (exec hooks need the interpreter), so the house state is loaded into that mode; every case starts
from the same load. Prints one line a case, exits 1 if any differs. About 15 s. usage: run.sh
tools/harness/script_commands.py ROM
"""
import hashlib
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
# The people's records follow the player's, 0x128 bytes each: the mother is the zone's person 0, so the next record.
# Facing is the record's first word, tile x and z at +0x30 and +0x38, as the player's.
PLAYER, HER = 0x022A1A40, 0x022A1B68
TEXT = 0x021DD444
# From below her, to the tile on her left facing right, and to the tile on her right facing left.
SIDES = [(TO_HER, 1), (TO_HER + ",left:16,none:10,up:16,none:10,right:3,none:10", 2),
         (TO_HER + ",right:16,none:10,up:16,none:10,left:3,none:10", 3)]


def handler(nds: Nds, command: int) -> int:
    return nds.u32(0x020EAC58 + 4 * command) & ~1


def after_message(nds: Nds) -> tuple[list, list, list]:
    """Commands 49, 52, 97 and 2 as they start, each with the player's word +0x100: while A is held through the
    message's pages, then over 300 frames with no press, then after one press."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    flags_before = nds.u32(PLAYER + 0x100)
    names = {handler(nds, k): k for k in (49, 52, 97, 2)}
    log: list = []
    for a in names:
        nds.hook("exec", a, lambda addr, n: log.append((names[addr], nds.u32(PLAYER + 0x100))))
    keys(nds, TALK)
    for _ in range(20):
        if log:
            break
        keys(nds, "a:60,none:4")
    paged = list(log)
    keys(nds, "none:300")
    waited = log[len(paged):]
    keys(nds, "a:4,none:60")
    pressed = log[len(paged) + len(waited):]
    for a in names:
        nds.hook("exec", a, None)
    return [("before", flags_before), *paged], waited, pressed


def message(nds: Nds, byte=None) -> tuple[list[int], str]:
    """Talks to her, with command 44's byte replaced as its handler starts; the text routine's third argument each
    time it runs, and a hash of the top screen two seconds later."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    h44, got = handler(nds, 44), []

    def on44(addr, size):
        if byte is not None:
            nds.write(nds.u32(nds.register("r0") + 8), bytes([byte]))

    nds.hook("exec", h44, on44)
    nds.hook("exec", TEXT, lambda a, n: got.append(nds.register("r2")))
    keys(nds, TALK)
    nds.hook("exec", h44, None)
    nds.hook("exec", TEXT, None)
    nds.run(120, render=2)
    s = nds.screens()
    return got, hashlib.sha1(s[:len(s) // 2]).hexdigest()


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
    # 104: she faces down (1) as placed; talked to, she turns toward the player, whichever side the player stands.
    for path, want in SIDES:
        nds.load(str(HOUSE))
        keys(nds, path)
        placed, tile = nds.u32(HER), (nds.u32(HER + 0x30), nds.u32(HER + 0x38))
        keys(nds, TALK)
        check(f"104 turns her to the player ({want})", placed == 1 and tile == (4, 6) and nds.u32(HER) == want,
              f"player at {nds.u32(PLAYER + 0x30)},{nds.u32(PLAYER + 0x38)}: her facing {placed} -> {nds.u32(HER)}")
    # 44: its byte is the message the text routine is given, and the box drawn follows it.
    found, again, two, three = message(nds), message(nds), message(nds, 2), message(nds, 3)
    check("44 passes its byte to the text routine", found[0] == [0] and two[0] == [2] and three[0] == [3],
          [found[0], two[0], three[0]])
    check("44: the drawn message follows the byte", found[1] == again[1] and len({found[1], two[1], three[1]}) == 3,
          [h[:8] for h in (found[1], again[1], two[1], three[1])])
    # 49 starts once the message is out and waits for A; 52, 97 and the end run on the press. Bit 0x40 of the
    # player's word +0x100 is set from 96 on, still set as 97 starts, and clear when the end runs.
    paged, waited, pressed = after_message(nds)
    check("49 waits for A, then 52, 97 and the end", [e[0] for e in paged[1:]] == [49] and waited == []
          and [e[0] for e in pressed] == [52, 97, 2], [paged, waited, pressed])
    check("96 sets bit 0x40 of the player's word +0x100; clear after 97",
          not paged[0][1] & 0x40 and all(e[1] & 0x40 for e in paged[1:] + pressed[:-1]) and not pressed[-1][1] & 0x40,
          [hex(e[1]) for e in paged + pressed])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
