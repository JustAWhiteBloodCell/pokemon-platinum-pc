#!/usr/bin/env python3
"""What the battle says of a battler that does not move, wakes or thaws, of a status given, and of a move that fails
(docs/design/battle-view.md, Halts and statuses), and when.

	run.sh tools/harness/view_battle_halts.py ROM [off] [CASE...]

As view_battle_stages.py, whose kept menu it starts from (its `menu` command first). Prints, by frame from the choice,
the entries, the sequences and each change of both status and condition words. A case with a draw runs on SEEDS.
Beside the named cases, `uses-MOVE-B` has battler B use that move, by number; `hurt-MOVE-B` with 40 HP, `ghost-MOVE-B`
as a Ghost, `drawn-MOVE-B` on more seeds, `astray-MOVE-B` with its accuracy at the least stage.
Interpreter. Prints numbers only."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_doubles import ABILITY, CONDITION, HP, ITEM, STATUS, TYPES, u16  # noqa: E402
from view_battle_stages import opened, play, SPLASH, STAGES  # noqa: E402

SEEDS = (0x12345678, 0x2B00B1E5, 0x0BADF00D, 0x7E57AB1E)
MORE_SEEDS = (*SEEDS, 0x51CA7E11, 0x0DDBA115, 0x600DF00D, 0x31415926)   # for a chance of 3 in 10
WATCHED = (STATUS, 8)   # the status word and the condition word after it
POISON, BURN, FREEZE, PARALYSIS = 8, 0x10, 0x20, 0x40
RECHARGE = 0x00400000
GHOST = 7
ACCURACY = 6   # its place among the stages
TACKLE, FAKE_OUT, FLAME_WHEEL, HYPNOSIS, THUNDER_WAVE, TOXIC, POISON_POWDER, WILL_O_WISP, CONFUSE_RAY, ATTRACT, TAUNT, PROTECT = \
	33, 252, 172, 95, 86, 92, 77, 261, 109, 213, 269, 182
SAFEGUARD, SUCKER_PUNCH, REST, REFRESH, MIST, GROWL, LOVELY_KISS, POISON_GAS, WAKE_UP_SLAP = 219, 389, 156, 287, 54, 45, 142, 139, 358
ZAP_CANNON, DYNAMIC_PUNCH, SACRED_FIRE, SYNCHRONIZE = 192, 223, 221, 28
INSOMNIA, LIMBER, IMMUNITY, OWN_TEMPO, OBLIVIOUS, SHED_SKIN = 15, 7, 17, 20, 12, 61


def word(b: int, offset: int, value: int) -> dict:
	return {(b, offset): value.to_bytes(4, "little")}


# Neither Electric nor Ground, Poison nor Fire: each status takes.
NORMAL = {(b, TYPES): bytes(2) for b in (0, 1)}


def of_both(name: str, move: int, writes) -> dict:
	return {f"{name}-{b}": (b, move, writes(b)) for b in (0, 1)}


# One draw decides these: each on every seed.
DRAWN = {
	**of_both("frozen", TACKLE, lambda b: word(b, STATUS, FREEZE)),
	**of_both("paralysed", TACKLE, lambda b: word(b, STATUS, PARALYSIS)),
	**of_both("confused", TACKLE, lambda b: word(b, CONDITION, 4)),
	**of_both("sheds", SPLASH, lambda b: {**word(b, STATUS, BURN), (b, ABILITY): bytes([SHED_SKIN])}),
	**of_both("in-love", TACKLE, lambda b: word(b, CONDITION, 0x10000 << (b ^ 1))),
}
# A status by the ability of what it touches, or by a hit's chance.
CHANCES = {
	**{f"touch-{name}-{b}": (b, TACKLE, {**NORMAL, (b ^ 1, ABILITY): bytes([ability])}) for b in (0, 1) for name, ability in (
		("static", 9), ("effect-spore", 27), ("poison-point", 38), ("flame-body", 49))},
	**{f"hit-{name}-{b}": (b, move, NORMAL) for b in (0, 1) for name, move in (
		("paralyses", ZAP_CANNON), ("confuses", DYNAMIC_PUNCH), ("burns", SACRED_FIRE))},
}
CASES = {
	**DRAWN, **CHANCES,
	**{f"synchronize-{b}": (b, WILL_O_WISP, {**NORMAL, (b ^ 1, ABILITY): bytes([SYNCHRONIZE])}) for b in (0, 1)},
	**{f"rests-{b}": (b, REST, {(b, HP): u16(100)}) for b in (0, 1)},
	**of_both("asleep", TACKLE, lambda b: word(b, STATUS, 3)),
	**of_both("wakes", TACKLE, lambda b: word(b, STATUS, 1)),
	**of_both("snaps-out", TACKLE, lambda b: word(b, CONDITION, 1)),
	**of_both("recharges", TACKLE, lambda b: word(b, CONDITION, RECHARGE)),
	**of_both("thaws-by-move", FLAME_WHEEL, lambda b: word(b, STATUS, FREEZE)),
	"flinches": (0, FAKE_OUT, {}, TACKLE), "taunted": (0, TAUNT, {}),
	"thawed-by-hit": (0, FLAME_WHEEL, word(1, STATUS, FREEZE)),
	**{f"{name}-{b}": (b, move, {}) for b in (0, 1) for name, move in (
		("sleep", HYPNOSIS), ("paralysis", THUNDER_WAVE), ("bad-poison", TOXIC), ("poison", POISON_POWDER), ("burn", WILL_O_WISP),
		("confusion", CONFUSE_RAY), ("love", ATTRACT), ("rest", REST))},
	**{f"already-{name}": (0, move, word(1, STATUS, status)) for name, move, status in (
		("asleep", HYPNOSIS, 3), ("paralysed", THUNDER_WAVE, PARALYSIS), ("poisoned", TOXIC, POISON), ("burned", WILL_O_WISP, BURN),
		("other", THUNDER_WAVE, BURN))},
	"already-confused": (0, CONFUSE_RAY, word(1, CONDITION, 4)),
	**{f"kept-{name}": (0, move, {(1, ABILITY): bytes([ability])}) for name, move, ability in (
		("sleep", HYPNOSIS, INSOMNIA), ("paralysis", THUNDER_WAVE, LIMBER), ("poison", TOXIC, IMMUNITY),
		("confusion", CONFUSE_RAY, OWN_TEMPO), ("love", ATTRACT, OBLIVIOUS))},
	"protected": (1, GROWL, {}, PROTECT), "protected-hit": (1, TACKLE, {}, PROTECT),
	"fails": (0, SUCKER_PUNCH, {}), "fails-status": (0, REFRESH, {}),
	**{f"takes-{name}-{b}": (b, move, NORMAL) for b in (0, 1) for name, move in (
		("sleep", LOVELY_KISS), ("paralysis", THUNDER_WAVE), ("poison", POISON_GAS))},
	"already-paralysed-1": (0, THUNDER_WAVE, {**NORMAL, **word(1, STATUS, PARALYSIS)}),
	"already-other-1": (0, THUNDER_WAVE, {**NORMAL, **word(1, STATUS, BURN)}),
	"kept-paralysis-1": (0, THUNDER_WAVE, {**NORMAL, (1, ABILITY): bytes([LIMBER])}),
	"woken-by-hit": (0, WAKE_UP_SLAP, word(1, STATUS, 3)),
	**{f"berry-{name}-{b}": (b ^ 1, SPLASH, {**word(b, field, value), (b, ITEM): item.to_bytes(2, "little")})
	   for b in (0, 1) for name, item, field, value in (
		("cheri", 149, STATUS, PARALYSIS), ("chesto", 150, STATUS, 3), ("pecha", 151, STATUS, POISON), ("rawst", 152, STATUS, BURN),
		("aspear", 153, STATUS, FREEZE), ("persim", 156, CONDITION, 4), ("lum", 157, STATUS, PARALYSIS),
		("mental-herb", 219, CONDITION, 0x10000 << (b ^ 1)))},
	"misted": (1, GROWL, {}, MIST), "safeguarded": (1, THUNDER_WAVE, {}, SAFEGUARD),
}


def main() -> int:
	if len(sys.argv) < 2:
		print(__doc__)
		return 2
	names = [w for w in sys.argv[2:] if w != "off"] or list(CASES)
	n, state = opened(sys.argv[1], "off" in sys.argv[2:])
	for name in names:
		how = name.split("-")[0]
		if how in ("uses", "hurt", "ghost", "drawn", "astray"):
			_, move, b = name.split("-")
			user = int(b)
			CASES[name] = (user, int(move), {**NORMAL, **({(user, HP): u16(40)} if how == "hurt" else {}),
											 **({(user, TYPES): bytes([GHOST, GHOST])} if how == "ghost" else {}),
											 **({(user, STAGES + ACCURACY): bytes(1)} if how == "astray" else {})})
		for seed in SEEDS if name in DRAWN else MORE_SEEDS if name in CHANCES or name.startswith("drawn-") else SEEDS[:1]:
			play(n, name, CASES[name], state, seed, WATCHED)
	return 0


if __name__ == "__main__":
	sys.exit(main())
