"""Command 281, whether a party slot has a non-zero byte at +0x82 (script-commands/200-299.md, Command 281), and
command 354,
which clears flag 0x961 (script-commands/300-399.md, Command 354), from the house state of script_commands.py: as the
test-bed script's
73 starts, a party is written to save section 2 as in script_fit.py (each slot with PID 0 and u16 +4 bit 0 set, read
unencrypted; the egg bit is bit 30 of the word at +0x38, the HP the u16 at +0x8E) and flags set, and the test-bed script after
73 rewritten to the case's commands and a cry. Flag n is bit n % 8 of the byte at block 0 + 0x240 + n / 8. Checked,
each from a fresh load:
- 281 into a variable set to 0x77 first: no slot marked gives 0; slot 0 or slot 2 of three with +0x82 = 1 gives 1;
  0x10 gives 1; the marked slot an egg, or at HP 0, still gives 1; a marked slot past the count gives 0; an empty
  party gives 0;
- 354 with flags 0x960, 0x961 and 0x962 set: 0x961 is clear at the cry, the other two still set; with 0x961 clear
  it stays clear;
- the cry comes in the frame of 281 or 354.
About 2 min. usage: run.sh script_virus.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SLOT = 0xEC
FLAGS = sc.BLOCK + 0x240


def flag_set(nds: Nds, n: int) -> bool:
    return bool(nds.read(FLAGS + n // 8, 1)[0] >> n % 8 & 1)


def ran(nds: Nds, command: int, patch: bytes, party=None, count=None, flags=()) -> tuple:
    """The cry's argument, the frames from `command` to the cry, and flags 0x960 to 0x962 at the cry. `party` is a
    list of (egg, hp, byte at +0x82)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen = [0], [], []
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 2)

    def on73(addr, size):
        if party is not None:
            nds.w32(section, 6)
            nds.w32(section + 4, len(party) if count is None else count)
            for i, (egg, hp, mark) in enumerate(party):
                at = section + 8 + SLOT * i
                nds.write(at, bytes(SLOT))
                nds.w16(at + 4, 1)
                nds.w32(at + 0x38, 0x40000000 if egg else 0)
                nds.w16(at + 0x8E, hp)
                nds.write(at + 0x82, bytes([mark]))
        for n in flags:
            at = FLAGS + n // 8
            nds.write(at, bytes([nds.read(at, 1)[0] | 1 << n % 8]))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 0x8004, 0, 2))

    def oncry(addr, size):
        log.append(("cry", frame[0], nds.register("r0")))
        seen.extend(flag_set(nds, n) for n in (0x960, 0x961, 0x962))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, n: log.append(("cmd", frame[0], 0)),
             sc.CRY: oncry}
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
    start = next((e[1] for e in log if e[0] == "cmd"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - start, seen) if cry and start is not None else (None, None, seen)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def virus(party, count=None):
        value, gap, _ = ran(nds, 281, words(40, 0x8004, 0x77) + words(281, 0x8004), party, count)
        return value, gap

    plain = (False, 20, 0)
    check("none marked", virus([plain] * 3) == (0, 0), virus([plain] * 3))
    for i in (0, 2):
        party = [plain] * 3
        party[i] = (False, 20, 1)
        check(f"slot {i} marked 1", virus(party) == (1, 0), virus(party))
    check("marked 0x10", virus([(False, 20, 0x10)]) == (1, 0), virus([(False, 20, 0x10)]))
    check("marked egg", virus([plain, (True, 15, 1)]) == (1, 0), virus([plain, (True, 15, 1)]))
    check("marked at HP 0", virus([plain, (False, 0, 1)]) == (1, 0), virus([plain, (False, 0, 1)]))
    check("marked past the count", virus([plain, (False, 20, 1)], count=1) == (0, 0),
          virus([plain, (False, 20, 1)], count=1))
    check("empty party", virus([]) == (0, 0), virus([]))

    got = ran(nds, 354, words(354), flags=(0x960, 0x961, 0x962))
    check("354 clears 0x961 only", got[1] == 0 and got[2] == [True, False, True], got)
    got = ran(nds, 354, words(354), flags=(0x960, 0x962))
    check("354 with 0x961 clear", got[1] == 0 and got[2] == [True, False, True], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
