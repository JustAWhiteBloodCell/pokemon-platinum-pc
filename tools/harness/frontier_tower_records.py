"""The Battle Tower's set end (frontier-scripts.md, The Battle Tower's 132: 0x25, 0x26, 0x27, 0x2E), from the house state
of script_commands.py: as 73 starts, the mode's records (Frontier record 2 M best, 2 M + 1 current, section 23 + 4 M),
the points record (section 23 + 0x954: BP, rank, flags with the mode's "streak runs" bit, the mode's counter) are set,
and the test-bed script runs `475 0 M`, 504 and 708 5. As the scene's first 132 starts, W + 0xD (won) and bits 1-2 of
W + 0x10 (a print) are set and the command is overwritten with a list of cases, each result copied to a field
variable. Checked against the engine's rules (script/tower_records.cpp): with s = W + 0x1A + W + 0xD,
- 0x25 (lost): best = max(best, s), current = s, the "streak runs" bit and the mode's counter cleared, game record 0x1D
  gains W + 0xD and 0xF gains 1; 0x26 (won): the same with the bit set, the counter + 1, 0x1D gaining 7 and the score
  event 0xE's points; either way, in modes 1-3 with s at least 50, bit 4 of W + 0x10;
- 0x27: the challenge record's first byte gets bit 1 (saved) over the mode, + 2 the battle, + 8 the slots, + 0xC the
  trainers, + 0x28 the generator;
- 0x2E: the points by the counter (after the set's end): [0, 3, 3, 4, 4, 5, 5] and 7 past them, 20 with a print; BP
  gain them, at most 9,999, and game record 0x44 gains them all; R gets them.
About 1 min. usage: run.sh frontier_tower_records.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
import script_tower_work as tw  # noqa: E402
from card_picture import RECORDS, RECORDS_SIZE, crypt  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TOWER_SCENE, CASE, COPY, END = 5, 132, 61, 1
LOST, WON, KEEP, POINTS_CASE = 0x25, 0x26, 0x27, 0x2E
OUT = 0x4050
BLOCK0 = 0x0227E1B0
POINTS, CHALLENGE = 0x954, 0x8E0


def game_records(nds: Nds) -> dict:
    plain = bytearray(nds.read(BLOCK0 + RECORDS, RECORDS_SIZE))
    crypt(plain, struct.unpack_from("<I", plain, 0x1B8)[0])
    return {r: struct.unpack_from("<I", plain, 4 * r)[0] for r in (1, 0xF, 0x1D, 0x44)}


def state(nds: Nds, mode: int) -> dict:
    s23 = tw.section(nds, 23)
    return {"best": nds.u16(s23 + 4 * mode), "current": nds.u16(s23 + 4 * mode + 2),
            "points": nds.read(s23 + POINTS, 0x18).hex(), "challenge": nds.read(s23 + CHALLENGE, 0x3C).hex(),
            "game": game_records(nds), "snapshot0": nds.read(s23 + 0xA14, 8).hex(), "snapshot1": nds.read(s23 + 0x96C, 8).hex()}


def ran(nds: Nds, by: dict, mode: int, best: int, current: int, bp: int, counter: int, won: int, print_bits: int,
        cases: list) -> dict:
    got = {"fs": None, "done": False}

    def on73(addr, size):
        if got["fs"] is not None:
            return
        got["fs"] = nds.u32(nds.register("r0") + tw.FIELD_SYSTEM)
        s23 = tw.section(nds, 23)
        nds.write(s23 + 4 * mode, struct.pack("<HH", best, current))
        rec = s23 + POINTS
        nds.write(rec, struct.pack("<H", bp))
        nds.write(rec + 8, struct.pack("<H", nds.u16(rec + 8) | 1 << (8 + mode)))
        nds.write(rec + 0xA + 2 * mode, struct.pack("<H", counter))
        got["start"] = state(nds, mode)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(tw.MAKE, 0, mode, ff.CLOSE_MAP, ff.FRONTIER) +
                  bytes([TOWER_SCENE]) + words(ff.END))

    def on132(addr, size):
        if got["done"]:
            return
        got["done"] = True
        w = nds.u32(got["fs"] + tw.WORK)
        nds.write(w + 0xD, bytes([won]))
        nds.write(w + 0x10, bytes([nds.u8(w + 0x10) & ~6 | print_bits << 1]))
        got["w"] = {"streak": nds.u16(w + 0x1A), "sets": nds.u16(w + 0x1C), "flags": nds.u8(w + 0x10)}
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == CASE)
        program = b"".join(words(CASE, s, 0, 0x8000 + i, COPY, OUT + i, 0x8000 + i) for i, s in enumerate(cases))
        nds.write(pc - 2, program + words(END))

    at132 = next(a for a, k in by.items() if k == CASE)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", at132, on132)
    nds.hold("a")
    for f in range(150):
        if f == 4:
            nds.hold()
        nds.run(1)
    nds.hook("exec", sc.handler(nds, 73), None)
    nds.hook("exec", at132, None)
    w = nds.u32(got["fs"] + tw.WORK)
    return {"start": got["start"], "w": got["w"], "end": state(nds, mode), "random": nds.u32(w + 8),
            "battle": nds.u8(w + 0xC),
            "results": [nds.u16(sc.variable(OUT + i)) for i in range(len(cases))],
            "w_after": {"flags": nds.u8(w + 0x10), "won": nds.u8(w + 0xD)}}


BY_SETS, PAST_SETS, PRINT_POINTS = [0, 3, 3, 4, 4, 5, 5], 7, 20
SCORE_POINTS, WON_EVENT = 0xE5C68, 0xE


def main() -> int:
    rom = Path(sys.argv[1]).read_bytes()
    by = ff.handlers(rom)
    off, _, ram, _ = struct.unpack_from("<IIII", rom, 0x20)
    won_score = struct.unpack_from("<H", rom, off + SCORE_POINTS + 2 * WON_EVENT)[0]
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}" + ("" if ok else f" (predicted {want})"), flush=True)

    for name, mode, best, current, bp, counter, won, pr, cases in (
            ("lost", 0, 30, 10, 100, 2, 3, 0, [LOST, KEEP, POINTS_CASE]),
            ("won", 0, 30, 10, 100, 2, 7, 0, [WON, KEEP, POINTS_CASE]),
            ("won print", 0, 5, 14, 9990, 0, 7, 1, [WON, POINTS_CASE]),
            ("won mode 1 at 50", 1, 40, 49, 0, 7, 7, 0, [WON, POINTS_CASE]),
            ("lost mode 1 at 50", 1, 40, 49, 0, 7, 3, 0, [LOST, POINTS_CASE])):
        got = ran(nds, by, mode, best, current, bp, counter, won, pr, cases)
        a, b = got["start"], got["end"]
        is_won = WON in cases
        streak = current + won
        sets = min(counter + 1, 0xFFFE) if is_won else 0
        points = PRINT_POINTS if pr else (BY_SETS[sets] if sets < len(BY_SETS) else PAST_SETS)
        start_points = bytes.fromhex(a["points"])
        flags = struct.unpack_from("<H", start_points, 8)[0]
        flags = flags | 1 << (8 + mode) if is_won else flags & ~(1 << (8 + mode))
        want_points = bytearray(start_points)
        struct.pack_into("<HHH", want_points, 0, min(bp + points, 9999), struct.unpack_from("<H", start_points, 2)[0],
                         struct.unpack_from("<H", start_points, 4)[0])
        struct.pack_into("<H", want_points, 8, flags)
        struct.pack_into("<H", want_points, 0xA + 2 * mode, sets)
        check(f"{name}: the records", (b["best"], b["current"]), (max(best, streak), streak))
        check(f"{name}: the points record", b["points"], want_points.hex())
        check(f"{name}: game records 0xF, 0x1D, 0x44 and the score gained",
              {k: b["game"][k] - a["game"][k] for k in a["game"]},
              {1: won_score if is_won else 0, 0xF: 1, 0x1D: 7 if is_won else won, 0x44: points})
        check(f"{name}: 0x2E's R", got["results"][-1], points)
        check(f"{name}: bit 4 of W + 0x10", got["w_after"]["flags"] >> 4 & 1, int(1 <= mode <= 3 and streak >= 50))
        if KEEP in cases:
            want = bytearray(0x3C)
            want[0] = mode << 2 | 2
            want[2] = got["battle"]
            want[8:0xC] = b"\xff" * 4
            want[0xC:0x28] = b"\xff" * 0x1C
            struct.pack_into("<I", want, 0x28, got["random"])
            check(f"{name}: 0x27's challenge record", b["challenge"], want.hex())
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
