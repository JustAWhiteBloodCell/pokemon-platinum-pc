"""Command 782, the phrase screen (script-commands/700-799.md, Command 782), from the house state of
script_commands.py: as the
test-bed script's 73 starts, V (a saved variable, 0x4080) is set to 0x1234 and the script after 73 is rewritten to
`782 V` and a cry. Keys are held 2 frames. Checked, each from a fresh load:
- the screen (a phrase of words with CONFIRM and CANCEL, read off the screen) stays open with no key: no cry 600
  frames on, V still 0x1234;
- B, then up and A on the question that follows, quits it: V 0, and save block 0 differs from a confirm only in V and
  the play time;
- down to CONFIRM, then A twice: V 1;
- A, down, right and A (the STATUS words), A on the first word, then down to CONFIRM and A twice: V 1, and the u16 at
  block 0 + 0x281C (section 10 + 0x758) differs from a quit's.
- Right, then CONFIRM: the sentence at + 0x281A is the next; five Rights reach one without a slot, saved without words;
- a phrase of kind 2 written before 782 is saved as it was, and one with two words on a sentence with one slot loses the
  second.
The explainer named the routines. About 2 min. usage: run.sh script_phrase_screen.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PHRASE, CRY = 782, 76
V, BEFORE = sc.LEFT_SIGN, 0x1234
BLOCK0, BLOCK_SIZE, PLAY_TIME = 0x0227E1B0, 0x20000, range(0x8A, 0x8E)
FIRST_WORD, SAVED_PHRASE = 0x281C, 0x2818
NONE = 0xFFFF
QUIT = {200: "b", 240: "up", 280: "a"}
CONFIRM = {200: "down", 240: "a", 300: "a"}
EDIT = {200: "a", 240: "down", 260: "right", 280: "a", 320: "a", 400: "down", 440: "a", 500: "a"}
TURN = {200: "right", **{at + 40: key for at, key in CONFIRM.items()}}
BARE = {**{200 + 24 * n: "right" for n in range(5)}, **{at + 160: key for at, key in CONFIRM.items()}}


def ran(nds: Nds, keys: dict, frames: int = 800, phrase: tuple = ()) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    if phrase:
        nds.write(BLOCK0 + SAVED_PHRASE, words(*phrase))
    nds.write(sc.variable(V), words(BEFORE))
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(PHRASE, V) + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, s: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f in keys:
            nds.hold(keys[f])
        if f - 2 in keys:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["v"] = nds.u16(sc.variable(V))
    got["save"] = nds.read(BLOCK0, BLOCK_SIZE)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    variable_at = sc.variable(V) - BLOCK0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    def differ(a: bytes, b: bytes) -> set[int]:
        return {i for i in range(len(a)) if a[i] != b[i]} - set(PLAY_TIME) - {variable_at, variable_at + 1}

    open_ = ran(nds, {}, 600)
    check("no key: still open 600 frames on, V unchanged", "cry" not in open_ and open_["v"] == BEFORE, open_.get("v"))
    quit_, confirm, edit = ran(nds, QUIT), ran(nds, CONFIRM), ran(nds, EDIT)
    check("B, up, A quits: V 0", "cry" in quit_ and quit_["v"] == 0, quit_.get("v"))
    check("CONFIRM: V 1, nothing else of block 0 changed but the play time",
          "cry" in confirm and confirm["v"] == 1 and not differ(confirm["save"], quit_["save"]),
          (confirm.get("v"), sorted(map(hex, differ(confirm["save"], quit_["save"])))))
    check("a word changed, then CONFIRM: V 1, block 0 + 0x281C changed and nothing else",
          "cry" in edit and edit["v"] == 1
          and bool(differ(edit["save"], quit_["save"]))
          and differ(edit["save"], quit_["save"]) <= {FIRST_WORD, FIRST_WORD + 1},
          (edit.get("v"), sorted(map(hex, differ(edit["save"], quit_["save"])))))
    word = 0x501
    for name, keys, first, want in (
            ("Right turns the sentence", TURN, (), (4, 1, word, NONE)),
            ("a sentence without a slot keeps no word", BARE, (), (4, 5, NONE, NONE)),
            ("another kind stays", CONFIRM, (2, 3, 0x459, NONE), (2, 3, 0x459, NONE)),
            ("a word without a slot goes", CONFIRM, (4, 0, 0x459, 0x473), (4, 0, 0x459, NONE))):
        got = ran(nds, keys, phrase=first)
        saved = got["save"][SAVED_PHRASE:SAVED_PHRASE + 8]
        check(f"{name}: V 1, the phrase {want}", got["v"] == 1 and saved == words(*want), (got["v"], saved.hex()))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
