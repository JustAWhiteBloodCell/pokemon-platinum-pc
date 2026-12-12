"""Command 567, the TV interviewer's topic and answer (script-commands/500-599.md, Command 567), from the house state
of script_commands.py as script_room.py runs 568: as the test-bed script's 73 starts, group 1 of save section 27
(+ 0x18C, four entries of 0x30) and the section's bytes are set for the case, and the script after 73 is rewritten to
567 and a cry. Results go to saved variables 0x4100 and 0x4101, read at the cry with group 1; the score's adding
routine (0x0202CFEC) is hooked for its event. Printed for the reader, and checked:
- mode 0, K 1: 0x4100 = 0x26D, 0x4101 = 3, no score event; K 4 with Turtwig given first (150): 0x4101 = 6;
- mode 1, K 10, P 5, into an empty group: entry 0 gets kind 10 and count 0, and score event 3 is added;
- mode 1, K 2, P 7, with + 0xB7C at 1 2 3 4: + 0xB7C's byte 0 becomes 0;
- mode 1, K 10 with entry 0 already kind 10 at count 0: group 1 unchanged; at count 3: entry 0 written again;
- mode 1, K 10 with four entries of kind 15 at count 1: group 1 unchanged, score event 3 still added; with entry 1
  at count 3 instead: entry 1 takes it;
- the entry: + 4 the date (weekday, day, month, year - 2000), from + 8 the builder's record: P at + 0 for K 10, 15
  and 16; for K 2 + 0xB7C's 4 bytes, then P; for K 11 + 0xB7A's 2 bytes, then P; for K 7 + 0xB4C's 10 bytes, then P;
  for K 4 the lead's species at + 0 and P at + 0x1C;
- K 7 and K 11 set their source's byte 0 to 0, as K 2 does;
- the section's last word (+ 0xBCC) changes in every mode 1 case, even when nothing is written; it is left out of the
  comparisons and printed;
- each in 567's frame.
About 2 min. usage: run.sh script_interview.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
GROUP, ENTRY = 0x18C, 0x30
INTERVIEW = 567
ADD = 0x0202CFEC
BANK = 0x26D
LAST = 0xBCC  # the section's last word


def ran(nds: Nds, patch: bytes, entries=(), bytes_at=None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 27)
    frame, got = [0], {"events": []}

    def on73(addr, size):
        nds.write(section + GROUP, bytes(4 * ENTRY))
        for i, (k, n) in enumerate(entries):
            nds.write(section + GROUP + ENTRY * i, bytes([k, n]))
        for off, data in (bytes_at or {}).items():
            nds.write(section + off, data)
        got["before"] = nds.read(section, 0xC00)
        whole = words(40, 0x4100, 0, 40, 0x4101, 0) + patch + words(76, 1, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, whole)

    def oncry(addr, size):
        if "cry" not in got:
            got["cry"] = frame[0]
            got["after"] = nds.read(section, 0xC00)
            got["vars"] = (nds.u16(sc.variable(0x4100)), nds.u16(sc.variable(0x4101)))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry,
             sc.handler(nds, INTERVIEW): lambda a, n: got.setdefault("start", frame[0]),
             ADD: lambda a, n: got["events"].append(nds.register("r1"))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    if "cry" not in got or "start" not in got:
        return {}
    b, a = got.pop("before"), got.pop("after")
    got["frames"] = got["cry"] - got["start"]
    got["last"] = (b[LAST:LAST + 2].hex(), a[LAST:LAST + 2].hex())
    got["changed"] = {hex(i): (b[i], a[i]) for i in range(LAST) if a[i] != b[i]}
    got["group"] = [a[GROUP + ENTRY * i: GROUP + ENTRY * (i + 1)].hex() for i in range(4)]
    got["entry0"] = a[GROUP: GROUP + ENTRY]
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    gift = words(150, 387, 5, 0, 0x800C)
    for k, first in ((1, b""), (4, gift)):
        g = ran(nds, first + words(INTERVIEW, 0, k, 0x4100, 0x4101))
        check(f"mode 0 K {k}", g.get("vars") == (BANK, k + 2) and g["frames"] == 0, g and (g["vars"], g["frames"]))
    g = ran(nds, gift + words(INTERVIEW, 1, 4, 9, 0))
    body = g and g["entry0"][8:]
    check("mode 1 K 4: the species and P", g and body[0:2] == (387).to_bytes(2, "little") and body[0x1C:0x1E] == b"\x09\0",
          g and g["entry0"].hex())
    g = ran(nds, words(INTERVIEW, 1, 10, 5, 0))
    check("mode 1 K 10 P 5, empty", g and g["entry0"][:2] == bytes([10, 0]) and g["events"] == [3] and g["frames"] == 0,
          g and (g["events"], g["frames"], g["changed"]))
    g = ran(nds, words(INTERVIEW, 1, 2, 7, 0), bytes_at={0xB7C: bytes([1, 2, 3, 4])})
    check("mode 1 K 2 P 7, + 0xB7C used up", g and g["entry0"][:2] == bytes([2, 0]) and "0xb7c" in g["changed"]
          and g["changed"]["0xb7c"] == (1, 0), g and (g["changed"], g["group"][0]))
    g = ran(nds, words(INTERVIEW, 1, 10, 5, 0), entries=[(10, 0)])
    check("mode 1 K 10, same kind at count 0", g and not g["changed"] and g["events"] == [3], g and (g["changed"], g["events"]))
    g = ran(nds, words(INTERVIEW, 1, 10, 5, 0), entries=[(10, 3)])
    check("mode 1 K 10, same kind at count 3", g and g["entry0"][:2] == bytes([10, 0]), g and g["group"][0])
    g = ran(nds, words(INTERVIEW, 1, 10, 5, 0), entries=[(15, 1)] * 4)
    check("mode 1 K 10, full", g and not g["changed"] and g["events"] == [3], g and (g["changed"], g["events"], g["last"]))
    g = ran(nds, words(INTERVIEW, 1, 10, 5, 0), entries=[(15, 1), (16, 3), (17, 1), (18, 1)])
    check("mode 1 K 10, full but entry 1 at count 3", g and g["group"][1][:4] == "0a00" and g["group"][0][:4] == "0f01",
          g and g["group"][:2])
    sources = {0xB4C: bytes(range(1, 11)), 0xB7A: bytes([1, 2]), 0xB7C: bytes([1, 2, 3, 4])}
    wants = {15: b"\x09\0", 16: b"\x09\0", 11: bytes([1, 2, 9, 0]), 7: bytes(range(1, 11)) + b"\x09\0",
             2: bytes([1, 2, 3, 4, 9, 0])}
    for k, want in wants.items():
        g = ran(nds, words(INTERVIEW, 1, k, 9, 0), bytes_at=sources)
        used = {7: "0xb4c", 11: "0xb7a", 2: "0xb7c"}.get(k)
        ok = g and g["entry0"][:2] == bytes([k, 0]) and g["entry0"][4:8] == bytes([4, 1, 1, 26]) and \
            g["entry0"][8:8 + len(want)] == want and (used is None or g["changed"].get(used) == (1, 0))
        check(f"mode 1 K {k}: the record", ok, g and g["entry0"].hex())
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
