"""Commands 771, 772 and 773 (script-commands/700-799.md, Commands 771, 772 and 773), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to gifts (150) of Rotom (479)
and maybe Turtwig (387), then the commands asked and cries of their answers. As the first command asked starts,
members' bytes are set (script_ribbons.py's setbytes): the form (section B + 0x18 bits 3-7), the four moves (B + 0x00)
and their PP (B + 0x08), or the egg bit (B + 0x13 bit 6). At the cries the party's sections are read. Checked, each from
a fresh load:
- 771 C F: a Rotom of form 0 gives 0 and 0xFF; one of form 3 gives 1 and its slot; a Rotom egg of form 3 is not
  counted; two of forms 2 and 5 give 2 and the first's slot;
- 773 S V gives member S's form;
- 772 P S 0 N on a Rotom: a slot holding a form move (0x020F057C: none, 315, 56, 59, 403, 437 for forms 0-5) gets
  form N's, or with form 0 loses it and the moves after it move up; with no form move, the first empty slot gets it,
  else slot S; a slot 0 left empty gets 84; the form becomes N; on another species nothing changes;
- the new move has its full PP, the moves moved up keep theirs;
- none waits: each one's cry comes in its frame or the next (771 0, 1, 0, 0, 0 and 1 frames for 1 to 6 members, as the
  work runs past the frame's end; 772 1).
The explainer named the routines and the table. About 2 min. usage: run.sh script_rotom.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_ribbon_give as rg  # noqa: E402
import script_ribbons as sr  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ROTOM, TURTWIG = 479, 387
COUNT, CHANGE, FORM = 771, 772, 773
FORM_AT, EGG_AT, EGG_BIT, MOVES_AT, PP_AT = 0x18, 0x13, 0x40, 0x00, 0x08


def member(slot: int, form=None, moves=None, egg=False) -> tuple:
    sets = []
    if form is not None:
        sets.append(("B", FORM_AT, form << 3))
    if moves is not None:
        for i, m in enumerate(moves):
            sets += [("B", MOVES_AT + 2 * i, m & 0xFF), ("B", MOVES_AT + 2 * i + 1, m >> 8), ("B", PP_AT + i, 5 if m else 0)]
    if egg:
        sets.append(("B", EGG_AT, EGG_BIT))
    return slot, sets


def ran(nds: Nds, asked: bytes, first: int, members: list, species=(ROTOM,)) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {"cries": []}, [0]

    def on73(a, n):
        gifts = b"".join(words(150, s, 20, 0, 0x800D) for s in species)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, gifts + asked + words(76, 1, 0, 2))

    def oncommand(a, n):
        if "at" not in got:
            got["at"] = frame[0]
            for slot, sets in members:
                sr.setbytes(nds, slot, sets)

    def oncry(a, n):
        got["cries"].append((frame[0], nds.register("r0")))
        got["party"] = [rg.sections(nds, s) for s in range(len(species))]

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, first): oncommand, sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if got["cries"] and got["cries"][-1][1] == 1:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def moves_form(secs: dict) -> tuple:
    b = secs["B"]
    return list(struct.unpack_from("<4H", b, MOVES_AT)), b[FORM_AT] >> 3, list(b[PP_AT:PP_AT + 4])


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    count = words(COUNT, 0x8003, 0x800C, 76, 0x8003, 0, 76, 0x800C, 0)

    def counted(members, species=(ROTOM,)):
        g = ran(nds, count, COUNT, members, species)
        return [c[1] for c in g["cries"][:2]], g["cries"][0][0] - g["at"] if g["cries"] else None

    got = [counted([member(0, 0)]), counted([member(0, 3)]), counted([member(1, 3)], (TURTWIG, ROTOM)),
           counted([member(0, 3, egg=True)]), counted([member(1, 2), member(2, 5)], (TURTWIG, ROTOM, ROTOM))]
    check("771 counts the Rotom not of form 0", [g[0] for g in got] ==
          [[0, 0xFF], [1, 0], [1, 1], [0, 0xFF], [2, 1]], got)
    sizes = [counted([member(0, 3)], (ROTOM,) + (TURTWIG,) * k)[1] for k in range(6)]
    check("771's cry within a frame, for 1 to 6 members", all(k in (0, 1) for k in sizes), sizes)
    g = ran(nds, words(FORM, 0, 0x8003, 76, 0x8003, 0), FORM, [member(0, 4)])
    check("773 gives the form", [c[1] for c in g["cries"][:1]] == [4] and g["cries"][0][0] == g["at"], g["cries"])
    cases = [  # (form, moves, new form, S) -> (moves, form, PP); the gifts' moves have PP 5, 84 has 30, 403 20, 315 5
        ((2, [56, 84, 0, 0], 0, 3), ([84, 0, 0, 0], 0, [5, 0, 0, 0])),
        ((1, [315, 0, 0, 0], 0, 3), ([84, 0, 0, 0], 0, [30, 0, 0, 0])),
        ((3, [33, 59, 45, 98], 0, 3), ([33, 45, 98, 0], 0, [5, 5, 5, 0])),
        ((0, [33, 45, 52, 98], 4, 1), ([33, 403, 52, 98], 4, [5, 20, 5, 5])),
        ((0, [33, 0, 0, 0], 4, 3), ([33, 403, 0, 0], 4, [5, 20, 0, 0])),
        ((3, [33, 45, 59, 98], 4, 0), ([33, 45, 403, 98], 4, [5, 5, 20, 5])),
        ((5, [437, 45, 0, 0], 1, 3), ([315, 45, 0, 0], 1, [5, 5, 0, 0])),
    ]
    wrong = []
    for (form, moves, new, s), want in cases:
        g = ran(nds, words(CHANGE, 0, s, 0, new), CHANGE, [member(0, form, moves)])
        m, f, pp = moves_form(g["party"][0])
        if (m, f, pp) != want or g["cries"][0][0] - g["at"] > 1:
            wrong.append(((form, moves, new, s), (m, f, pp)))
        print(f"     {form} {moves} -> {new}: {m} form {f} pp {pp} frames {g['cries'][0][0] - g['at']}", flush=True)
    check("772 swaps the form move", wrong == [], wrong)
    g = ran(nds, words(CHANGE, 1, 3, 0, 4), CHANGE, [member(1, None, [33, 45, 0, 0])], (ROTOM, TURTWIG))
    check("772 leaves another species", moves_form(g["party"][1])[:2] == ([33, 45, 0, 0], 0),
          moves_form(g["party"][1]))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
