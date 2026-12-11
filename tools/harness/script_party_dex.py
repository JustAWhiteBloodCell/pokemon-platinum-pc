"""Commands 408 and 286 (script-commands/400-499.md, Commands 408 and 286), from the house state of
script_commands.py: as the
test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's commands and a cry. 150 gives Turtwig (387) and
Piplup (390) first where a party is needed (script_gift.py); a result goes to the cry, plus 1 so species 0 makes no
cry of its own, or is copied to saved variable 0x4100 and read there. The error routine (0x02022974) is hooked. The
Pokédex's seen bits are at block 0 + 0x136C (the Pokédex, 0x0227F4D8, + 0x44; saves.md). Checked, each from a fresh
load:
- `408 0x8000 0x8001` with 0x8000 at 0 and 1: 387 and 390, in 408's frame, no error;
- the same with member 0's egg bit (section B +0x10, bit 30) set as 408 starts: 0;
- `408 1 0x8001` (a number in the variable's place): the error routine, and 0;
- 0x8000 at 2, past the two members, and 0x8000 at 0 with no party: the error routine, and 0;
- `286 0x8001` with seen bits set: none gives 0, species 387-393 give 7, 387, 25, 1 and 151 give 2, 1, 151 and 493
  give 0 (no regional number), 387-493 give 100 (seven of them have none) and 1-493 give 210, the species with a
  regional number in pl_pokezukan.narc;
- 286 goes on in its own frame with a few bits set, and later as more are set: 2 frames on with 29 set, 3 with 33,
  11 with 107, 42 with 493.
About 2 min. usage: run.sh script_party_dex.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ERROR = 0x02022974
SEEN = 0x0227F4D8 + 0x44
GIFTS = words(150, 387, 5, 0, 0x800C) + words(150, 390, 5, 0, 0x800C)


def to_cry(var: int) -> bytes:
    return words(38, var, 1, 76, var, 0, 2)


def egg(nds: Nds) -> None:
    """Party member 0 with section B's egg bit set, its checksum made again."""
    e = nds.read(bt.PARTY, bt.ENTRY)
    pid, flags, check = struct.unpack_from("<IHH", e)
    s = bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)
    s[16 * bt.ORDERS[(pid >> 13 & 31) % 24].index("B") + 9] |= 0x4000
    check = sum(s) & 0xFFFF
    nds.write(bt.PARTY, struct.pack("<IHH", pid, flags, check) + struct.pack("<64H", *bt.crypt(s, check)))


def seen(species) -> callable:
    def write(nds: Nds) -> None:
        bits = bytearray(0x40)
        for s in species:
            bits[(s - 1) // 8] |= 1 << (s - 1) % 8
        nds.write(SEEN, bytes(bits))
    return write


def ran(nds: Nds, patch: bytes, command: int, at73=None, at_command=None, frames: int = 12) -> list:
    """The frames of `command`, of the error routine and of each cry (with its species)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        if at73:
            at73(nds)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def on_command(addr, size):
        log.append((command, frame[0]))
        if at_command:
            at_command(nds)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): on_command,
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0"))),
             ERROR: lambda a, n: log.append(("error", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return log


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def species(log):
        at = next((g for k, g, *_ in log if k == 408), None)
        cries = [(g, r - 1) for k, g, *r in log if k == "cry" for r in r]
        return at, cries, any(k == "error" for k, *_ in log)

    for index, want in ((0, 387), (1, 390)):
        at, cries, error = species(ran(nds, GIFTS + words(40, 0x8000, index, 408, 0x8000, 0x8001) + to_cry(0x8001), 408))
        check(f"408 member {index}", cries == [(at, want)] and not error, (at, cries, error))
    at, cries, error = species(ran(nds, GIFTS + words(40, 0x8000, 0, 408, 0x8000, 0x8001) + to_cry(0x8001), 408,
                                   at_command=egg))
    check("408 on an egg", cries == [(at, 0)] and not error, (at, cries, error))
    for name, patch in (("408 1 0x8001", GIFTS + words(40, 0x8001, 7, 408, 1, 0x8001)),
                        ("408 past the party", GIFTS + words(40, 0x8000, 2, 40, 0x8001, 7, 408, 0x8000, 0x8001)),
                        ("408 with no party", words(40, 0x8000, 0, 40, 0x8001, 7, 408, 0x8000, 0x8001))):
        at, cries, error = species(ran(nds, patch + to_cry(0x8001), 408))
        check(name, cries == [(at, 0)] and error, (at, cries, error))
    for bits, want, late in (((), 0, 0), (tuple(range(387, 394)), 7, 0), ((387, 25, 1, 151), 2, 0),
                             ((1, 151, 493), 0, 0), (tuple(range(1, 30)), 2, 2), (tuple(range(387, 420)), 33, 3),
                             (tuple(range(387, 494)), 100, 11), (tuple(range(1, 494)), 210, None)):
        log = ran(nds, words(286, 0x8001, 41, 0x4100, 0x8001) + words(76, 25, 0, 2), 286, at73=seen(bits), frames=80)
        at = next((g for k, g, *_ in log if k == 286), None)
        cry = next((g for k, g, *_ in log if k == "cry"), None)
        got = nds.u16(sc.BLOCK + 2 * 0x100)
        ok = got == want and at is not None and cry is not None and (late is None or cry - at == late)
        check(f"286 with {len(bits)} seen bits", ok, (got, at, cry))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
