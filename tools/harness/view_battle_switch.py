#!/usr/bin/env python3
"""The player's switch in a single battle (docs/design/battle-view.md, The player's switch): trainer 195 begun by 229
from two-wild-interp.dst, the save's party of two kept. Per case, the foe's HP, its full HP and the HP the battle
remembers of it are written at the menu, then Pokémon, the second member and SHIFT are touched. Checked: the line that
calls back and the one that sends out, by that HP; and in frames: from the first line to the sound that takes the
fighter back, to the second line, to the ball's opening, to the cry and to the next line read; and that the HP remembered is then the foe's own. In "fallen" the fighter
has 1 HP and the foe uses Tackle, and the member is picked with no call back.
Interpreter, about 10 min for all. usage: run.sh tools/harness/view_battle_switch.py ROM [CASE...]"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from audio_play import playing  # noqa: E402
from battle_force import BATTLERS, BATTLER_SIZE, MOVE_IDS, MOVE_SLOTS, STATES  # noqa: E402
from battle_turns import HP, MAX_HP, MOVES, POKEMON_BUTTON, PP, SECOND_MEMBER, SHIFT_BUTTON  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import patched, words  # noqa: E402

FETCH = 0x0200B1EC
SEEN_HP = BATTLERS - 0x2D40 + 0x3122   # the foe's HP when anyone last came in
BLOCK0, PARTY_SECTION, PARTY_BYTES = 0x0227E1B0, 0x98, 0x598
MENU, TRAINER, TACKLE = 921, 195, 33
FOE = BATTLERS + BATTLER_SIZE
OPENS, CRY = 0x706, 2
SENDS, BACKS = range(979, 984), range(984, 989)
# Per case: the HP remembered, the foe's HP and full HP; the two lines; the frames as above, None: not checked.
CASES = {
	"same": (100, 100, 100, (984, 979), (133, 95, 124, 45, 67)),
	"a little": (100, 99, 141, (985, 980), None),
	"a quarter": (100, 75, 166, (988, 981), None),
	"half": (100, 50, 250, (986, 983), None),
	"most": (100, 25, 300, (987, 982), None),
	# One value on each side of where the lines change: thousandths left 100, 325, 550, 775; percent lost 1, 25, 50, 75.
	"left 99, lost 24": (131, 99, 1000, (985, 982), None),
	"left 100, lost 25": (134, 100, 1000, (988, 983), None),
	"left 324, lost 49": (640, 324, 1000, (988, 983), None),
	"left 325, lost 50": (650, 325, 1000, (986, 981), None),
	"left 549, lost 74": (2130, 549, 1000, (986, 981), None),
	"left 550, lost 75": (2200, 550, 1000, (987, 980), None),
	"left 774, lost under 1": (781, 774, 1000, (984, 980), None),
	"left 775, lost 1": (783, 775, 1000, (985, 979), None),
	"healed": (500, 1000, 1000, (987, 979), None),
	"healed a sixteenth": (1000, 1062, 1062, (987, 979), None),
	"healed 1": (1000, 1010, 1010, (987, 979), None),
	"healed under 1": (1000, 1009, 1009, (984, 979), None),
	"fallen": (100, 100, 100, (979,), (124, 45, 63)),
}
NEAR = 3


def touch(n, at: tuple, wait: int) -> None:
	n.touch(*at)
	n.run(8)
	n.touch(None)
	n.run(wait)


def fall(n) -> None:
	"""The foe's Tackle takes the fighter's last HP; then the members are open."""
	n.w16(BATTLERS + HP, 1)
	for k in range(4):
		n.w16(FOE + MOVES + 2 * k, TACKLE)
	n.write(FOE + PP, bytes([20] * 4))
	for k in range(3000):
		n.w16(MOVE_IDS + 2, TACKLE)
		n.w16(MOVE_SLOTS + 2, 0)
		n.hold(*(("a",) if k % 40 < 4 and n.u16(BATTLERS + HP) else ()))
		n.run(1)
		if not n.u16(BATTLERS + HP):
			break
	n.hold()
	n.run(700)


def case(n, name: str, base: Path, read: list) -> bool:
	seen, hp, full, lines, times = CASES[name]
	n.load(str(base))
	n.w16(FOE + MAX_HP, full)
	n.w16(FOE + HP, hp)
	n.w16(SEEN_HP, seen)
	if name == "fallen":
		fall(n)
	else:
		touch(n, POKEMON_BUTTON, 70)
	touch(n, SECOND_MEMBER, 70)
	read.clear()
	touch(n, SHIFT_BUTTON, 0)
	sounds, heard, end = [], {q for q, _ in playing(n)}, n.frame + 900
	said = lambda which: next((f for f, e in read if e in which), None)  # noqa: E731
	while n.frame < end and (times or not said(SENDS) or n.frame < said(SENDS) + 250):
		n.run(1)
		now = {q for q, _ in playing(n)}
		sounds += [(n.frame, q) for q in now - heard if q in (OPENS, CRY)]
		heard = now
	got = tuple(e for _, e in read if e in SENDS or e in BACKS)
	spans = None
	count = 2 + any(e in BACKS for e in lines)
	if times and len(sounds) >= count and said(SENDS):
		*back, opens, cry = [f for f, _ in sounds[:count]]
		after = next((f for f, e in read if f > cry), 0)
		marks = ([said(BACKS), back[0]] if back else []) + [said(SENDS), opens, cry, after]
		spans = tuple(b - a for a, b in zip(marks, marks[1:]))
	same = got == lines and (not times or spans is not None and all(abs(a - b) <= NEAR for a, b in zip(spans, times)))
	kept = n.u16(SEEN_HP)
	same = same and (kept == hp or name == "fallen")
	print(f"== {name}: {'ok' if same else 'DIFFERS'} lines {got} frames {spans} remembered then {kept}", flush=True)
	return same


def main() -> None:
	n, read = Nds(sys.argv[1], jit=False), []
	n.load(STATES / "two-wild-interp.dst")
	party = bytes(n.read(BLOCK0 + PARTY_SECTION, PARTY_BYTES))
	patched(n, words(229, TRAINER, 0, 0), before=lambda m: m.write(BLOCK0 + PARTY_SECTION, party))
	n.hook("exec", FETCH, lambda a, s: read.append((n.frame, n.register("r1"))))
	for f in range(6000):
		n.hold(*(("a",) if f % 60 < 6 and not any(e == MENU for _, e in read) else ()))
		n.run(1)
		if any(e == MENU and n.frame > g + 90 for g, e in read):
			break
	n.hold()
	work = ROOT / ".harness" / "work"
	work.mkdir(parents=True, exist_ok=True)
	base = work / "view-battle-switch.dst"
	n.save(str(base))
	wrong = [name for name in sys.argv[2:] or CASES if not case(n, name, base, read)]
	base.unlink()
	print("== all ok" if not wrong else f"== wrong: {', '.join(wrong)}")
	sys.exit(bool(wrong))


if __name__ == "__main__":
	main()
