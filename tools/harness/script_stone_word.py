"""Commands 625, 626 and 819 (script-commands/600-699.md, Commands 625 and 626; 800-899.md, Command 819), Route 224's
stone, from the house state of script_commands.py as script_naming.py: the test-bed script's 73 is followed by
`625 0x800C`, `626 1`, `819 0`, `819 127`, then a cry of 0x800C and 2. Keys go to the naming screen from frame 160.
Save section 10 + 0x734 (block 0, RAM 0x0227E1B0, + 0x20C4 + 0x734) is set to a marker before. Checked, each from a
fresh load:
- A, A, Start, A (one letter, then OK): 0x800C is 0; section 10 + 0x734 holds that code and 0xFFFF; 626 puts the same
  letters into word slot 1 (0x0200B48C's slot r1, the string r2's letters from + 8);
- Start, A (OK with nothing typed): 0x800C is 1 and the section keeps the marker;
- 819: the byte at 0x021CB3C4 + 0x24 (sound player 1) is 0 as the second 819 starts and 127 at the cry.
About 1 min. usage: run.sh script_stone_word.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

WORD = 0x0227E1B0 + 0x20C4 + 0x734
WORD_LETTERS = 11
MARKER = [0x0130, 0x0131, 0xFFFF]
SET_SLOT = 0x0200B48C
STRING_LETTERS = 8
VOLUME = 0x021CB3C4 + 0x24
SCREEN_OPEN, FRAMES = 160, 700


def ran(nds: Nds, keys: list[str]) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    for i, c in enumerate(MARKER):
        nds.w16(WORD + 2 * i, c)
    frame, got = [0], {"slots": [], "volumes": []}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(625, 0x800C, 626) + bytes([1]) + words(819, 0, 819, 127, 76, 0x800C, 0, 2))

    def on626(addr, size):
        got["626"] = frame[0]

    def on_slot(addr, size):
        if "626" in got and "cry" not in got:
            s = nds.register("r2")
            got["slots"].append((nds.register("r1"), [nds.u16(s + 8 + 2 * i) for i in range(3)]))

    def on819(addr, size):
        got["volumes"].append(nds.u8(VOLUME))

    def oncry(addr, size):
        if "cry" not in got:
            got["cry"] = nds.register("r0")
            got["volumes"].append(nds.u8(VOLUME))
            got["word"] = [nds.u16(WORD + 2 * i) for i in range(3)]

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 626): on626, SET_SLOT: on_slot,
             sc.handler(nds, 819): on819, sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    plan = {SCREEN_OPEN + 20 * i: k for i, k in enumerate(keys)}
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f in plan:
            nds.hold(plan[f])
        elif f - 4 in plan:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    named = ran(nds, ["a", "a", "start", "a"])
    w = named.get("word", [])
    check("625 one letter", named.get("cry") == 0 and len(w) == 3 and w[1] == 0xFFFF and w[0] not in (0, 0xFFFF)
          and w != MARKER, {"cry": named.get("cry"), "word": [hex(c) for c in w]})
    check("626 slot 1", any(slot == 1 and letters[:2] == w[:2] for slot, letters in named["slots"]),
          [(s, [hex(c) for c in l]) for s, l in named["slots"]])
    check("819 0 then 127", named["volumes"][1:] == [0, 127], named["volumes"])
    kept = ran(nds, ["start", "a"])
    check("625 nothing typed", kept.get("cry") == 1 and kept.get("word") == MARKER,
          {"cry": kept.get("cry"), "word": [hex(c) for c in kept.get("word", [])]})
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
