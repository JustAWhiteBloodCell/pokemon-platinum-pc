"""Commands 585, 682 and 684 (script-commands/500-599.md, Command 585; 600-699.md, Commands 682 and 684), from the
house state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to the case's
commands, then cries of 0x8000 to 0x8002. The words are phrase-word ids, each bank's first id after the ones before
in the phrase screen's order (field-menus.md, The phrase screen). Checked, each from a fresh load:
- 585's list is the u32s of pms_aikotoba.narc's member 0, low 16 bits a word id. Four words made from the trainer id
  (save section 1 + 0x14) and a wallpaper L by the explainer's inverse of the decoder give L + 1, and bit L of the
  byte at block 1 + 0x121C6 is set; the same words again give 0. The XOR's key is b3's high nibble in both halves,
  not its nibbles swapped as the explainer read: hooks on the rotate (0x02247830) saw keys 0x22, 0x00 and 0xEE for
  b3 0x23, 0x08 and 0xE4, and the inverse with the swap was refused. One word changed, or a word not in the list, gives
  0xFF and sets no bit. L 0, 3 and 7.
- 682: the four words whose texts fill bank 372's entry 1 to equal its entry 0 (found by splitting entry 0 at entry
  1's characters between its slots and looking each piece up among the word banks) give 1; the last word changed
  gives 0.
- 684 sets save section 0's byte + 0x48 from 0 to 1.
- 585's and 684's next command runs in their frame; after two 682s the cry came 2 frames after the first.
The explainer read the routines and gave the inverse. About 1 min. usage: run.sh script_tv_phrases.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import check_text as ct  # noqa: E402
import script_commands as sc  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PASSWORD, FIXED, FIXED_SET = 585, 682, 684
SAVE = 0x0227E1B0 - 0x14
WALLPAPERS = 0x0228B0DC + 0x121C6  # block 1 in RAM + 0x121C6
FIXED_BANK, SLOT_COMMAND, COMMAND, END = 372, 0x11C, 0xFFFE, 0xFFFF
FLAG_AT = 0x48  # in save section 0
TRAINER_AT = 0x14  # the trainer id in save section 1: the profile at + 4, its id at + 0x10
# The phrase screen's word banks in the ids' order, and how many ids each takes (phrase_view.cpp, field-menus.md).
WORD_BANKS = [(412, 496), (648, 468), (624, 18), (611, 124), (439, 38), (440, 38), (441, 107), (442, 104), (443, 47),
              (444, 32), (445, 23)]


def section(nds: Nds, n: int) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n)


def rotate(b: list, count: int, left: bool) -> list:
    """The bytes as one big-endian number, rotated by `count` bits."""
    bits = 8 * len(b)
    v = int.from_bytes(bytes(b), "big")
    count %= bits
    v = (v << count | v >> (bits - count)) if left else (v >> count | v << (bits - count))
    return list((v & (1 << bits) - 1).to_bytes(len(b), "big"))


def phrase(listed: list, trainer: int, wallpaper: int) -> list:
    """The explainer's inverse of 585's decoder: four word ids that decode to `wallpaper` for `trainer`."""
    hi, lo = trainer >> 8, trainer & 0xFF
    b0 = 0x60 | wallpaper
    b = [b0, hi ^ b0, lo ^ b0, (b0 + hi) * lo & 0xFF]
    b[:3] = rotate(b[:3], b[3] & 0xF, True)
    key = (b[3] >> 4) * 0x11  # b3's high nibble in both halves, as the game's XOR was seen (not its nibbles swapped)
    b[:3] = [x ^ key for x in b[:3]]
    b = rotate(b, 5, True)
    n = [b[0]]
    for k in range(1, 4):
        n.append((n[-1] + b[k]) % len(listed))
    return [listed[i] for i in n]


def fixed_words(rom: Rom) -> list:
    ids = {p: i for i, p in rom.names.items()}
    messages = Narc(rom.file(ids["msgdata/pl_msg.narc"]))
    entry0, entry1 = (m[:m.index(END)] for m in ct.read_bank(messages.member(FIXED_BANK))[1][:2])
    # Entry 1: a slot command (COMMAND, SLOT_COMMAND, 2, slot, 0), then the characters to the next slot.
    seps, i = [], 0
    while i < len(entry1):
        assert entry1[i] == COMMAND and entry1[i + 1] == SLOT_COMMAND, entry1[i:i + 5]
        i += 5
        j = i
        while j < len(entry1) and entry1[j] != COMMAND:
            j += 1
        seps.append(entry1[i:j])
        i = j
    pieces, rest = [], list(entry0)
    for s in seps:
        if not s:
            pieces.append(rest)
            rest = []
            continue
        k = next(k for k in range(len(rest)) if rest[k:k + len(s)] == s)
        pieces.append(rest[:k])
        rest = rest[k + len(s):]
    by_text, first = {}, 0
    for bank, count in WORD_BANKS:
        for e, m in enumerate(ct.read_bank(messages.member(bank))[1][:count]):
            by_text.setdefault(tuple(m[:m.index(END)] if END in m else m), first + e)
        first += count
    return [by_text[tuple(p)] for p in pieces]


def ran(nds: Nds, build) -> dict:
    """build(trainer id) gives the commands; returns the cries' values and frames and the bytes before and after."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {"cries": []}, [0]

    def on73(a, n):
        got["trainer"] = nds.u16(section(nds, 1) + TRAINER_AT)
        got["walls0"], got["flag0"] = nds.u8(WALLPAPERS), nds.u8(section(nds, 0) + FLAG_AT)
        script = build(got["trainer"]) + b"".join(words(76, v, 0) for v in range(0x8000, 0x8003)) + words(2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got["cries"].append((frame[0], nds.register("r0")))}
    for c in (PASSWORD, FIXED, FIXED_SET):
        hooks[sc.handler(nds, c)] = lambda a, n, c=c: got.setdefault(c, frame[0])
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(60):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if len(got["cries"]) >= 3:
            break
    got["walls"], got["flag"] = nds.u8(WALLPAPERS), nds.u8(section(nds, 0) + FLAG_AT)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    raw = Narc(rom.file(ids["resource/eng/pms_aikotoba/pms_aikotoba.narc"])).member(0)
    listed = [w & 0xFFFF for w in struct.unpack(f"<{len(raw) // 4}I", raw)]
    fixed = fixed_words(rom)
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    print(f"     the list: {len(listed)} words, ids {min(listed)}-{max(listed)}; 682's words {fixed}", flush=True)
    in_frame = []
    for wall in (0, 3, 7):
        g = ran(nds, lambda t, wall=wall: b"".join(words(PASSWORD, v, *phrase(listed, t, wall)) for v in (0x8000, 0x8001)))
        cries = [c[1] for c in g["cries"]]
        check(f"585 wallpaper {wall}, twice", cries[:2] == [wall + 1, 0] and g["walls0"] >> wall & 1 == 0 and
              g["walls"] == g["walls0"] | 1 << wall, (cries, g["trainer"], g["walls0"], g["walls"]))
        in_frame.append(g["cries"][0][0] == g[PASSWORD])
    g = ran(nds, lambda t: words(PASSWORD, 0x8000, *phrase(listed, t, 2)[:3], listed[0] if phrase(listed, t, 2)[3] !=
                                 listed[0] else listed[1]) + words(PASSWORD, 0x8001, 1, 2, 3, 4))
    cries = [c[1] for c in g["cries"]]
    check("585 one word changed, words not listed", cries[:2] == [0xFF, 0xFF] and g["walls"] == g["walls0"], cries)
    g = ran(nds, lambda t: words(FIXED, 0x8000, *fixed) + words(FIXED, 0x8001, *fixed[:3], fixed[3] ^ 1))
    cries = [c[1] for c in g["cries"]]
    check("682 the phrase, then the last word changed", cries[:2] == [1, 0], cries)
    print("     682's frames to its cry:", g["cries"][0][0] - g[FIXED], flush=True)
    g = ran(nds, lambda t: words(FIXED_SET))
    check("684 sets section 0 + 0x48", (g["flag0"], g["flag"]) == (0, 1), (g["flag0"], g["flag"]))
    in_frame.append(g["cries"][0][0] == g[FIXED_SET])
    check("the cries in the command's frame", all(in_frame), in_frame)
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
