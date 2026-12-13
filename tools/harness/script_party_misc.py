"""Commands 153, 442, 611, 562 and 581 (script-commands/100-199.md, Command 153; 400-499.md, Command 442; 600-699.md,
Command 611; 500-599.md, Commands 562 and 581), from the house state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to a gift (150) of the case's species at level 5, the case's command,
`38 0x800C 1`, a cry of 0x800C and 2. As the case's command starts, bytes of the member's sections may be set
(script_ribbons.py's setbytes); at the cry the cry's species less 1 and the member's sections and battle values are
read. The routine that puts a string in a message buffer (PUT, as in script_thirdstarter.py) is watched. Checked, each
from a fresh load:
- `153 0x800C M 0` gives 1 for a move the Turtwig knows (33, 110) and 0 for one it does not (1), and 0 for its own
  move when the member is an egg (B + 0x13 bit 6, the IV word's bit 30);
- `442 A 0` adds A to the friendship (A + 0x0C) up to 255, × 150 / 100 held a Soothe Bell (item 218 at A + 0x02),
  + 1 in ball 11 (D + 0x1B), + 1 when the egg place (D + 0x16, or B + 0x1C when D's is 0xBBA) is the zone's place (1);
  the met place (D + 0x18) gives nothing, and 442 0 adds nothing;
- `611 F` sets a Deoxys's form (B + 0x18 bits 3-7) to F and its stats to the form's; the cry is one frame after 611's;
- `562 1 K` puts entry K of message bank 535 in buffer 1 (the ribbon table's + 8 column holds K);
- `581 1 W` puts the phrase word W's text in buffer 1 (script::phraseWordEntry's bank and entry), and nothing
  for 0xFFFF;
- the others go on in their own frame.
The explainer named the routines and the fields. About 2 min. usage: run.sh script_party_misc.py ROM
"""
import pathlib
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import battle_turns as bt  # noqa: E402
import check_text as ct  # noqa: E402
import script_commands as sc  # noqa: E402
import script_ribbons as sr  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TURTWIG, DEOXYS = 387, 386
PUT = 0x0200B448
SOOTHE_BELL, LUXURY_BALL, FAR_AWAY = 218, 11, 0xBBA
BATTLE_AT, BATTLE_WORDS = 0x88, 50  # the entry's battle values, encrypted with the personality
STATS_AT = 8  # in them: maximum HP, attack, defence, speed, special attack, special defence (u16 each)
WORD_BANKS = [412, 648, 624, 611, 439, 440, 441, 442, 443, 444, 445]  # script/phrase_words.h's kWordBanks
WORD_COUNTS = [496, 468, 18, 124, 38, 38, 107, 104, 47, 32, 23]


def word_entry(w: int):
    for bank, count in zip(WORD_BANKS, WORD_COUNTS):
        if w < count:
            return bank, w
        w -= count
    return None


def sections(nds: Nds) -> dict:
    e = nds.read(bt.PARTY, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    s = bytes(struct.pack("<64H", *bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)))
    order = bt.ORDERS[(pid >> 13 & 31) % 24]
    out = {sec: s[32 * order.index(sec):32 * order.index(sec) + 32] for sec in "ABCD"}
    out["battle"] = struct.pack(f"<{BATTLE_WORDS}H", *bt.crypt(list(struct.unpack_from(f"<{BATTLE_WORDS}H", e, BATTLE_AT)), pid))
    return out


def ran(nds: Nds, asked: bytes, command: int, sets=(), species=TURTWIG) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(a, n):
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(150, species, 5, 0, 0x800D) + asked + words(38, 0x800C, 1, 76, 0x800C, 0, 2))

    def oncommand(a, n):
        if "at" not in got:
            got["at"] = frame[0]
            sr.setbytes(nds, 0, list(sets))
            got["before"] = sections(nds)

    def put(a, n):
        if "at" in got and "put" not in got:
            s = nds.register("r2")
            k = nds.u16(s + 2)
            got["put"] = (nds.register("r1"), list(struct.unpack(f"<{k}H", nds.read(s + 8, 2 * k))))

    def oncry(a, n):
        if "cry" not in got:
            got["cry"] = frame[0]
            got["value"] = nds.register("r0") - 1
            got["after"] = sections(nds)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): oncommand, sc.CRY: oncry, PUT: put}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["frames"] = got.get("cry", -99) - got.get("at", 0)
    return got


def main() -> int:
    rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    narc = Narc(rom.file(ids["msgdata/pl_msg.narc"]))
    banks = {}

    def entry(bank, n):
        if bank not in banks:
            banks[bank] = ct.read_bank(narc.member(bank))[1]
        e = banks[bank][n]
        return e[:e.index(0xFFFF)] if 0xFFFF in e else e

    h = rom.header
    arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
    names = [struct.unpack_from("<H", arm9, 0xF51AC + 12 * k + 8)[0] for k in range(80)]
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    knows = [(m, (g := ran(nds, words(153, 0x800C, m, 0), 153))["value"], g["frames"]) for m in (33, 110, 1)]
    check("153: the moves known", knows, [(33, 1, 0), (110, 1, 0), (1, 0, 0)])
    egg = ran(nds, words(153, 0x800C, 33, 0), 153, [("B", 0x13, 0x40)])
    check("153: an egg's", egg["value"], 0)

    def friendship(amount, sets, start=100):
        g = ran(nds, words(442, amount, 0), 442, [("A", 0x0C, start)] + sets)
        return g["after"]["A"][0x0C] - start if "after" in g else None, g["frames"]

    here = [("D", 0x16, 1), ("D", 0x17, 0)]  # hatched at place 1, the house's
    bell = [("A", 0x02, SOOTHE_BELL), ("A", 0x03, 0)]
    check("442 3", friendship(3, []), (3, 0))
    check("442 3, met here only", friendship(3, [("D", 0x18, 1), ("D", 0x19, 0)]), (3, 0))
    check("442 3, hatched here", friendship(3, here), (4, 0))
    check("442 3, hatched far away, B's place here",
          friendship(3, [("D", 0x16, FAR_AWAY & 0xFF), ("D", 0x17, FAR_AWAY >> 8), ("B", 0x1C, 1), ("B", 0x1D, 0)]), (4, 0))
    check("442 3, hatched at place 2", friendship(3, [("D", 0x16, 2), ("D", 0x17, 0)]), (3, 0))
    check("442 3, Soothe Bell", friendship(3, bell), (4, 0))
    check("442 5, Soothe Bell, Luxury Ball, hatched here", friendship(5, bell + here + [("D", 0x1B, LUXURY_BALL)]), (9, 0))
    check("442 0 adds nothing", friendship(0, here + [("D", 0x1B, LUXURY_BALL)]), (0, 0))
    check("442 200 from 250", friendship(200, [], 250), (5, 0))
    forms = []
    for f in (0, 1, 3):
        g = ran(nds, words(611, f), 611, species=DEOXYS)
        battle = g["after"]["battle"]
        forms.append((g["after"]["B"][0x18] >> 3, struct.unpack_from("<6H", battle, STATS_AT)[1:6], g["frames"]))
    check("611: the forms set, one frame", [(f, k) for f, _, k in forms], [(0, 1), (1, 1), (3, 1)])
    check("611: each form's own stats", len({s for _, s, _ in forms}), 3)
    print("     611 stats (attack, defence, speed, sp. attack, sp. defence):", [s for _, s, _ in forms])
    for k in (0, 24, 79):
        g = ran(nds, words(562) + bytes([1]) + words(k), 562)
        check(f"562 1 {k}", g.get("put"), (1, entry(535, names[k])))
    for w in (0, 500, 1100):
        bank, n = word_entry(w)
        g = ran(nds, words(581, 1, w), 581)
        check(f"581 1 {w}: bank {bank} entry {n}", g.get("put"), (1, entry(bank, n)))
    g = ran(nds, words(581, 1, 0xFFFF), 581)
    check("581 1 0xFFFF", (g.get("put") or (1, []))[1], [])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
