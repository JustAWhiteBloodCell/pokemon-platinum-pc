"""battle_turns.py's cases of sleep while an uproar runs, and of recoil that knocks both battlers out (battle-moves-3.md,
Uproar; battle-moves.md, Recoil)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import ABILITY, Case, FOUR, HP, LONG, PAIR, player_move, PLAYER_FASTER, PLAYER_SLOWER, STATUS, TRAINER, TWO, u16, u32, WILD  # noqa: E402
from battle_cases_immune import foe, seed  # noqa: E402

CASES: dict[str, Case] = {}
UPROAR, SPORE, REST, YAWN, SPLASH, TACKLE, SOUNDPROOF = 253, 147, 156, 281, 150, 33, 43
EVASION = 0x18 + 7   # a stage, 6 when unchanged


def theirs(move: int, ability: int = 0) -> dict:
	return {**foe(move, ability), **PLAYER_SLOWER}


# The uproar starts by the move itself, as the game marks it on the field too. The player's, first in each turn: at a sleeper, which wakes
# before its move or at the turn's end, without and with Soundproof; before the foe's sleep moves and Rest; kept from moving by paralysis;
# and missing at a foe of high evasion. `by-foe`: the foe's first, before the player's Spore or Rest, or as the player sleeps.
ASLEEP = {(1, STATUS): u32(4)}
SOUND = {(0, ABILITY): bytes([SOUNDPROOF])}
LOUDS = {
	"wake-last": {**player_move(UPROAR), **foe(), **ASLEEP}, "wake-first": {**player_move(UPROAR), **theirs(TACKLE), **ASLEEP},
	"wake-proof": {**player_move(UPROAR), **foe(ability=SOUNDPROOF), **ASLEEP},
	"spore": {**player_move(UPROAR), **foe(SPORE)}, "spore-proof": {**player_move(UPROAR), **foe(SPORE), **SOUND},
	"yawn": {**player_move(UPROAR), **foe(YAWN)}, "rest": {**player_move(UPROAR), **foe(REST)},
	"rest-proof": {**player_move(UPROAR), **foe(REST, SOUNDPROOF)},
	"paralysed": {**player_move(UPROAR), **foe(SPLASH), (0, STATUS): u32(0x40)},
	"missing": {**player_move(UPROAR), **foe(SPLASH), (1, EVASION): bytes([9])},
	"by-foe-spore": {**player_move(SPORE), **theirs(UPROAR)}, "by-foe-rest": {**player_move(REST), **theirs(UPROAR)},
	"yawn-then": {**player_move(UPROAR), **theirs(YAWN)},
	"by-foe-asleep": {**player_move(TACKLE), **theirs(UPROAR), (0, STATUS): u32(5)},
}
CASES.update({f"loud-{name}-{k}": Case(WILD, seed(0x5E000000, i, k), None, 4, {**LONG, **edits}) for i, (name, edits) in enumerate(LOUDS.items()) for k in range(3)})

# Double-Edge (38) by a battler at 1 HP that knocks out one at 1 HP: in a wild and a trainer's battle, a member behind on either side or none.
EDGE = 38
MINE = {**LONG, **player_move(EDGE), **PLAYER_FASTER, (0, HP): u16(1), (1, HP): u16(1)}
FOES = {**LONG, (1, 0x0C): u16(EDGE) * 4, (1, 0x2C): bytes([15] * 4), **PLAYER_SLOWER, (0, HP): u16(1), (1, HP): u16(1)}
ONES = ((390, (10, 43)),)
BOTH = {
	"wild": Case(WILD, 0, None, 2, MINE, closing=True), "trainer": Case(TRAINER, 0, None, 2, {**MINE, **FOUR}, closing=True, flags=1),
	"mine-next": Case(PAIR, 0, None, 2, {**MINE, **FOUR}, closing=True, flags=1),
	"foe-next": Case(TRAINER, 0, None, 2, {**MINE, **FOUR}, closing=True, flags=1, reserves=ONES),
	"wild-next": Case(TWO, 0, None, 2, MINE, closing=True),
	"by-foe-wild": Case(WILD, 0, None, 2, FOES, closing=True), "by-foe-next": Case(PAIR, 0, None, 2, {**FOUR, **FOES}, closing=True, flags=1),
	"by-foe-trainer": Case(TRAINER, 0, None, 2, {**FOUR, **FOES}, closing=True, flags=1),
}
CASES.update({f"recoilboth-{name}-{k}": case._replace(seed=seed(0x5F000000, i, k)) for i, (name, case) in enumerate(BOTH.items()) for k in range(3)})
