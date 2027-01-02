"""What the case tables of battle_turns.py share: the Case, the save states, and the edits and constants that more than
one table uses. A constant of one table alone stays in that table."""
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_doubles import PERSONALITY  # noqa: E402

TYPES, ABILITY, LEVEL, HP, MAX_HP = 0x24, 0x27, 0x34, 0x4C, 0x50
TRAINER, WILD = "ai-trainer-interp.dst", "ai-wild-interp.dst"
TWO = "two-wild-interp.dst"   # made by `battle_turns.py state ROM`: a wild battle with two party members
def led_state(held: dict) -> str:
	"""PAIR's state with the ability of each battler of `held` written at the battle's start, so its opening plays it."""
	return "led" + "".join(f"-{b}-{ability}" for b, ability in held.items()) + "-interp.dst"


PAIR = "pair-trainer-interp.dst"   # made by it too: a trainer's battle with two party members and the whole menu
PAIR_HEALS = "pair-heals-interp.dst"   # PAIR's start with 30 each of five healing items in the bag
PAIRS = (PAIR, PAIR_HEALS)
BALLS = "balls-wild-interp.dst"   # the same with 30 each of Poké, Great, Ultra and Master Balls in the bag
HEALS = "heals-wild-interp.dst"   # balls-wild-interp.dst's start with 30 each of five healing items as well


class Case(NamedTuple):
	state: str
	seed: int
	forced: int | None
	turns: int
	edits: dict   # (battler, offset) -> bytes
	run: bool = False   # touch Run in place of A
	switch: str = ""    # "turn1": switch to party member 1 on the first turn; "faint": send member 1 in after a faint;
	                    # "enemy": the trainer has a copy of its Pokémon as a second, sent in after the first
	                    # faints; "baton": after the player's Baton Pass, member 1 is picked on the party
	                    # screen; "wish": the same after its Healing Wish; "free": member 1 is picked at the question before the trainer's next
	reserves: tuple = ()  # with "enemy": the trainer's members after the first, each a copy with (species, moves)
	                      # and, as a third item, its ability
	ball: int = 0         # throw this ball's item every turn in place of A
	heal: int = 0         # use this item on the first member on every turn that begins with it hurt, else A
	player_hp: tuple = ()  # the first member's HP, maximum HP and, if given, status in every copy of its entry, before anything else
	flags: int | None = None  # the trainer AI's flags word, written over the trainer's at every choice
	mine: tuple = ()  # the player's members after the first, each a copy of it as `reserves`
	items: tuple = ()  # the trainer's bag items, up to four, written over its own (the AI's work area + 0x39C)
	compared: bool = False  # record the speeds the last compare stored (Gyro Ball, battle-moves.md)
	tail: int = 300   # frames run after a battler's HP reaches 0 when the fallen holds a Destiny Bond, until both
	                  # sides' HP are 0 (a fall with no bond waits `settle`)
	terrain: int | None = None  # the battle's terrain word (battle +0x2400), written over the battle's
	settle: int = 300   # frames run after a faint with no bond before the record, the experience given by then
	send_after: int = 450  # with "faint": frames from the last draw to the touches that send the member in
	closing: bool = False  # a wild foe's faint is recorded as the battle's memory is freed (CLOSING_WAIT)
	hazards: tuple = ()    # (side, Stealth Rock there, Toxic Spikes' layers there and, where there are any, Spikes'), as the battle begins
	unasked: bool = False   # the trainer acts in the first turn with no move choice, whose draw shows else that the menu comes
	then: tuple | None = None   # who comes in falls to the rocks: where the party screen has the member sent in after it; for the
	                            # trainer, whose next comes by itself, ()
	foe_hp: tuple = ()     # the trainer's first member's HP, maximum HP and, if given, status, and with it its copies' (`reserves`)
	hidden: bool = False   # the record begins at the menu after the wild foe has gone away with its two-turn move


def u16(v: int) -> bytes:
	return v.to_bytes(2, "little")


STRONG = {(0, LEVEL): bytes([30]), (0, 0x02): u16(60), (1, HP): u16(120), (1, MAX_HP): u16(120)}
def u32(v: int) -> bytes:
	return v.to_bytes(4, "little")


LONG = {(i, f): u16(200) for i in (0, 1) for f in (HP, MAX_HP)}   # many turns before anyone faints
HUGE = {(i, f): u16(999) for i in (0, 1) for f in (HP, MAX_HP)}   # more still, under a growing hurt
SLOW = {**LONG, (0, 0x06): u16(50), (1, 0x06): u16(100)}   # the player slower: a run draws
FOUR = {(1, 0x0C): u16(10) + u16(43) + u16(33) + u16(45), (1, 0x2C): bytes([30, 30, 30, 30])}


def player_move(move: int, pp: int = 40) -> dict:
	return {(0, 0x0C): u16(move), (0, 0x2C): bytes([pp])}


YAWN = 281
MUD_SLAP, LEVITATE, RUN_AWAY = 189, 26, 50
PETAL_DANCE, OWN_TEMPO = 80, 20
WHIRLPOOL, LEAF_STORM = 250, 437
MEMENTO = 262
BATTLER_SPEED = 0x06  # the battler's speed, as SPEED for the Quick Attack cases
SOLARBEAM, LAST_RESORT, ROLE_PLAY = 76, 387, 272
STATIC, LIMBER, BURNED, GUST = 9, 7, 0x10, 16
CUTE_CHARM, GENDER = 56, 0x7E
MALE = {(0, GENDER): bytes([0]), (0, PERSONALITY): bytes([0xF0])}
FEMALE_FOE = {(1, GENDER): bytes([1]), (1, PERSONALITY): bytes([0x10])}
MALE_FOE = {(1, GENDER): bytes([0]), (1, PERSONALITY): bytes([0xF0])}
SOUNDPROOF, MOLD_BREAKER, HYPER_VOICE = 43, 104, 304
HEATPROOF, NO_GUARD, MOLD_BREAKER, MEGA_KICK, GROWL = 85, 99, 104, 25, 45
DESTINY_BOND = 194
BONDING = {**STRONG, (0, HP): u16(200), (0, MAX_HP): u16(200), (1, 0x0C): u16(DESTINY_BOND) + u16(33),
           (1, 0x2C): bytes([5, 35])}
SOFT_BOILED = 135
HEALER = {(0, HP): u16(200), (0, MAX_HP): u16(200), (1, 0x0C): u16(SOFT_BOILED) + u16(33), (1, 0x2C): bytes([10, 35]),
          (1, MAX_HP): u16(100)}
TAKE_DOWN = 36
CONFUSE_RAY, SWAGGER, SLOWPOKE, OBLIVIOUS = 109, 207, 79, 12
CLOSE_COMBAT, PURSUIT = 370, 228
GUARD_USED = {"ember": 52, "tackle": 33, "growl": 45}


def guard_case(move: int, hp: int, used: int, k: int, base: int) -> Case:
	return Case(TRAINER, (base + 0x1D2E3F5 * k + move * 0x10000 + hp * 0x100 + used) & 0xFFFFFFFF, None, 3,
	            {**LONG, (1, HP): u16(hp * 2), **player_move(used), (1, 0x0C): u16(move) + u16(33),
	             (1, 0x2C): bytes([30, 35])}, flags=0x07)


GEODUDE, ROCK, GROUND_TYPE, ROCK_HEAD = 74, 5, 4, 69
PSYWAVE, DARK_TYPE = 149, 17
REVENGE_SETUPS = {"plain": {}, "asleep": {(0, 0x6C): bytes([3])}, "confused": {(0, 0x70): bytes([4])}}
ORDER = {"slower": {(0, 0x06): u16(100), (1, 0x06): u16(50)}, "faster": {(0, 0x06): u16(50), (1, 0x06): u16(100)},
         "tie": {(0, 0x06): u16(80), (1, 0x06): u16(80)}}
BLIZZARD, HAIL = 59, 258
HELD_ITEM, SOOTHE_BELL = 0x78, 218
FEINT_SETUPS = {"plain": {}, "protect": {(0, 0x0C): u16(182) + u16(33), (0, 0x2C): bytes([10, 35])},
                "toxic": {(1, 0x6C): bytes([0x80, 0x01])}}
QUICK, SPEED = 98, 0x06
GHOST_TYPES = bytes([7, 7])
SOLID = {(i, f): u16(300) for i in (0, 1) for f in (HP, MAX_HP)}
FOE_TACKLE = {(1, 0x0C): u16(33) + u16(33)}
ROCK_TOMB, ACID, IRON_TAIL, MUD_SLAP = 317, 51, 231, 189
MIRROR_MOVE = 119
STATUS = 0x6C   # the battler's status word: 0x40 paralysed (battle.md, Paralysis)
CONDITION = 0x70   # the condition word: bits 0-2 the confusion counter (battle.md, Confusion)
MOVE_EFFECTS = 0x80   # the word of lasting marks (battle.md, The battler)
SUBSTITUTE_HP = 0xA0   # the HP its substitute has left (battle-moves-3.md, Substitute)
DESTINY_BOUND = 0x02000000   # its Destiny Bond bit (battle-moves.md, Destiny Bond)
FLY, SHADOW_FORCE = 19, 467
PLAYER_FASTER, PLAYER_SLOWER = ORDER["slower"], ORDER["faster"]   # ORDER names the trainer's side
AS_WATER = {(1, TYPES): bytes([11, 11])}   # a type both moves touch evenly
