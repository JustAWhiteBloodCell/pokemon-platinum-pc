"""Commands 433 and 434, clearing and setting bit 0x200 of a person's flag word (script-commands/400-499.md, Commands
433 and
434), from the house state of script_commands.py: the test-bed script after 73 is rewritten to the case's commands and
a cry, and the test-bed person's flag word (her record + 0) is read after 30 frames, with the top screen (the last 3
frames rendered, so the 3D scene is current). Checked, each from a fresh load:
- `434 0` sets bit 0x200 of her flag word (0xC021 to 0xC221), and the top screen changes: she is not drawn;
  `434 0x8004` with 0x8004 holding 0 does the same: the id is a value;
- `434 0` then `433 0` leaves the word and the top screen as they were: 433 clears the bit, and the game still finds
  her by her id while the bit is set;
- `434 1`, an id she does not have, leaves her word;
- `434 0xFF` sets the bit in the player's word and the top screen changes; `433 0xFF` after it leaves both as they were;
- each goes on in its own frame (the cry comes in 73's).
The explainer named the routines. About 1 min. usage: run.sh script_person_bit.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SHOW, HIDE, SET_NUMBER, CRY = 433, 434, 40, 76
FLAG_BIT = 0x200
PLAYER = 0xFF
OBJECTS, OBJECT_SIZE, OBJECT_COUNT, OBJECT_ID = 0x022A1A18, 0x128, 64, 8
FRAMES = 30
RENDERED = 3  # the last frames rendered, so the 3D scene of the last is current


def players_word(nds: Nds) -> int:
    """The flag word of the object with the player's id."""
    at = next(a for i in range(OBJECT_COUNT) if nds.u32((a := OBJECTS + i * OBJECT_SIZE)) and nds.u32(a + OBJECT_ID) == PLAYER)
    return nds.u32(at)


def ran(nds: Nds, script: bytes) -> tuple:
    """73's frame, the cry's frame, her flag word, the top screen and the player's word after FRAMES frames."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(addr, size):
        got["at"] = frame[0]
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1, render=1 if f >= FRAMES - RENDERED else 0)
    for a in hooks:
        nds.hook("exec", a, None)
    return got.get("at"), got.get("cry"), nds.u32(sc.HER_RECORD), nds.screens()[:len(nds.screens()) // 2], players_word(nds)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    at, cry, plain, plain_screen, players = ran(nds, b"")
    hidden = ran(nds, words(HIDE, 0))
    by_value = ran(nds, words(SET_NUMBER, 0x8004, 0) + words(HIDE, 0x8004))
    shown = ran(nds, words(HIDE, 0, SHOW, 0))
    other = ran(nds, words(HIDE, 1))
    check("434 0 sets bit 0x200 and changes the top screen",
          hidden[2] == plain | FLAG_BIT and plain & FLAG_BIT == 0 and hidden[3] != plain_screen, hex(hidden[2]))
    check("434 with the id in 0x8004 does the same", by_value[2] == hidden[2], hex(by_value[2]))
    check("434 0 then 433 0 leaves the word and the top screen", shown[2] == plain and shown[3] == plain_screen,
          hex(shown[2]))
    check("434 1 leaves her word", other[2] == plain, hex(other[2]))
    gone, back = ran(nds, words(HIDE, PLAYER)), ran(nds, words(HIDE, PLAYER, SHOW, PLAYER))
    check("434 0xFF sets the player's bit and changes the top screen",
          players & FLAG_BIT == 0 and gone[4] == players | FLAG_BIT and gone[2] == plain and gone[3] != plain_screen,
          (hex(players), hex(gone[4])))
    check("434 0xFF then 433 0xFF leaves the word and the top screen", back[4] == players and back[3] == plain_screen,
          hex(back[4]))
    check("each goes on in its own frame", all(r[0] == r[1] for r in (hidden, by_value, shown, other)),
          [(r[0], r[1]) for r in (hidden, by_value, shown, other)])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
