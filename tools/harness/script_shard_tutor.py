"""Commands 741 and 743-747, the shard move tutor (script-commands/700-799.md, Commands 741 and 743-747), from the house
state of script_commands.py: as the test-bed script's 73 starts, the field generator is pinned and the script after 73
rewritten to a gift (150) of a Turtwig (387) at level 22, then the commands under test and a cry of 0x8000 (the last
cry: 743's summary plays the member's own). The tables are read from overlay 5: the tutor's rows at 0x02200CE4 (38 of
12 bytes: move, four shard costs, two unused bytes, u32 group) and the species' bits at 0x02200EAC (5 bytes a row, row
species - 1, bit i of byte g for tutor row 8g + i). Checked:
- 741 0 T: 1 when the Turtwig's bits allow a group-T move it does not know, for each group;
- 746 M: 0 with no shards, 1 after 123 gives the move's costs of items 72-75; after 747 M, 746 gives 0 again;
- 745 0 1 M: slot 1 holds M (its PP not 0);
- 743 0 M, 744: B pressed from frame 120 gives 4.
usage: run.sh script_shard_tutor.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

GIVE, GIVE_ITEM, CAN_LEARN, SUMMARY, PICKED, WRITE, AFFORD, PAY, CRY = 150, 123, 741, 743, 744, 745, 746, 747, 76
TURTWIG, LEVEL = 387, 22
TUTOR, TUTOR_ROWS, SPECIES_BITS, ROW_BYTES = 0x02200CE4, 38, 0x02200EAC, 5
SHARDS = (72, 73, 74, 75)
FIRST_B, FRAMES = 120, 900
BACK = 4


def member_moves(nds: Nds) -> tuple:
    e = nds.read(bt.PARTY, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    s = bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)
    b = 16 * bt.ORDERS[(pid >> 13 & 31) % 24].index("B")
    return s[b:b + 4], [s[b + 4] & 0xFF, s[b + 4] >> 8, s[b + 5] & 0xFF, s[b + 5] >> 8]


def ran(nds: Nds, tail: bytes, press_b: bool = False) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"cries": []}

    def on73(addr, size):
        nds.pin_rng(1)
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(GIVE, TURTWIG, LEVEL, 0, 0x800C) + tail + words(CRY, 0x8000, 0, 2))

    def oncry(addr, size):
        got["cries"].append(nds.register("r0"))
        if "moves" not in got:
            got["moves"] = member_moves(nds)
            got["rows"] = [struct.unpack_from("<H4B2xI", nds.read(TUTOR + 12 * i, 12)) for i in range(TUTOR_ROWS)]
            got["bits"] = nds.read(SPECIES_BITS + ROW_BYTES * (TURTWIG - 1), ROW_BYTES)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES if press_b else 60):
        if f == 4:
            nds.hold()
        if press_b and f >= FIRST_B and f % 20 == 0:
            nds.hold("b")
        elif press_b and f >= FIRST_B and f % 20 == 2:
            nds.hold()
        nds.run(1)
        if got["cries"] and not press_b:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["value"] = got["cries"][-1] if got["cries"] else None
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {what}", flush=True)

    base = ran(nds, words(CAN_LEARN, 0, 0, 0x8000))
    rows, bits, (known, _) = base["rows"], base["bits"], base["moves"]
    learnable = [i for i in range(TUTOR_ROWS) if bits[i // 8] >> (i % 8) & 1]
    print(f"Turtwig: moves {known}, tutor rows it can learn {[rows[i][0] for i in learnable]}", flush=True)
    for group in range(3):
        want = int(any(rows[i][5] == group and rows[i][0] not in known for i in learnable))
        got = base["value"] if group == 0 else ran(nds, words(CAN_LEARN, 0, group, 0x8000))["value"]
        check(got == want, f"741 0 {group} gave {got}, want {want}")
    move, *costs, _ = next(r for r in rows if any(r[1:5]))
    check(ran(nds, words(AFFORD, move, 0x8000))["value"] == 0, f"746 {move} with no shards gave 0")
    given = b"".join(words(GIVE_ITEM, item, n, 0x8001) for item, n in zip(SHARDS, costs) if n)
    afford = ran(nds, given + words(AFFORD, move, 0x8000))["value"]
    check(afford == 1, f"746 {move} after its costs {costs} were given gave {afford}")
    paid = ran(nds, given + words(PAY, move) + words(AFFORD, move, 0x8000))["value"]
    check(paid == 0, f"747 {move} then 746 gave {paid}")
    written = ran(nds, words(WRITE, 0, 1, move))
    after, pp = written["moves"]
    check(after[1] == move and pp[1] > 0 and after[0] == known[0], f"745 0 1 {move} left moves {after}, PP {pp}")
    picked = ran(nds, words(SUMMARY, 0, move) + words(PICKED, 0x8000), press_b=True)
    check(picked["value"] == BACK, f"743 0 {move}, 744 after B gave {picked['value']} (cries {picked['cries']})")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
