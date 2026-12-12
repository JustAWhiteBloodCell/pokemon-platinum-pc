"""Commands 590, 591 and 593 (script-commands/500-599.md, Commands 590, 591 and 593), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to gifts (150) of Turtwig and
Chimchar, `40 0x403C W`, `590 0x8000`, `591 0x8001 0x8002 0x8003 0x8000`, cries of 0x8000 to 0x8003, `593 0 0x8001`,
`214 1 1` and a cry of 1. As 590 starts, the members' original trainer ids (section A + 0x04) are set and member 1 may
be made an egg (B + 0x13 bit 6), and a box slot may be filled with a copy of member 1's entry (block 1 in RAM at
0x0228B0DC: + 4 + box × 0xFF0 + slot × 0x88, saves.md, Boxes) with its own id. The routine that puts a string in a
message buffer (0x0200B448, as script_partynames.py) gives the buffers' strings. Checked, each from a fresh load:
- 590 gives variable 0x403C;
- 591 gives the slot, the count of equal digits from the last and the kind (0 party, 1 box) of the best match of W
  among the ids: party ids 345 and 2345 against 12345 give slot 1, 4 digits, party; with no match in the party, box
  2 slot 5 (index 65) with 12345 gives 65, 5, box; a box match of the same count as the party's loses to it; an egg
  and an id with no last digit equal give no match, 0, 0, 0;
- 593 puts box index I's nickname in the buffer: the copy's name, as 214 gives member 1's;
- 591 runs in 590's frame and its next command 4 frames later, in each case: the scan of the boxes runs past the
  frame's end (the explainer reads no wait).
The explainer named the routines. About 1 min. usage: run.sh script_id_lottery.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PUT, BOXES, BOX_STRIDE, BOX_ENTRY = 0x0200B448, 0x0228B0DC + 4, 0xFF0, 0x88
NUMBER, MATCH, NICKNAME = 590, 591, 593
TURTWIG, CHIMCHAR = 387, 390
OT_AT, EGG_AT, EGG_BIT = 0x04, 0x13, 0x40


def setbytes(nds: Nds, at: int, sets: list) -> None:
    """Sets (section, offset, value) bytes of the entry at `at`, its checksum made again."""
    e = nds.read(at, 8 + 128)
    pid, flags, check = struct.unpack_from("<IHH", e)
    s = bytearray(struct.pack("<64H", *bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)))
    order = bt.ORDERS[(pid >> 13 & 31) % 24]
    for sec, off, val in sets:
        s[32 * order.index(sec) + off] = val
    h = list(struct.unpack("<64H", s))
    check = sum(h) & 0xFFFF
    nds.write(at, struct.pack("<IHH", pid, flags, check) + struct.pack("<64H", *bt.crypt(h, check)))


def ot(value: int) -> list:
    return [("A", OT_AT, value & 0xFF), ("A", OT_AT + 1, value >> 8)]


def ran(nds: Nds, w: int, party: list, box=None, egg=False) -> dict:
    """party: the two members' ids; box: (index, id) of a copy of member 1, or None."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {"cries": [], "puts": []}, [0]
    script = (words(150, TURTWIG, 5, 0, 0x800C, 150, CHIMCHAR, 5, 0, 0x800C, 40, 0x403C, w, NUMBER, 0x8000, MATCH,
                    0x8001, 0x8002, 0x8003, 0x8000) + b"".join(words(76, v, 0) for v in range(0x8000, 0x8004)) +
              words(NICKNAME) + bytes([0]) + words(0x8001, 214) + bytes([1]) + words(1, 76, 1, 0, 2))

    def on73(a, n):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    def onnumber(a, n):
        got["at"] = frame[0]
        member = [bt.PARTY + bt.ENTRY * s for s in range(2)]
        if box:
            index, boxed = box
            setbytes(nds, member[1], ot(boxed))
            nds.write(BOXES + index // 30 * BOX_STRIDE + index % 30 * BOX_ENTRY, nds.read(member[1], BOX_ENTRY))
        for s in range(2):
            setbytes(nds, member[s], ot(party[s]) + ([("B", EGG_AT, EGG_BIT)] if egg and s == 1 else []))

    def put(a, n):
        s = nds.register("r2")
        k = nds.u16(s + 2)
        got["puts"].append((nds.register("r1"), list(struct.unpack(f"<{k}H", nds.read(s + 8, 2 * k)))))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, NUMBER): onnumber,
             sc.handler(nds, MATCH): lambda a, n: got.setdefault("591", frame[0]),
             sc.handler(nds, NICKNAME): lambda a, n: (got.setdefault("593", frame[0]), nds.hook("exec", PUT, put)),
             sc.CRY: lambda a, n: got["cries"].append((frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(60):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if len(got["cries"]) >= 5:
            break
    for a in list(hooks) + [PUT]:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    cases = {"party": (ran(nds, 12345, [345, 2345]), [12345, 1, 4, 0]),
             "box": (ran(nds, 12345, [11111, 7], (65, 12345)), [12345, 65, 5, 1]),
             "tie": (ran(nds, 12345, [345, 7], (65, 50345)), [12345, 0, 3, 0]),
             "egg": (ran(nds, 12345, [11111, 12345], None, True), [12345, 0, 0, 0])}
    for name, (g, want) in cases.items():
        answers = [c[1] for c in g["cries"][:4]]
        check(f"590 and 591, {name}", answers == want, answers)
    frames = [(g.get("591", -1) - g.get("at", 0), g["cries"][0][0] - g.get("591", 0)) for g, _ in cases.values()]
    check("591 in 590's frame; the cry after it 4 frames later", all(f == (0, 4) for f in frames), frames)
    g = cases["box"][0]
    puts = g["puts"]
    check("593 names the box slot as 214 names its copy", len(puts) == 2 and puts[0][0] == 0 and puts[1][0] == 1 and
          puts[0][1] == puts[1][1] and len(puts[0][1]) > 0, puts)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
