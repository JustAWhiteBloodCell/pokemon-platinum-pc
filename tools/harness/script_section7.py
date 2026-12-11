"""Command 557, which sets or reads a mark in save section 7 (script-commands/500-599.md, Command 557), from the house state of
script_commands.py: as the test-bed script's 73 starts, the save is written as a case says and the test-bed script after 73 rewritten
to `40 0x8004 0x77`, `40 0x8005 0x77`, the case's commands, `38 0x8004 16` and a cry of 0x8004 (so the cry is the variable + 16). Section n lies as in
script_slots.py; the profile is section 1 + 4. Checked, each from a fresh load:
- section 7 starts with the word 0xBEEFCAFE;
- `557 2 0x8004`: the cry is 16 + section 7's byte + 0x31B, 0 as found and 5 when set to 5;
- `557 1 0x8004`: 0x8004 is 0, the byte becomes 1, the profile's byte + 0x1D gains bit 0x02 and keeps its other
  bits (0xF0 set first), and nothing else in section 7 or the profile changes;
- `557 1 0x8004`, then `557 2 0x8005`: 0x8005 is 1;
- `557 3 0x8004`: the error routine (0x02022974) runs, 0x8004 is 0, nothing is written;
- the cry comes in 557's frame.
About 1 min. usage: run.sh script_section7.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
ERROR = 0x02022974
MARK, PROFILE, BITS = 0x31B, 4, 0x1D
SECTION7, PROFILE_SIZE = 0x400, 0x40


def ran(nds: Nds, patch: bytes, poke=None, cry=0x8004) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen = [0], [], {}

    def section(n):
        return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n)

    def on73(addr, size):
        if poke:
            poke(nds, section)
        seen["before7"] = nds.read(section(7), SECTION7)
        seen["beforeP"] = nds.read(section(1) + PROFILE, PROFILE_SIZE)
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(40, 0x8004, 0x77, 40, 0x8005, 0x77) + patch + words(38, cry, 16, 76, cry, 0, 2))

    def oncry(addr, size):
        log.append(("cry", frame[0], nds.register("r0")))
        seen["after7"] = nds.read(section(7), SECTION7)
        seen["afterP"] = nds.read(section(1) + PROFILE, PROFILE_SIZE)
        seen["magic"] = nds.u32(section(7))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 557): lambda a, n: log.append(("cmd", frame[0], 0)),
             sc.CRY: oncry, ERROR: lambda a, n: log.append(("error", frame[0], 0))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "after7" in seen:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    seen["log"] = log
    return seen


def changed(a: bytes, b: bytes) -> list[int]:
    return [i for i in range(len(a)) if a[i] != b[i]]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def cry(r):
        return next((e[2] for e in r["log"] if e[0] == "cry"), None)

    def same_frame(r):
        cmd = next((e[1] for e in r["log"] if e[0] == "cmd"), None)
        return cmd is not None and cmd == next((e[1] for e in r["log"] if e[0] == "cry"), None)

    r = ran(nds, words(557) + bytes([2]) + words(0x8004))
    check("section 7 starts with 0xBEEFCAFE", r.get("magic") == 0xBEEFCAFE, hex(r.get("magic") or 0))
    check("557 2 reads the byte as found", cry(r) == 16 + r["before7"][MARK] and same_frame(r),
          (cry(r), r["before7"][MARK], r["log"]))
    r = ran(nds, words(557) + bytes([2]) + words(0x8004), lambda n, s: n.write(s(7) + MARK, bytes([5])))
    check("557 2 reads 5", cry(r) == 21, cry(r))
    r = ran(nds, words(557) + bytes([1]) + words(0x8004),
            lambda n, s: n.write(s(1) + PROFILE + BITS, bytes([0xF0])))
    got = (cry(r), changed(r["before7"], r["after7"]), r["after7"][MARK], changed(r["beforeP"], r["afterP"]),
           hex(r["afterP"][BITS]))
    check("557 1 sets the byte and the profile bit", got == (16, [MARK], 1, [BITS], "0xf2") and same_frame(r), got)
    r = ran(nds, words(557) + bytes([1]) + words(0x8004) + words(557) + bytes([2]) + words(0x8005), cry=0x8005)
    check("557 2 after 557 1 reads 1", cry(r) == 17, cry(r))
    r = ran(nds, words(557) + bytes([3]) + words(0x8004))
    got = (cry(r), [e[0] for e in r["log"]], changed(r["before7"], r["after7"]), changed(r["beforeP"], r["afterP"]))
    check("557 3 goes to the error routine and writes nothing", got == (16, ["cmd", "error", "cry"], [], []), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
