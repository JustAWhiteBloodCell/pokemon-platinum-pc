"""425's egg (script-commands/400-499.md, Command 425), from the house state of script_commands.py: the test-bed
script's 73 is rewritten to give a level-20 Ditto and a level-5 Turtwig, leave both, and run 425 with the waiting
egg's word written 0x2468ACE1 as 425 starts and the field generator written S. The party's new last member is read.
Checked: species Turtwig (the mother, Ditto the father), the personality the waiting word, an egg with friendship
Turtwig's egg cycles (personal + 0x13), a Poké Ball (D + 0x1B = 4), the egg place 2000 (B + 0x1C), the waiting word
0 after; its IVs as predicted from S: two draws give the IV word, then three stats from draws % 6, % 5, % 4 of those
left and a parent each from r % 2 of three more (slot 0 or 1), each copied from that parent's IVs (B + 0x10).
About 20 s. usage: run.sh day_care_egg.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_day_care as dc  # noqa: E402
import script_teach_move as tm  # noqa: E402
from nds import RNG_LCG, ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GIVE_EGG = 425
WAITING, SEED = 0x2468ACE1, 0x13572468
EGG_CYCLES_AT, POKE_BALL, EGG_PLACE = 0x13, 4, 2000


def sections(raw: bytes) -> dict:
    pid, _, check = struct.unpack_from("<IHH", raw)
    halves = tm.crypt(list(struct.unpack_from("<64H", raw, 8)), check)
    data = struct.pack("<64H", *halves)
    order = tm.ORDERS[(pid >> 13 & 31) % 24]
    out = {n: data[32 * order.index(n):32 * order.index(n) + 32] for n in "ABCD"}
    out["pid"] = pid
    return out


def lcg(state: int):
    while True:
        state = (state * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
        yield state >> 16


def predicted(parents: list) -> int:
    r = lcg(SEED)
    ivs = (next(r) & 0x7FFF) | (next(r) & 0x7FFF) << 15
    left, stats = list(range(6)), []
    for n in (6, 5, 4):
        stats.append(left.pop(next(r) % n))
    for stat in stats:
        parent = parents[next(r) % 2]
        ivs = (ivs & ~(0x1F << 5 * stat)) | (parent >> 5 * stat & 0x1F) << 5 * stat
    return ivs


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    def before_egg(n: Nds, got: dict):
        got["parents"] = [struct.unpack_from("<I", sections(n.read(dc.DAY_CARE + dc.SLOT * i, 0x88))["B"], 0x10)[0]
                          & 0x3FFFFFFF for i in range(2)]
        n.write(dc.DAY_CARE + dc.EGG, struct.pack("<I", WAITING))
        n.write(RNG_LCG, struct.pack("<I", SEED))
        return True

    script = (words(dc.GIVE, dc.DITTO, 20, 0, dc.R) + words(dc.GIVE, dc.TURTWIG, 5, 0, dc.R) + words(dc.LEAVE, 0xDDDD)
              + words(dc.LEAVE, 0xEEEE) + words(GIVE_EGG) + words(dc.CRY, dc.R, 0) + words(dc.END))
    g = dc.ran(nds, script, {GIVE_EGG: before_egg})
    count = nds.u32(tm.BLOCK0 + tm.PARTY_COUNT)
    e = sections(nds.read(tm.BLOCK0 + tm.PARTY + tm.ENTRY * (count - 1), 0x88))
    a, b, d = e["A"], e["B"], e["D"]
    species, friendship = struct.unpack_from("<H", a, 0)[0], a[0x0C]
    iv_word = struct.unpack_from("<I", b, 0x10)[0]
    got = {"species": species, "pid": hex(e["pid"]), "friendship": friendship, "egg bit": iv_word >> 30 & 1,
           "ball": d[0x1B], "place": struct.unpack_from("<H", b, 0x1C)[0], "waiting": nds.u32(dc.DAY_CARE + dc.EGG),
           "count": count, "before": g.get("count")}
    check("the egg: Turtwig, the waiting word, a Poké Ball, place 2000, the word cleared",
          species == dc.TURTWIG and e["pid"] == WAITING and got["egg bit"] == 1 and d[0x1B] == POKE_BALL
          and got["place"] == EGG_PLACE and got["waiting"] == 0 and count == g.get("count", 0) + 1, got)
    print("friendship", friendship, "moves", list(struct.unpack_from("<4H", b, 0)))
    parents = g.get("parents", [0, 0])
    check("its IVs: two draws, then three stats each from a slot", iv_word & 0x3FFFFFFF == predicted(parents),
          {"got": hex(iv_word & 0x3FFFFFFF), "predicted": hex(predicted(parents)), "parents": [hex(p) for p in parents]})
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
