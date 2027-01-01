"""battle_turns.py's cases of the trainer AI's choice of a move, by its flags (battle.md, The enemy's choice)."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import (ABILITY, BATTLER_SPEED, BONDING, Case, DARK_TYPE, FEINT_SETUPS, FEMALE_FOE, MALE, MALE_FOE,  # noqa: E402
                         GEODUDE, GHOST_TYPES, GROUND_TYPE, guard_case, GUARD_USED, HEALER, HELD_ITEM, HP,
                         HYPER_VOICE, LEVEL, LONG, MALE, MALE_FOE, MAX_HP, MEMENTO, MIRROR_MOVE, MOLD_BREAKER, ORDER,
                         OWN_TEMPO, PETAL_DANCE, player_move, PSYWAVE, REVENGE_SETUPS, ROCK, ROCK_HEAD, ROLE_PLAY,
                         SOLARBEAM, SOUNDPROOF, SPEED, STATUS, STRONG, TAKE_DOWN, TRAINER, TYPES, u16, WILD, YAWN)

CASES: dict[str, Case] = {}

# Toxic Spikes (390, effect 249): the player's, with the trainer's lead confused at 3 HP, as the confko
# cases, its copy coming in onto one or two layers after it knocks itself out; the trainer's beside Tackle
# under flags 0x01 and 0x03, with the player's second member a Chimchar and with none.
TOXIC_SPIKES = 390
CONFUSED_LEAD = {(1, 0x70): bytes([4, 0, 0, 0]), (1, HP): u16(3)}
ENEMY_SPIKES = {(1, 0x0C): u16(33) + u16(TOXIC_SPIKES), (1, 0x2C): bytes([30, 20])}
CASES.update({
	**{f"tspikes-in{k}": Case(TRAINER, (0x6F000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                          {**player_move(TOXIC_SPIKES, 20), **CONFUSED_LEAD}, switch="enemy")
	   for k in range(12)},
	**{f"tspikes-ai{flags}-{name}{k}": Case(TRAINER, (0x6F800000 + 0x4D5E6F7 * k + flags * 0x10000
	                                                  + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                                        {**LONG, **ENEMY_SPIKES}, mine=mine, flags=flags)
	   for flags in (0x01, 0x03) for i, (name, mine) in enumerate((("bench", ((390, (33,)),)), ("alone", ())))
	   for k in range(4)},
})

# Beat Up (251, effect 154): the player's against the wild Starly at 200 HP, alone and with a Chimchar and a
# Piplup behind; the trainer's beside Tackle with a Chimchar and a Turtwig behind, under flags 0x01 and 0x03.
BEAT_UP = 251
CASES.update({
	**{f"beatup-{name}{k}": Case(WILD, (0x70000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                             {**LONG, **player_move(BEAT_UP, 10)}, mine=mine)
	   for i, (name, mine) in enumerate((("alone", ()), ("party", ((390, (33,)), (393, (33,))))))
	   for k in range(6)},
	**{f"beatup-ai{flags}-{k}": Case(TRAINER, (0x70800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                                 None, 6,
	                                 {**LONG, (1, 0x0C): u16(33) + u16(BEAT_UP), (1, 0x2C): bytes([30, 10])},
	                                 switch="enemy", reserves=((390, (33,)), (387, (33,))), flags=flags)
	   for flags in (0x01, 0x03) for k in range(6)},
})

# Dig (91, effect 256): the player's against the wild Starly's Tackle and Growl, and against its Earthquake;
# the wild Starly's beside Tackle against the player's Tackle; the trainer's beside Tackle under flags 0x01 and
# 0x03. Toxic Spikes' fly cases: the trainer's next a Starly, a Flying type, onto the player's layers.
DIG = 91
CASES.update({
	**{f"dig-{name}{k}": Case(WILD, (0x71000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 8,
	                          {**LONG, **extra})
	   for i, (name, extra) in enumerate((
	       ("player", {**player_move(DIG, 10), (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])}),
	       ("eq", {**player_move(DIG, 10), (1, 0x0C): u16(89) + u16(0), (1, 0x2C): bytes([10, 0])}),
	       ("wild", {(1, 0x0C): u16(DIG) + u16(33), (1, 0x2C): bytes([10, 35])})))
	   for k in range(6)},
	**{f"dig-ai{flags}-{k}": Case(TRAINER, (0x71800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                              None, 8, {**LONG, (1, 0x0C): u16(33) + u16(DIG), (1, 0x2C): bytes([30, 10])},
	                              flags=flags)
	   for flags in (0x01, 0x03) for k in range(6)},
	**{f"tspikes-fly{k}": Case(TRAINER, (0x71C00000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                           {**player_move(TOXIC_SPIKES, 20), **CONFUSED_LEAD}, switch="enemy",
	                           reserves=((396, (33,)),)) for k in range(8)},
})

# Brine (362, effect 221): the player's at the wild Starly (Tackle only) at HP about half its maximum, even and
# odd maxima; the trainer's beside Tackle at the player at about half, under flags 0x01 and 0x03.
BRINE = 362
CASES.update({
	**{f"brine-{hp}of{mx}-{k}": Case(WILD, (0x72000000 + 0x4D5E6F7 * k + hp * 0x10000 + mx) & 0xFFFFFFFF, None, 3,
	                                 {**player_move(BRINE, 10), (1, HP): u16(hp), (1, MAX_HP): u16(mx),
	                                  (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])})
	   for hp, mx in ((100, 200), (101, 200), (99, 200), (100, 201), (101, 201), (200, 200)) for k in range(3)},
	**{f"brine-ai{flags}-{hp}-{k}": Case(TRAINER, (0x72800000 + 0x4D5E6F7 * k + flags * 0x100000 + hp)
	                                     & 0xFFFFFFFF, None, 4,
	                                     {**LONG, (0, HP): u16(hp), (0, TYPES): bytes([0, 0]),
	                                      (1, 0x0C): u16(33) + u16(BRINE), (1, 0x2C): bytes([30, 10])}, flags=flags)
	   for flags in (0x01, 0x03) for hp in (100, 200) for k in range(3)},
	**{f"brine-x{flags}-{hp}{'w' if water else ''}-{k}": Case(TRAINER, (0x72C00000 + 0x4D5E6F7 * k + flags * 0x100000
	                                                          + hp * 2 + water) & 0xFFFFFFFF, None, 4,
	                                     {**LONG, (1, 0x0C): u16(33) + u16(BRINE), (1, 0x2C): bytes([30, 10]),
	                                      (0, HP): u16(hp), (0, TYPES): bytes([11, 11] if water else [0, 0])},
	                                     flags=flags)
	   for flags in (0x04, 0x07) for hp, water in ((100, 0), (101, 0), (102, 0), (200, 0), (100, 1))
	   for k in range(4)},
})

# Yawn (281, effect 187): the player's alone and beside Tackle at the wild Starly (Tackle); the Starly's beside
# Tackle at the player's Tackle; the trainer's beside Tackle under flags 0x01, 0x03 and 0x07.
CASES.update({
	**{f"yawn-{name}{k}": Case(WILD, (0x73000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 8,
	                           {**LONG, **extra})
	   for i, (name, extra) in enumerate((
	       ("player", {**player_move(YAWN, 10), (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])}),
	       ("mix", {(0, 0x0C): u16(YAWN) + u16(33), (0, 0x2C): bytes([10, 35]),
	                (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])}),
	       ("wild", {(1, 0x0C): u16(YAWN) + u16(33), (1, 0x2C): bytes([10, 35])})))
	   for k in range(5)},
	**{f"yawn-ai{flags}-{k}": Case(TRAINER, (0x73800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                               None, 8, {**LONG, (1, 0x0C): u16(33) + u16(YAWN), (1, 0x2C): bytes([30, 10])},
	                               flags=flags)
	   for flags in (0x01, 0x03, 0x07) for k in range(5)},
})

# Psych Up (244, effect 143): the player's at the wild Starly with Swords Dance or Focus Energy beside Tackle;
# the trainer's beside Tackle at the player's Swords Dance under flags 0x01, 0x03, 0x04 and 0x07.
PSYCH_UP = 244
CASES.update({
	**{f"psych-{name}{k}": Case(WILD, (0x74000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                            {**LONG, **player_move(PSYCH_UP, 10), (1, 0x0C): u16(raise_move) + u16(33),
	                             (1, 0x2C): bytes([20, 35])})
	   for i, (name, raise_move) in enumerate((("sd", 14), ("focus", 116))) for k in range(5)},
	**{f"psych-ai{flags}-{k}": Case(TRAINER, (0x74800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                                None, 6, {**LONG, **player_move(14, 20),
	                                          (1, 0x0C): u16(33) + u16(PSYCH_UP), (1, 0x2C): bytes([30, 10])},
	                                flags=flags)
	   for flags in (0x01, 0x03, 0x04, 0x07) for k in range(5)},
})

# Fling (374, effect 233) with no held item: the player's at the wild Starly's Tackle; the Starly's beside
# Tackle; the trainer's beside Tackle under flags 0x01, 0x03, 0x04 and 0x07.
FLING = 374
CASES.update({
	**{f"fling-{name}{k}": Case(WILD, (0x75000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 4,
	                            {**LONG, **extra})
	   for i, (name, extra) in enumerate((
	       ("player", {**player_move(FLING, 10), (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])}),
	       ("wild", {(1, 0x0C): u16(FLING) + u16(33), (1, 0x2C): bytes([10, 35])})))
	   for k in range(5)},
	**{f"fling-ai{flags}-{k}": Case(TRAINER, (0x75800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                                None, 4,
	                                {**LONG, (1, 0x0C): u16(33) + u16(FLING), (1, 0x2C): bytes([30, 10])},
	                                flags=flags)
	   for flags in (0x01, 0x03, 0x04, 0x07) for k in range(4)},
})

# Petal Dance (80, effect 27): the player's at the wild Starly's Tackle; the Starly's beside Tackle at the
# player's Tackle; the trainer's beside Tackle under flags 0x01, 0x03 and 0x07; and the player's with Own
# Tempo.
CASES.update({
	**{f"petal-{name}{k}": Case(WILD, (0x79000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 8,
	                            {**LONG, **extra})
	   for i, (name, extra) in enumerate((
	       ("player", {**player_move(PETAL_DANCE, 20), (1, 0x0C): u16(33) + u16(0),
	                   (1, 0x2C): bytes([35, 0])}),
	       ("wild", {(1, 0x0C): u16(PETAL_DANCE) + u16(33), (1, 0x2C): bytes([20, 35])}),
	       ("tempo", {**player_move(PETAL_DANCE, 20), (0, ABILITY): bytes([OWN_TEMPO]),
	                  (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])})))
	   for k in range(6)},
	**{f"petal-ai{flags}-{k}": Case(TRAINER, (0x79800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                                None, 8, {**LONG, (1, 0x0C): u16(33) + u16(PETAL_DANCE),
	                                          (1, 0x2C): bytes([30, 20])}, flags=flags)
	   for flags in (0x01, 0x03, 0x07) for k in range(5)},
})

# Memento (262, effect 168): the trainer's beside Tackle, a copy behind sent in after the faint, under flags
# 0x01, 0x03 and 0x07.
CASES.update({
	f"memento-ai{flags}-{k}": Case(TRAINER, (0x7A800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                               None, 6, {(1, 0x0C): u16(33) + u16(MEMENTO), (1, 0x2C): bytes([30, 10])},
	                               switch="enemy", flags=flags)
	for flags in (0x01, 0x03, 0x07) for k in range(6)
})

# Role Play at a wild Starly given Wonder Guard (it fails) and the trainer's at a player of Wurmple's species
# and its one ability, Shield Dust, under flag 0x07 (the 50% draw); SolarBeam against a wild Starly that knows
# Sunny Day (241) alone.
SUNNY_DAY, WONDER_GUARD, WURMPLE, SHIELD_DUST = 241, 25, 265, 19
CASES.update({
	**{f"roleplay2-guard{k}": Case(WILD, (0x82000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 4,
	                               {**LONG, **player_move(ROLE_PLAY, 10),
	                                (1, ABILITY): bytes([WONDER_GUARD])})
	   for k in range(4)},
	**{f"roleplay2-ai{k}": Case(TRAINER, (0x82400000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 4,
	                            {**LONG, (0, 0x00): u16(WURMPLE), (0, ABILITY): bytes([SHIELD_DUST]),
	                             (1, 0x0C): u16(33) + u16(ROLE_PLAY),
	                             (1, 0x2C): bytes([30, 10])}, flags=0x07)
	   for k in range(8)},
	**{f"solar2-sun{k}": Case(WILD, (0x82800000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 4,
	                          {**LONG, **player_move(SOLARBEAM, 10), (1, 0x0C): u16(SUNNY_DAY) + u16(0),
	                           (1, 0x2C): bytes([5, 0])})
	   for k in range(4)},
})

# Soundproof (43): the wild Starly holds it and the player uses a sound move every turn: Growl (45), Sing
# (47), Supersonic (48), Screech (103) and Hyper Voice (304), and Growl from a player with Mold Breaker
# (104); and a trainer's Pokémon with Tackle and Growl, or Tackle and Hyper Voice, chooses under flag 0x01
# at a player made a Whismur (293, which has Soundproof alone), and with Growl at the Turtwig given
# Soundproof (the AI reads the species' ability: it chooses Growl).
WHISMUR = {(0, 0x00): u16(293)}
CASES.update({
	**{f"sound-{name}{k}": Case(WILD, (0x88000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 4,
	                            {**LONG, **player_move(move, 20), (1, ABILITY): bytes([SOUNDPROOF]), **extra})
	   for i, (name, move, extra) in enumerate((("growl", 45, {}), ("sing", 47, {}), ("supersonic", 48, {}),
	                                            ("screech", 103, {}), ("voice", HYPER_VOICE, {}),
	                                            ("breaker", 45, {(0, ABILITY): bytes([MOLD_BREAKER])})))
	   for k in range(4)},
	**{f"sound-ai-{name}{k}": Case(TRAINER, (0x88800000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 4,
	                               {**LONG, (0, ABILITY): bytes([SOUNDPROOF]), (1, 0x0C): u16(33) + u16(move),
	                                (1, 0x2C): bytes([35, 10]), **species}, flags=0x01)
	   for i, (name, move, species) in enumerate((("growl", 45, WHISMUR), ("voice", HYPER_VOICE, WHISMUR),
	                                              ("edited", 45, {})))
	   for k in range(6)},
})

# False Swipe (206, effect 101): the strong player's every turn at a wild Starly of 30 HP, which it leaves
# at 1; and a trainer's Pokémon with Tackle and False Swipe choosing under flags 0x01 and 0x03.
FALSE_SWIPE = 206
CASES.update({
	**{f"swipe-wild{k}": Case(WILD, (0x89000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 4,
	                          {**STRONG, (1, HP): u16(30), (1, MAX_HP): u16(30),
	                           **player_move(FALSE_SWIPE, 40)})
	   for k in range(8)},
	**{f"swipe-ai{flags}-{k}": Case(TRAINER, (0x89400000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                                None, 4, {**LONG, (1, 0x0C): u16(33) + u16(FALSE_SWIPE),
	                                          (1, 0x2C): bytes([35, 40])}, flags=flags)
	   for flags in (0x01, 0x03) for k in range(6)},
})

# Super Fang (162, effect 40): the player's every turn at a wild Pokemon at 200, 51 or 1 HP; and a trainer's
# Pokemon with Super Fang and Tackle under flags 0x01, the player at 200 or 3 HP.
SUPER_FANG = 162
CASES.update({
	**{f"fang-wild-{hp}-{k}": Case(WILD, (0x8F400000 + 0x4D5E6F7 * k + hp * 0x100) & 0xFFFFFFFF, None, 4,
	                               {**LONG, (1, HP): u16(hp), **player_move(SUPER_FANG, 10)})
	   for hp in (200, 51, 1) for k in range(3)},
	**{f"fang-ai-{hp}-{k}": Case(TRAINER, (0x8F600000 + 0x4D5E6F7 * k + hp * 0x100) & 0xFFFFFFFF, None, 4,
	                             {**LONG, (0, HP): u16(hp), (1, 0x0C): u16(SUPER_FANG) + u16(33),
	                              (1, 0x2C): bytes([10, 35]), **player_move(33)}, flags=0x01)
	   for hp in (200, 3) for k in range(4)},
	# under flags 0x05, flag 2's block: the player above and at half its HP
	**{f"fang2-{hp}-{k}": Case(TRAINER, (0x8F680000 + 0x4D5E6F7 * k + hp * 0x100) & 0xFFFFFFFF, None, 4,
	                           {**LONG, (0, HP): u16(hp), (1, 0x0C): u16(SUPER_FANG) + u16(33),
	                            (1, 0x2C): bytes([10, 35]), **player_move(33)}, flags=0x05)
	   for hp in (200, 100) for k in range(4)},
})

# Wish (273, effect 179): the player's every turn at a wild Pokemon, from 60 or 200 of 200 HP; and a trainer's
# Pokemon with Wish and Tackle at 60 of 200 HP under flags 0x01 and 0x07.
WISH = 273
CAMOUFLAGE = 293
GROUND = 4
CASES.update({
	# The player's Camouflage at each terrain 0-12 and past it, and at terrain 0 with the player already Ground.
	**{f"camo-{t}-{k}": Case(WILD, (0x8FB00000 + 0x4D5E6F7 * k + t * 0x100) & 0xFFFFFFFF, None, 3,
	                          {**LONG, **player_move(CAMOUFLAGE, 20)}, terrain=t)
	   for t in (*range(13), 13, 24) for k in range(2)},
	**{f"camo-ground-{k}": Case(WILD, (0x8FB80000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 3,
	                            {**LONG, **player_move(CAMOUFLAGE, 20), (0, TYPES): bytes([GROUND, GROUND])}, terrain=0)
	   for k in range(2)},
	**{f"wish-wild-{hp}-{k}": Case(WILD, (0x8F900000 + 0x4D5E6F7 * k + hp * 0x100) & 0xFFFFFFFF, None, 6,
	                               {**LONG, (0, HP): u16(hp), **player_move(WISH, 10)})
	   for hp in (60, 200) for k in range(3)},
	**{f"wish-ai{flags}-{k}": Case(TRAINER, (0x8FA00000 + 0x4D5E6F7 * k + flags * 0x100) & 0xFFFFFFFF, None, 6,
	                               {**LONG, (1, HP): u16(60), (1, 0x0C): u16(WISH) + u16(33),
	                                (1, 0x2C): bytes([10, 35]), **player_move(33)}, flags=flags)
	   for flags in (0x01, 0x07) for k in range(4)},
})

# Attract (213), with the player's Turtwig made male: the player's every turn at a female Starly and at a male one,
# and the female Starly's beside Tackle at the player; a female trainer's Pokémon with Tackle and Attract under
# flags 0x01 and 0x03.
ATTRACT = 213
CASES.update({
	**{f"attract-{name}{k}": Case(WILD, (0x98000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                              {**LONG, **MALE, **edits})
	   for i, (name, edits, count) in enumerate((
	       ("player", {**player_move(ATTRACT, 15), **FEMALE_FOE}, 6),
	       ("same", {**player_move(ATTRACT, 15), **MALE_FOE}, 3),
	       ("wild", {**FEMALE_FOE, (1, 0x0C): u16(33) + u16(ATTRACT), (1, 0x2C): bytes([35, 15])}, 6)))
	   for k in range(count)},
	**{f"attract-ai{flags}-{k}": Case(TRAINER, (0x98400000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF, None,
	                                 4, {**LONG, **MALE, **FEMALE_FOE, (1, 0x0C): u16(33) + u16(ATTRACT),
	                                     (1, 0x2C): bytes([35, 15])}, flags=flags)
	   for flags in (0x01, 0x03) for k in range(4)},
})
CASES.update({f"dbond-ai{flags}-{k}": Case(TRAINER, (0x99800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
                                           None, 4, {**BONDING, (1, HP): u16(80), (1, MAX_HP): u16(80)}, flags=flags,
                                           tail=900)
              for flags in (0x01, 0x03) for k in range(4)})

# Gravity (356, effect 215) under flags 0x7 (Veilstone's trainers 621-626): the trainer's Pokémon with Gravity and
# Tackle against the player's Tackle, the player grounded or made Flying (2), as Bidoof (399, two abilities, so the
# load draws), and the trainer's Pokémon at 100% or 50% of 200.
GRAVITY, BIDOOF = 356, 399
CASES.update({f"grav7-{name}-{hp}-{k}": Case(
	TRAINER, (0xC8000000 + 0x4D5E6F7 * k + i * 0x100000 + hp) & 0xFFFFFFFF, None, 6,
	{**LONG, **player_move(33, 35), (1, 0x0C): u16(GRAVITY) + u16(33), (1, 0x2C): bytes([5, 35]),
	 (1, HP): u16(hp * 2), **extra}, flags=0x07)
	for i, (name, extra) in enumerate((("ground", {}), ("air", {(0, TYPES): bytes([2, 2])}),
	                                   ("two", {(0, 0x00): u16(BIDOOF)})))
	for hp in (100, 50) for k in range(6)})

# Wake-Up Slap (358, effect 217) under flags 0x7: the trainer's Pokémon with it and Tackle against the player's Tackle,
# the player awake, asleep for 3 turns (status 0x03), a Ghost type (8, immune) or a Psychic type (14, resisting).
WAKE_UP_SLAP = 358
CASES.update({f"slap7-{name}-{k}": Case(
	TRAINER, (0xC8800000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 5,
	{**LONG, **player_move(33, 35), (1, 0x0C): u16(WAKE_UP_SLAP) + u16(33), (1, 0x2C): bytes([10, 35]), **extra},
	flags=0x07)
	for i, (name, extra) in enumerate((("awake", {}), ("asleep", {(0, 0x6C): bytes([0x03])}),
	                                   ("ghost", {(0, TYPES): bytes([8, 8])}), ("psychic", {(0, TYPES): bytes([14, 14])})))
	for k in range(6)})

# The same under flags 0x21, flag 5's (battle-moves.md, Wake-Up Slap).
CASES.update({f"slap21-{name}-{k}": Case(
	TRAINER, (0xDC000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 5,
	{**LONG, **player_move(33, 35), (1, 0x0C): u16(WAKE_UP_SLAP) + u16(33), (1, 0x2C): bytes([10, 35]), **extra},
	flags=0x21)
	for i, (name, extra) in enumerate((("awake", {}), ("asleep", {(0, 0x6C): bytes([0x03])}),
	                                   ("ghost", {(0, TYPES): bytes([8, 8])}), ("psychic", {(0, TYPES): bytes([14, 14])})))
	for k in range(5)})

# Morning Sun (234, effect 132) under flag 2 (0x07): the trainer's Pokémon with it and Tackle at 50%, 75% or 95%,
# slower than the player, the player using Rain Dance (240), Sandstorm (201), Hail (258), Sunny Day (241) or Tackle.
SUN_WEATHER = {"rain": 240, "sand": 201, "hail": 258, "sun": 241, "none": 33}
CASES.update({f"sun-ai-{w}-{hp}-{k}": Case(TRAINER, (0xBF000000 + 0x2F4051F * k + used * 0x10000 + hp) & 0xFFFFFFFF,
                                           None, 4, {**HEALER, **player_move(used, 20), (1, 0x0C): u16(234) + u16(33),
                                                     (1, HP): u16(hp), (1, 0x06): u16(5)}, flags=0x07)
              for w, used in SUN_WEATHER.items() for hp in (50, 75, 95) for k in range(3)})

# Refresh (287, effect 193) under flag 2 (0x07): the trainer's poisoned Pokémon with it and Tackle, the player at
# 40% and at 75% of 200.
REFRESH = 287
CASES.update({f"refresh-ai-{hp}-{k}": Case(TRAINER, (0x9D000000 + 0x4D5E6F7 * k + hp * 0x10000) & 0xFFFFFFFF, None, 4,
                                           {(0, HP): u16(hp), (0, MAX_HP): u16(200), (1, 0x0C): u16(REFRESH) + u16(33),
                                            (1, 0x2C): bytes([20, 35]), (1, 0x6C): struct.pack("<I", 0x08)},  # poisoned
                                           flags=0x07)
              for hp in (80, 150) for k in range(5)})

# Take Down (36, effect 48, recoil): the trainer's Pokémon with it and Tackle under flags 0x01, 0x03 and 0x07.
CASES.update({f"recoil-ai{flags}-{k}": Case(TRAINER, (0x9E800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
                                           None, 4, {(0, HP): u16(200), (0, MAX_HP): u16(200),
                                                     (1, 0x0C): u16(TAKE_DOWN) + u16(33), (1, 0x2C): bytes([20, 35]),
                                                     (1, HP): u16(100), (1, MAX_HP): u16(100)}, flags=flags)
              for flags in (0x01, 0x03, 0x07, 0x87) for k in range(6)})

# Flag 2's simple blocks (battle-moves.md: Defense Curl; Teleport; Safeguard; Fake Out; Imprison; battle.md, Poison):
# Defense Curl (111), Teleport (100), Safeguard (219), Fake Out (252), Imprison (286) and Poison Powder (77) beside
# Tackle (Imprison beside Pound, 1, a move the player does not know) under flags 0x07; Poison Powder at the trainer's Pokémon's HP and the player's 100% or 40%.
SIMPLE_FLAG2 = {"curl": 111, "teleport": 100, "safeguard": 219, "fakeout": 252, "imprison": 286}
CASES.update({f"flag2-{name}-{k}": Case(TRAINER, (0xA9000000 + 0x1D2E3F5 * k + move * 0x10000) & 0xFFFFFFFF, None, 3,
                                        {(1, 0x0C): u16(move) + u16(1 if name == "imprison" else 33),
                                         (1, 0x2C): bytes([10, 35])}, flags=0x07)
              for name, move in SIMPLE_FLAG2.items() for k in range(5)})
CASES.update({f"flag2-powder-{mine}-{theirs}-{k}": Case(
	TRAINER, (0xAA000000 + 0x1D2E3F5 * k + mine * 0x100 + theirs) & 0xFFFFFFFF, None, 3,
	{(0, HP): u16(theirs * 2), (0, MAX_HP): u16(200), (1, HP): u16(mine * 2), (1, MAX_HP): u16(200),
	 (1, 0x0C): u16(77) + u16(33), (1, 0x2C): bytes([35, 35])}, flags=0x07)
	for mine in (100, 40) for theirs in (100, 40) for k in range(4)})

# Flag 2's drops at the class of the target's last move (battle.md, Flags 2, 3 and 10 with stat moves): Growl (45) or
# Tail Whip (39) beside Tackle under flags 0x07, the player using Ember (52), Bubble (145), Tackle (33) or Growl
# every turn, so its last move is special, physical or status from turn 2 on.
LAST_CLASS = {"ember": 52, "bubble": 145, "tackle": 33, "growl": 45}
CASES.update({f"lastclass-{foe}-{name}-{k}": Case(
	TRAINER, (0xAC000000 + 0x1D2E3F5 * k + drop * 0x10000 + used) & 0xFFFFFFFF, None, 4,
	{**LONG, **player_move(used), (1, 0x0C): u16(drop) + u16(33), (1, 0x2C): bytes([30, 35])}, flags=0x07)
	for foe, drop in (("growl", 45), ("tailwhip", 39)) for name, used in LAST_CLASS.items() for k in range(5)})

# Light Screen (113) the same way (battle-moves-2.md, Flag 2's raises).
CASES.update({f"screen-{hp}-{u}-{k}": guard_case(113, hp, used, k, 0xBE000000)
              for hp in (100, 70, 40) for u, used in GUARD_USED.items() for k in range(3)})

# Psych Up (244) beside Tackle under flags 0x21 (flag 5's draw, battle-moves.md, Psych Up): all stages neutral, and
# the player at Attack +2.
CASES.update({f"psych5-{name}-{k}": Case(
	TRAINER, (0xAA000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(244) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x21)
	for i, (name, extra) in enumerate((("plain", {}), ("raised", {(0, 0x19): bytes([8])}))) for k in range(4)})

# The ability guess for a move that loads only flag 0's common part (battle.md, The AI's ability guess): Bone Rush
# (198, effect 29) and the stat drops by chance, effects 68-73 (Aurora Beam 62, Iron Tail 231, Bubble 145, Mist
# Ball 296, Psychic 94, Mud-Slap 189), beside Tackle under flags 0x01, at the player as Geodude (74: Rock Head or
# Sturdy).
CASES.update({f"guess-{move}-{k}": Case(
	TRAINER, (0xA9000000 + 0x1D2E3F5 * k + move * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (0, 0x00): u16(GEODUDE), (0, TYPES): bytes([ROCK, GROUND_TYPE]), (0, ABILITY): bytes([ROCK_HEAD]),
	 (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35])}, flags=0x01)
	for move in (198, 62, 231, 145, 296, 94, 189) for k in range(3)})

# The same for Flame Wheel (172, effect 125), Pursuit (228, 128), Stomp (23, 150), Swift (129, 17), Close Combat (370,
# 229) and Take Down (36, 48): no block of their own.
CASES.update({f"guess2-{move}-{k}": Case(
	TRAINER, (0xA5000000 + 0x1D2E3F5 * k + move * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (0, 0x00): u16(GEODUDE), (0, TYPES): bytes([ROCK, GROUND_TYPE]), (0, ABILITY): bytes([ROCK_HEAD]),
	 (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35])}, flags=0x01)
	for move in (172, 228, 23, 129, 370, 36) for k in range(3)})

# The same for Agility (97, effect 52), Leaf Storm (437, 204), Brine (362, 221), Bounce (340, 263), Fire Fang (424,
# 273), Ice Fang (423, 274) and Helping Hand (270, 176).
CASES.update({f"guess3-{move}-{k}": Case(
	TRAINER, (0xA4000000 + 0x1D2E3F5 * k + move * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (0, 0x00): u16(GEODUDE), (0, TYPES): bytes([ROCK, GROUND_TYPE]), (0, ABILITY): bytes([ROCK_HEAD]),
	 (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35])}, flags=0x01)
	for move in (97, 437, 362, 340, 424, 423, 270) for k in range(3)})

# The same for moves of the effects with a part of their own, or with none (battle.md, The AI's ability guess), each
# beside Tackle at Geodude, whose abilities no test names.
GUESS_MOVES = (8, 239, 305, 342, 394, 57, 59, 422, 104, 281, 69, 63, 175, 237, 283, 282, 95, 86, 92, 45, 112, 243, 322,
               347, 451)
CASES.update({f"guess4-{move}-{k}": Case(
	TRAINER, (0xA1000000 + 0x1D2E3F5 * k + move * 0x100) & 0xFFFFFFFF, None, 2,
	{**LONG, (0, 0x00): u16(GEODUDE), (0, TYPES): bytes([ROCK, GROUND_TYPE]), (0, ABILITY): bytes([ROCK_HEAD]),
	 (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35])}, flags=0x01)
	for move in GUESS_MOVES for k in range(3)})

# A guess that meets a test: the trainer's move at a species with an ability its part tests, the true ability each of
# the species's in turn. (species, types, abilities, moves)
GUESSED = {
	"drifblim": (437, (8, 14), (26, 85), (89, 52, 45)), "rapidash": (78, (10, 10), (50, 18), (52, 45, 95)),
	"lanturn": (171, (11, 13), (10, 35), (85, 86, 84)), "poliwrath": (62, (11, 1), (11, 6), (55, 120)),
	"noctowl": (164, (0, 2), (15, 51), (95, 28, 281)), "primeape": (57, (1, 1), (72, 83), (95, 281)),
	"persian": (53, (0, 0), (7, 101), (86, 78)), "clefable": (36, (0, 0), (98,), (86, 92, 73, 261)),
	"tentacruel": (73, (11, 3), (29, 64), (45, 81, 39)), "kingler": (99, (11, 11), (52, 75), (45, 204)),
	"grumpig": (326, (14, 14), (47, 20), (48, 207)), "electrode": (101, (13, 13), (43, 9), (45, 48, 304, 47)),
	"muk": (89, (3, 3), (1, 60), (282, 92)), "gastrodon": (423, (11, 4), (60, 114), (282,)),
	"electivire": (466, (13, 13), (78,), (85, 86, 84)), "vaporeon": (134, (11, 11), (11,), (55, 33)),
	"torterra": (389, (12, 4), (65,), (86, 85)), "machamp": (68, (1, 1), (62, 99), (104, 107)),
}
CASES.update({f"guess5-{name}-{move}-{k}": Case(
	TRAINER, (0xA0000000 + 0x1D2E3F5 * k + move * 0x100 + species) & 0xFFFFFFFF, None, 2,
	{**LONG, (0, 0x00): u16(species), (0, TYPES): bytes(types), (0, ABILITY): bytes([abilities[k % len(abilities)]]),
	 (1, 0x0C): u16(move) + u16(33 if move != 33 else 45), (1, 0x2C): bytes([10, 35])}, flags=0x01)
	for name, (species, types, abilities, moves) in GUESSED.items() for move in moves for k in range(6)})

# Magic Guard (98) in the player's battler with a status: no loss at the turn's end and no draw to be stopped.
CASES.update({f"calmguard-{name}-{k}": Case(
	TRAINER, (0x9F000000 + 0x1D2E3F5 * k + status * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (0, ABILITY): bytes([98]), (0, 0x6C): bytes([status])}, flags=0x01)
	for name, status in (("poison", 0x08), ("burn", 0x10), ("paralysis", 0x40), ("toxic", 0x80)) for k in range(4)})

# Psywave (149, effect 88; battle-moves-2.md) beside Tackle for the trainer's Pokémon under flags 0x01 and 0x05,
# at a player its type can touch, one it cannot (Dark, 17) and Geodude with its two abilities.
CASES.update({f"psywave-ai{flags}-{name}-{k}": Case(
	TRAINER, (0xA3000000 + 0x1D2E3F5 * k + flags * 0x10000 + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(PSYWAVE) + u16(33), (1, 0x2C): bytes([15, 35]), **edit}, flags=flags)
	for flags in (0x01, 0x05) for i, (name, edit) in enumerate((
		("plain", {}), ("dark", {(0, TYPES): bytes([DARK_TYPE, DARK_TYPE])}),
		("pair", {(0, 0x00): u16(GEODUDE), (0, TYPES): bytes([ROCK, GROUND_TYPE]), (0, ABILITY): bytes([ROCK_HEAD])})))
	for k in range(4)})

# Flag 3's list (battle.md, Flag 3): under flags 0x0F, beside Tackle, Reflect (115), Light Screen (113), Smokescreen
# (108) and Confuse Ray (109), in its list, and Mean Look (212) and Swift (129), not in it.
CASES.update({f"setup-{move}-{k}": Case(
	TRAINER, (0xA8000000 + 0x1D2E3F5 * k + move * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x06): u16(20), (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35])}, flags=0x0F)
	for move in (115, 113, 108, 109, 212, 129) for k in range(4)})

# Punishment (386, effect 245; battle-moves.md, Punishment): the player's at a wild Pokémon whose stages are raised
# by 0, 3 and 8 in all, and the trainer's beside Tackle under flags 0x07 at the player raised by 0, 2, 3, 5, 6 and 8.
PUNISHMENT = 386


def raised(who: int, total: int) -> dict:
	"""Stages 1-7 of battler `who` raised by `total` in all, at most +6 each."""
	out, left = {}, total
	for stat in range(1, 8):
		step = min(left, 6)
		out[(who, 0x18 + stat)] = bytes([6 + step])
		left -= step
	return out


CASES.update({f"punish-wild-{total}-{k}": Case(
	WILD, (0xA7000000 + 0x1D2E3F5 * k + total * 0x100) & 0xFFFFFFFF, 0, 3,
	{**LONG, **player_move(PUNISHMENT, 5), **raised(1, total)})
	for total in (0, 3, 8) for k in range(3)})
CASES.update({f"punish-ai-{total}-{k}": Case(
	TRAINER, (0xA6000000 + 0x1D2E3F5 * k + total * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(PUNISHMENT) + u16(33), (1, 0x2C): bytes([5, 35]), **raised(0, total)}, flags=0x07)
	for total in (0, 2, 3, 5, 6, 8) for k in range(3)})

# Flag 5 (battle.md, Flag 5) beside flag 0, as trainer 446's 0x21: Punishment at the player raised by 0 or 3, and
# Petal Dance (effect 27), each beside Tackle.
CASES.update({f"punish-ai21-{total}-{k}": Case(
	TRAINER, (0xA6800000 + 0x1D2E3F5 * k + total * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(PUNISHMENT) + u16(33), (1, 0x2C): bytes([5, 35]), **raised(0, total)}, flags=0x21)
	for total in (0, 3) for k in range(6)})
CASES.update({f"petal-ai21-{k}": Case(
	TRAINER, (0xA6C00000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	{**LONG, (1, 0x0C): u16(33) + u16(80), (1, 0x2C): bytes([30, 20])}, flags=0x21)
	for k in range(6)})

# Flag 2's Brave Bird and Future Sight (battle-moves.md): Brave Bird (413) or Future Sight (248) beside Tackle under
# flags 0x07, at a plain player or one of a type that resists it (Rock, Dark).
CASES.update({f"f2hit-{name}-{setup}-{k}": Case(
	TRAINER, (0xB7000000 + 0x1D2E3F5 * k + move * 0x100 + i) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07)
	for name, move, resist in (("bbird", 413, 5), ("future", 248, 17))
	for i, (setup, extra) in enumerate({"plain": {}, "resisted": {(0, TYPES): bytes([resist, resist])}}.items())
	for k in range(4)})

# Flag 2's recoil block (battle-moves-2.md, Flare Blitz and Head Smash): Flare Blitz (394), Head Smash (457) or Take
# Down (36) beside Tackle under flags 0x07, at a plain player or one of a type that resists it (Water, Fighting,
# Rock), or with the trainer's Pokémon's ability Rock Head, which flag 2 favours and which keeps the recoil off.
CASES.update({f"recoil2-{name}-{setup}-{k}": Case(
	TRAINER, (0xB7400000 + 0x1D2E3F5 * k + move * 0x100 + i) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07)
	for name, move, resist in (("flare", 394, 11), ("smash", 457, 1), ("takedown", 36, 5))
	for i, (setup, extra) in enumerate({"plain": {}, "resisted": {(0, TYPES): bytes([resist, resist])},
	                                     "rockhead": {(1, ABILITY): bytes([ROCK_HEAD])}}.items())
	for k in range(12 if name == "smash" else 4)})

# Flag 2's Rest (battle-moves.md, Rest): Rest (156) beside Tackle under flags 0x07, the trainer's Pokémon at 100%, 75%,
# 65%, 45%, 35% and 30% of 200 HP, faster (speed 40) or slower (5) than the player (20).
CASES.update({f"rest2-{pace}-{hp}-{k}": Case(
	TRAINER, (0xB8400000 + 0x1D2E3F5 * k + speed * 0x10000 + hp) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, HP): u16(hp), (0, BATTLER_SPEED): u16(20), (1, BATTLER_SPEED): u16(speed),
	 (1, 0x0C): u16(156) + u16(33), (1, 0x2C): bytes([10, 35])}, flags=0x07)
	for pace, speed in (("fast", 40), ("slow", 5)) for hp in (200, 150, 130, 90, 70, 60) for k in range(3)})

# Flag 3 with two-stat raises (battle.md, Flag 3): Calm Mind (347, listed) or Dragon Dance (349, not) beside Tackle
# under flags 0x0F, at full HP and at half.
CASES.update({f"setup3-{name}-{hp}-{k}": Case(
	TRAINER, (0xB8800000 + 0x1D2E3F5 * k + move * 0x100 + hp) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, HP): u16(hp), (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=0x0F)
	for name, move in (("calm", 347), ("dance", 349)) for hp in (200, 100) for k in range(6)})

# Surf (57, effect 257; battle-moves.md, Surf): the player's against the wild Starly's Tackle, and the trainer's beside
# Tackle under flags 0x07 at the Turtwig (which resists it) and at a Chimchar made Fire (weak to it).
CASES.update({
	**{f"surf-player-{k}": Case(WILD, (0xB9000000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
	                            {**LONG, **player_move(57, 15)}) for k in range(4)},
	**{f"surf-ai-{name}-{k}": Case(TRAINER, (0xB9100000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	                               {**LONG, (1, 0x0C): u16(57) + u16(33), (1, 0x2C): bytes([15, 35]), **extra},
	                               flags=0x07)
	   for i, (name, extra) in enumerate((("grass", {}), ("fire", {(0, TYPES): bytes([10, 10])})))
	   for k in range(6)},
})

# Flag 2's Swords Dance (14, effect 50; battle-moves-2.md, Flag 2's raises): beside Tackle under flags 0x07 at full HP,
# 60% and 30%, its Attack at +0 or +3.
CASES.update({f"swords2-{hp}-{st}-{k}": Case(
	TRAINER, (0xB9600000 + 0x1D2E3F5 * k + hp * 0x100 + st) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, HP): u16(hp), (1, 0x19): bytes([6 + st]), (1, 0x0C): u16(14) + u16(33),
	 (1, 0x2C): bytes([20, 35])}, flags=0x07)
	for hp in (200, 120, 60) for st in (0, 3) for k in range(4)})
CASES.update({f"swords2-mid-{hp}-{k}": Case(
	TRAINER, (0xB9700000 + 0x1D2E3F5 * k + hp * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, HP): u16(hp), (1, 0x0C): u16(14) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=0x07)
	for hp in (140, 110, 90) for k in range(6)})

# Flag 2's Endure (203, effect 116; battle-moves.md, Endure): beside Tackle under flags 0x07 at 100%, 50%, 30%, 10%
# and 2% of its HP.
CASES.update({f"endure2-{hp}-{k}": Case(
	TRAINER, (0xB9800000 + 0x1D2E3F5 * k + hp * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, HP): u16(hp), (1, 0x0C): u16(203) + u16(33), (1, 0x2C): bytes([10, 35])}, flags=0x07)
	for hp in (200, 100, 60, 20, 4) for k in range(5)})

# The AI's type reading with the same-type boost (battle.md, The AI's type reading): the trainer's Ember beside Tackle
# under flags 0x03 at a Grass and Bug player (four times; the strongest short of a knock-out draws), and with
# Adaptability at a Normal player (read as twice, no draw); its Slash (163) beside Tackle under flags 0x07 made Normal
# (a same-type neutral move reads 60: no draw) or not.
CASES.update({
	**{f"read-four-{k}": Case(TRAINER, (0xB9B00000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 3,
	                          {**LONG, (0, TYPES): bytes([12, 6]), (1, 0x0C): u16(52) + u16(33),
	                           (1, 0x2C): bytes([25, 35])}, flags=0x03) for k in range(6)},
	**{f"read-adapt-normal-{k}": Case(TRAINER, (0xB9C00000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 3,
	                                  {**LONG, (0, TYPES): bytes([0, 0]), (1, ABILITY): bytes([91]),
	                                   (1, 0x0C): u16(52) + u16(33), (1, 0x2C): bytes([25, 35])}, flags=0x03)
	   for k in range(4)},
	**{f"read-slash-{name}-{k}": Case(TRAINER, (0xB9D00000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	                                  {**LONG, (1, 0x0C): u16(163) + u16(33), (1, 0x2C): bytes([20, 35]), **extra},
	                                  flags=0x07)
	   for i, (name, extra) in enumerate((("fire", {}), ("normal", {(1, TYPES): bytes([0, 0])}))) for k in range(5)},
})

# A status move of a type the player is four times weak to (battle.md, Flag 1's type reading), beside Tackle: Hail, Sandstorm, Stealth Rock,
# Sunny Day, Rain Dance and Aqua Ring.
FOUR_TIMES = {"hail": (258, (12, 4)), "sand": (201, (10, 2)), "rocks": (446, (10, 2)), "sun": (241, (12, 6)), "rain": (240, (4, 5)), "ring": (392, (4, 5))}
CASES.update({f"weakto-{name}-{flags}-{k}": Case(
	TRAINER, (0x60000000 + 0x1D2E3F5 * k + 0x51F2B3 * i + flags * 0x10000) & 0xFFFFFFFF, None, 4,
	{**LONG, (0, TYPES): bytes(types), (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=flags)
	for i, (name, (move, types)) in enumerate(FOUR_TIMES.items()) for flags in (0x03, 0x07) for k in range(4)})

# The guess with Captivate (445) and Attract (213) by a female foe under flags 0x01, at the player made a species of two abilities (battle.md,
# The AI's ability guess): Swinub (Oblivious), Tentacool (Clear Body), Glameow (neither); with Mold Breaker; and by a male foe.
LOVED = {"swinub": 220, "tentacool": 72, "glameow": 431}
CASES.update({f"loveguess-{name}-{who}-{how}-{k}": Case(
	TRAINER, (0x61000000 + 0x1D2E3F5 * k + 0x51F2B3 * i + 0x3D4C5 * j + n * 0x1357) & 0xFFFFFFFF, None, 4,
	{**LONG, **MALE, **FEMALE_FOE, (0, 0): u16(species), (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([15, 35]), **extra}, flags=0x01)
	for i, (name, move) in enumerate({"captivate": 445, "attract": 213}.items()) for j, (who, species) in enumerate(LOVED.items())
	for n, (how, extra) in enumerate({"plain": {}, "breaker": {(1, ABILITY): bytes([104])}, "male": MALE_FOE}.items()) for k in range(2)})

# Flag 2's Cosmic Power (battle-moves.md, Cosmic Power): Cosmic Power (322) beside Tackle under flags 0x07, at full HP,
# at 60% and at 30%, with its Sp. Def at +0 or +2.
CASES.update({f"cosmic2-{hp}-{sd}-{k}": Case(
	TRAINER, (0xB8C00000 + 0x1D2E3F5 * k + hp * 0x100 + sd) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, HP): u16(hp), (1, 0x1D): bytes([6 + sd]), (1, 0x0C): u16(322) + u16(33),
	 (1, 0x2C): bytes([20, 35])}, flags=0x07)
	for hp in (200, 120, 60) for sd in (0, 2) for k in range(4)})

# Taunt (269) beside Tackle under flags 0x07, which has no flag 2 block (battle-moves.md, Taunt).
CASES.update({f"taunt2-{k}": Case(TRAINER, (0xC2000000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(269) + u16(33), (1, 0x2C): bytes([20, 35]), **player_move(33)}, flags=0x07)
	for k in range(8)})

# The same under flags 0x21, which flag 5 has no block for either.
CASES.update({f"taunt5-{k}": Case(TRAINER, (0xC2800000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(269) + u16(33), (1, 0x2C): bytes([20, 35]), **player_move(33)}, flags=0x21)
	for k in range(8)})

# Tickle (321) beside Tackle under flags 0x07, which flag 2 scores as a Defense drop (battle-moves.md, Tickle): the
# trainer's Pokemon at 100% or 50% of its HP, the player's Defense at +0 or -3, the player at 100% or 60%; and Uproar
# (253) beside Tackle, which flag 2 has no block for (battle-moves.md, Uproar).
CASES.update({f"tickle2-{own}-{stage}-{theirs}-{k}": Case(
	TRAINER, (0xC3000000 + 0x1D2E3F5 * k + own * 0x10000 + stage * 0x100 + theirs) & 0xFFFFFFFF, None, 2,
	{**LONG, (1, HP): u16(own * 2), (0, HP): u16(theirs * 2), (0, 0x18 + 2): bytes([stage]),
	 (1, 0x0C): u16(321) + u16(33), (1, 0x2C): bytes([20, 35]), **player_move(33)}, flags=0x07)
	for own in (100, 50) for stage in (6, 3) for theirs in (100, 60) for k in range(2)})
CASES.update({f"uproar2-{k}": Case(TRAINER, (0xC4000000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(253) + u16(33), (1, 0x2C): bytes([10, 35]), **player_move(33)}, flags=0x07)
	for k in range(6)})

# Flag 5 with Mud Sport (300), Feint (364), Protect (182), Sandstorm (201) and Magnitude (222) beside Tackle under
# flags 0x21 (battle.md, Flag 5): Feint at a player using Tackle or Protect.
CASES.update({f"chant5-{name}-{k}": Case(
	TRAINER, (0xC0000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x21)
	for i, (name, move, extra) in enumerate((("mudsport", 300, {}), ("feint", 364, {}),
	                                         ("feint-protect", 364, FEINT_SETUPS["protect"]),
	                                         ("protect", 182, {}), ("sandstorm", 201, {}), ("magnitude", 222, {})))
	for k in range(6)})

# And Self-Destruct (120), its user at level 2, too little experience for the player's level, with its copy sent in
# after it faints; and Low Kick (67) and Grass Knot (447), whose power the AI's estimate leaves at 0.
CASES.update({f"chant5-blast-{k}": Case(TRAINER, (0xC0000000 + 0x1D2E3F5 * k + 6 * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(120) + u16(33), (1, 0x2C): bytes([10, 35]), (1, LEVEL): bytes([2])}, flags=0x21,
	switch="enemy") for k in range(6)})
CASES.update({f"chant5-{name}-{k}": Case(TRAINER, (0xC0000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35])}, flags=0x21)
	for i, (name, move) in ((7, ("lowkick", 67)), (8, ("grassknot", 447))) for k in range(6)})

# Sucker Punch under flags 1 and 2 (battle-moves.md, Sucker Punch): Sucker Punch (389) beside Tackle under flags
# 0x07 and 0x27, at a plain player, a Dark one (resists) and a Ghost one (weak).
CASES.update({f"sucker2-{setup}-{flags:x}-{k}": Case(
	TRAINER, (0xB9000000 + 0x1D2E3F5 * k + i * 0x100 + flags) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(389) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=flags)
	for i, (setup, extra) in enumerate({"plain": {}, "dark": {(0, TYPES): bytes([17, 17])},
	                                    "ghost": {(0, TYPES): bytes([7, 7])}}.items())
	for flags in (0x07, 0x27) for k in range(3)})

# Revenge under flag 5 (battle-moves.md, Revenge and Avalanche): as the revenge cases, under flags 0x21 and 0x27.
CASES.update({f"revenge5-{name}-{flags:x}-{k}": Case(
	TRAINER, (0xBB000000 + 0x1D2E3F5 * k + i * 0x100 + flags) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(279) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=flags)
	for i, (name, extra) in enumerate(REVENGE_SETUPS.items()) for flags in (0x21, 0x27) for k in range(3)})

# Gyro Ball under flag 2 (battle-moves.md, Gyro Ball): Gyro Ball (360) beside Tackle under flags 0x07, by the order.
CASES.update({f"gyro2-{order}-{k}": Case(
	TRAINER, (0xBD000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(360) + u16(33), (1, 0x2C): bytes([5, 35]), **extra}, flags=0x07, compared=True)
	for i, (order, extra) in enumerate(ORDER.items()) for k in range(4)})

# Flag 2's speed-drop chances (battle-moves-2.md, Stat drops by chance): Icy Wind (196), Rock Tomb (317), Mud Shot
# (341) or Bubble (145, not read by flag 2) beside Tackle under flags 0x07, by the order.
CASES.update({f"slow2-{move}-{order}-{k}": Case(
	TRAINER, (0xBE000000 + 0x1D2E3F5 * k + i * 0x100 + move) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07, compared=True)
	for move in (196, 317, 341, 145) for i, (order, extra) in enumerate(ORDER.items()) for k in range(3)})

# Flag 2's Curse (174; battle-moves.md, Curse) beside Tackle under flags 0x07: a Normal user at Defense 0, +2 or +4,
# or a Ghost (type 7) at 100% or 60% of its HP.
CURSE_SETUPS = {
	"even": {}, "up2": {(1, 0x18 + 2): bytes([8])}, "up4": {(1, 0x18 + 2): bytes([10])},
	"ghost": {(1, TYPES): bytes([7, 7])}, "ghost-hurt": {(1, TYPES): bytes([7, 7]), (1, HP): u16(120)},
}
CASES.update({f"curse2-{name}-{k}": Case(
	TRAINER, (0xCC000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(174) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07)
	for i, (name, extra) in enumerate(CURSE_SETUPS.items()) for k in range(4)})

# Flag 2's Stockpile (254) and Spit Up (255) beside Tackle under flags 0x07 and 0x05, six turns.
CASES.update({f"spit2-{flags:x}-{k}": Case(
	TRAINER, (0xCD000000 + 0x1D2E3F5 * k + flags * 0x100) & 0xFFFFFFFF, None, 6,
	{**LONG, (1, 0x0C): u16(254) + u16(255) + u16(33), (1, 0x2C): bytes([20, 10, 35])}, flags=flags)
	for flags in (0x07, 0x05) for k in range(6)})

# Flag 2's Swallow (256) and Spite (180) beside Stockpile or Tackle under flags 0x07: Stockpile, Swallow and Tackle at
# 100% or 50% of the trainer's Pokémon's HP, by the order; Spite and Tackle.
CASES.update({f"swallow2-{order}-{hp}-{k}": Case(
	TRAINER, (0xCE000000 + 0x1D2E3F5 * k + i * 0x10000 + hp) & 0xFFFFFFFF, None, 6,
	{**LONG, (1, HP): u16(hp * 2), (1, 0x0C): u16(254) + u16(256) + u16(33), (1, 0x2C): bytes([20, 10, 35]),
	 **extra}, flags=0x07)
	for i, (order, extra) in enumerate(list(ORDER.items())[:2]) for hp in (100, 50) for k in range(3)})

# Flag 2's Assurance (372) beside Tackle under flags 0x07, by the order, at a plain player or a Fighting one (it
# resists Dark), and with the trainer's Pokémon holding Rough Skin.
CASES.update({f"assure2-{order}-{name}-{k}": Case(
	TRAINER, (0xD0000000 + 0x1D2E3F5 * k + i * 0x10000 + j * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(372) + u16(33), (1, 0x2C): bytes([10, 35]), **extra, **setup}, flags=0x07)
	for i, (order, extra) in enumerate(ORDER.items())
	for j, (name, setup) in enumerate({"plain": {}, "resisted": {(0, TYPES): bytes([1, 1])},
	                                   "rough": {(1, ABILITY): bytes([24])}}.items()) for k in range(4)})
CASES.update({f"snore-ai{flags:x}-{sleep}-{k}": Case(
	TRAINER, (0xD1800000 + 0x1D2E3F5 * k + flags * 0x100 + sleep) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x6C): bytes([sleep]), (1, 0x0C): u16(173) + u16(33), (1, 0x2C): bytes([15, 35])}, flags=flags)
	for flags in (0x01, 0x07) for sleep in (0, 4) for k in range(4)})
CASES.update({f"spite2-{k}": Case(
	TRAINER, (0xCE800000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(180) + u16(33), (1, 0x2C): bytes([10, 35])}, flags=0x07) for k in range(8)})

# Focus Energy (116) beside Tackle under flags 0x07 (battle-moves-2.md, Focus Energy, Poison Gas and Fake Out): flag 2
# has no block for it; three turns, so it is used and then refused as already set.
CASES.update({f"focus2-{k}": Case(
	TRAINER, (0xB7800000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(116) + u16(33), (1, 0x2C): bytes([30, 35])}, flags=0x07) for k in range(10)})
CASES.update({f"cross-ai-{name}-{k}": Case(
	TRAINER, (0xB8800000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(440) + u16(33), (1, 0x2C): bytes([20, 35]), (0, TYPES): bytes(types)}, flags=0x07)
	for i, (name, types) in enumerate((("grass", [12, 12]), ("normal", [0, 0]), ("rock", [5, 5])))
	for k in range(8)})
CASES.update({f"tri-ai-{k}": Case(
	TRAINER, (0xB9800000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(161) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=0x07) for k in range(10)})
CASES.update({f"cosmic-ai-{d}-{sd}-{k}": Case(
	TRAINER, (0xBA800000 + 0x1D2E3F5 * k + d * 0x100 + sd) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(322) + u16(33), (1, 0x2C): bytes([20, 35]), (1, 0x18 + 2): bytes([d]),
	 (1, 0x18 + 5): bytes([sd])}, flags=0x01)
	for d, sd in ((6, 6), (9, 6), (6, 9), (12, 6), (6, 12), (12, 12)) for k in range(3)})

# Flag 2's Dragon Dance (battle-moves.md, Dragon Dance): Dragon Dance (349) beside Tackle under flags 0x07, by the
# order, at 100% or 40% of its HP.
CASES.update({f"dance2-{order}-{own}-{k}": Case(
	TRAINER, (0xBC000000 + 0x1D2E3F5 * k + i * 0x10000 + own) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, HP): u16(own * 2), (1, 0x0C): u16(349) + u16(33), (1, 0x2C): bytes([20, 35]), **extra},
	flags=0x07, compared=True)
	for i, (order, extra) in enumerate(ORDER.items()) for own in (100, 40) for k in range(5)})

# The trainer's beside Tackle under flags 0x07 (battle-moves.md, Mirror Move): the player's last move in flag 2's list
# (ExtremeSpeed, 245) or not (Tackle), the player faster or slower.
CASES.update({f"mirror-ai7-{move}-{speed}-{k}": Case(
	TRAINER, (0x2E800000 + 0x4D5E6F7 * k + move * 0x100 + speed) & 0xFFFFFFFF, None, 6,
	{**LONG, **player_move(move, 35), (0, 0x06): u16(speed), (1, 0x06): u16(50),
	 (1, 0x0C): u16(MIRROR_MOVE) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=0x07)
	for move in (245, 33) for speed in (5, 200) for k in range(6)})

# Helping Hand (270, effect 176) beside Tackle for the trainer's Pokemon in a single battle, where it fails.
CASES.update({f"help-ai{flags}-{k}": Case(
	TRAINER, (0x2F000000 + 0x4D5E6F7 * k + flags * 0x10000) & 0xFFFFFFFF, None, 6,
	{**LONG, **player_move(33, 35), (1, 0x0C): u16(270) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=flags)
	for flags in (0x01, 0x07) for k in range(6)})

# Sky Uppercut (327, effect 207; battle-moves-2.md): the player's at the wild Starly, and the trainer's beside Tackle under
# flags 0x01 and 0x21, the player Normal or Ghost.
UPPERCUT = 327
CASES.update({
	**{f"upper-wild-{k}": Case(WILD, (0x32000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
	                           {**LONG, **player_move(UPPERCUT, 15)}) for k in range(8)},
	**{f"upper-ai{flags}-{name}-{k}": Case(
		TRAINER, (0x32800000 + 0x4D5E6F7 * k + flags * 0x10000 + i) & 0xFFFFFFFF, None, 5,
		{**LONG, **player_move(33, 35), **edit, (1, 0x0C): u16(UPPERCUT) + u16(33), (1, 0x2C): bytes([15, 35])},
		flags=flags)
	   for flags in (0x01, 0x21) for i, (name, edit) in enumerate((("plain", {}), ("ghost", {(0, TYPES): GHOST_TYPES})))
	   for k in range(5)},
	# at a Starly up in Bounce (340), which it strikes with no extra power
	**{f"upper-bounce-{k}": Case(WILD, (0x33000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                             {**LONG, **player_move(UPPERCUT, 15), (0, 0x06): u16(5), (1, 0x06): u16(50),
	                              (1, 0x0C): u16(340), (1, 0x2C): bytes([5])}) for k in range(5)},
})

# Hammer Arm (359, effect 218; battle-moves.md, Hammer Arm): the player's at the wild Starly's Tackle, and at a Starly
# of 6 HP so the hit knocks it out; the trainer's beside Tackle under flags 0x07 against the player at speed 100, the
# trainer's Pokémon slower (5), as fast (100) and faster (300), and faster against a Psychic player (14), which
# resists it.
HAMMER_ARM, PSYCHIC = 359, 14
CASES.update({
	**{f"harm-player{k}": Case(WILD, (0xD1000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                           {**LONG, **player_move(HAMMER_ARM, 10)}) for k in range(6)},
	**{f"harm-ko{k}": Case(WILD, (0xD2000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 3,
	                       {**player_move(HAMMER_ARM, 10), (1, HP): u16(6)}, closing=True) for k in range(6)},
	**{f"harm-ai-{kind}-{speed}-{k}": Case(
		TRAINER, (0xD3000000 + 0x1B2C3D5 * k + kind * 0x10000 + speed) & 0xFFFFFFFF, None, 4,
		{**LONG, (0, 0x06): u16(100), (0, TYPES): bytes([kind, kind]), (1, 0x06): u16(speed),
		 (1, 0x0C): u16(HAMMER_ARM) + u16(33), (1, 0x2C): bytes([10, 35])}, flags=0x07)
	   for kind, speed in ((12, 5), (12, 100), (12, 300), (PSYCHIC, 300)) for k in range(5)},
})

# Power Swap (384, effect 243) and Guard Swap (385, effect 244; battle-moves.md, Power Swap and Guard Swap): the
# player's at the wild Starly raising its own stages beside Tackle (Swords Dance 14 or Nasty Plot 417 for Power Swap,
# Harden 106 or Amnesia 133 for Guard Swap); the trainer's beside Tackle at the player raising Attack (Swords Dance)
# or Defence (Harden), under flags 0x01, 0x05 and 0x07.
POWER_SWAP, GUARD_SWAP = 384, 385
SWAPS = (("power", POWER_SWAP, ((("sd", 14), ("np", 417)))), ("guard", GUARD_SWAP, (("harden", 106), ("amnesia", 133))))
CASES.update({
	**{f"swap-{kind}-{name}{k}": Case(WILD, (0xD5000000 + 0x4D5E6F7 * k + i * 0x100000 + j * 0x10000) & 0xFFFFFFFF,
	                                  None, 6, {**LONG, **player_move(move, 10),
	                                            (1, 0x0C): u16(raise_move) + u16(33), (1, 0x2C): bytes([20, 35])})
	   for i, (kind, move, raises) in enumerate(SWAPS) for j, (name, raise_move) in enumerate(raises) for k in range(4)},
	**{f"swap-ai{flags}-{kind}-{k}": Case(TRAINER, (0xD6000000 + 0x4D5E6F7 * k + flags * 0x100000 + i * 0x10000)
	                                      & 0xFFFFFFFF, None, 6,
	                                      {**LONG, **player_move(raises[0][1], 30),
	                                       (1, 0x0C): u16(33) + u16(move), (1, 0x2C): bytes([30, 10])}, flags=flags)
	   for i, (kind, move, raises) in enumerate(SWAPS) for flags in (0x01, 0x05, 0x07) for k in range(5)},
})

# Belly Drum (187, effect 142; battle-moves.md, Belly Drum): the player's at the wild Starly at 200, 101 and 100 of
# 200 HP, and with its Attack at +6; the Starly's beside Tackle; and the trainer's beside Tackle under flags 0x01 and
# 0x07 at 200, 160, 120 and 100 of 200 HP.
BELLY_DRUM = 187
CASES.update({
	**{f"bdrum-player-{hp}-{k}": Case(WILD, (0xD7000000 + 0x4D5E6F7 * k + hp * 0x1000) & 0xFFFFFFFF, None, 3,
	                                  {**LONG, **player_move(BELLY_DRUM, 10), (0, HP): u16(hp)})
	   for hp in (200, 101, 100) for k in range(3)},
	**{f"bdrum-top-{k}": Case(WILD, (0xD7800000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 2,
	                          {**LONG, **player_move(BELLY_DRUM, 10), (0, 0x19): bytes([12])}) for k in range(3)},
	**{f"bdrum-wild-{k}": Case(WILD, (0xD8000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 4,
	                           {**LONG, (1, 0x0C): u16(BELLY_DRUM) + u16(33), (1, 0x2C): bytes([10, 35])})
	   for k in range(4)},
	**{f"bdrum-ai{flags}-{hp}-{k}": Case(TRAINER, (0xD9000000 + 0x4D5E6F7 * k + flags * 0x100000 + hp * 0x100)
	                                     & 0xFFFFFFFF, None, 4,
	                                     {**LONG, (1, HP): u16(hp), (1, 0x0C): u16(33) + u16(BELLY_DRUM),
	                                      (1, 0x2C): bytes([35, 10])}, flags=flags)
	   for flags in (0x01, 0x07) for hp in (200, 160, 120, 100) for k in range(3)},
})

# Natural Gift (363, effect 222; battle-moves.md, Natural Gift): the player's at the wild Starly holding Razz (168),
# Tamato (174) or Pomeg (169) Berry or nothing, and holding Tamato at a Ghost Starly (types 7); the trainer's beside
# Tackle under flags 0x07 holding Razz Berry or nothing, at a Normal or a Ghost player, and holding a berry whose
# type cannot touch the player: Rabuta (177, Ghost) at a Normal player, Hondew (172, Ground) at a Flying one (2).
NATURAL_GIFT, GHOST = 363, 7
GIFT_ITEMS = (168, 174, 169, 0)
CASES.update({
	**{f"ngift-player-{item}-{k}": Case(WILD, (0xDA000000 + 0x4D5E6F7 * k + item * 0x1000) & 0xFFFFFFFF, None, 3,
	                                    {**LONG, **player_move(NATURAL_GIFT, 15), (0, HELD_ITEM): u16(item)})
	   for item in GIFT_ITEMS for k in range(3)},
	**{f"ngift-ghost-{k}": Case(WILD, (0xDA800000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 2,
	                            {**LONG, **player_move(NATURAL_GIFT, 15), (0, HELD_ITEM): u16(174),
	                             (1, TYPES): bytes([GHOST, GHOST])}) for k in range(3)},
	**{f"ngift-ai-{item}-{kind}-{k}": Case(
		TRAINER, (0xDB000000 + 0x4D5E6F7 * k + item * 0x1000 + kind * 0x10) & 0xFFFFFFFF, None, 4,
		{**LONG, (0, TYPES): bytes([kind, kind]), (1, HELD_ITEM): u16(item),
		 (1, 0x0C): u16(NATURAL_GIFT) + u16(33), (1, 0x2C): bytes([15, 35])}, flags=0x07)
	   for item in (168, 0) for kind in (0, GHOST) for k in range(3)},
	**{f"ngift-immune-{item}-{kind}-{k}": Case(
		TRAINER, (0xDB800000 + 0x4D5E6F7 * k + item * 0x1000 + kind * 0x10) & 0xFFFFFFFF, None, 3,
		{**LONG, (0, TYPES): bytes([kind, kind]), (1, HELD_ITEM): u16(item),
		 (1, 0x0C): u16(NATURAL_GIFT) + u16(33), (1, 0x2C): bytes([15, 35])}, flags=0x07)
	   for item, kind in ((177, 0), (172, 2)) for k in range(3)},
})

# The trainer AI with Horn Drill (32, effect 38; battle-moves.md, Horn Drill) beside Tackle under flags 0x01, 0x07,
# 0x11 and 0x21, the player at level 10 and the trainer's Pokémon at 15, 10 or 5, and at 15 against a Ghost player.
HORN_DRILL = 32
CASES.update({f"ohko-ai{flags:x}-{name}-{k}": Case(
	TRAINER, (0xDD000000 + 0x4D5E6F7 * k + flags * 0x100000 + i * 0x1000) & 0xFFFFFFFF, None, 4,
	{**LONG, (0, LEVEL): bytes([10]), (1, LEVEL): bytes([level]), (1, 0x0C): u16(HORN_DRILL) + u16(33),
	 (1, 0x2C): bytes([5, 35]), **extra}, flags=flags, settle=450)
	for flags in (0x01, 0x07, 0x11, 0x21)
	for i, (name, level, extra) in enumerate((("above", 15, {}), ("equal", 10, {}), ("below", 5, {}),
	                                          ("ghost", 15, {(0, TYPES): bytes([GHOST, GHOST])})))
	for k in range(3)})

# Helping Hand (270, effect 176; battle-moves.md, Helping Hand) beside Tackle for the trainer's Pokémon under flags
# 0x21: in a single battle it fails, and flag 5 makes its draw for it.
CASES.update({f"hhand21-{k}": Case(TRAINER, (0xDF000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
                                   {**LONG, (1, 0x0C): u16(270) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=0x21)
              for k in range(8)})

# Fake Out (252, effect 158; battle-moves-2.md, Fake Out) beside Tackle for the trainer's Pokémon under flags 0x21.
CASES.update({f"fakeout21-{k}": Case(TRAINER, (0xE0000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
                                     {**LONG, (1, 0x0C): u16(252) + u16(33), (1, 0x2C): bytes([10, 35])}, flags=0x21)
              for k in range(8)})

# Fury Cutter (210, effect 119; battle-moves-2.md, Fury Cutter) beside Tackle for the trainer's Pokémon under flags
# 0x07.
CASES.update({f"cutter7-{k}": Case(TRAINER, (0xE8000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
                                   {**LONG, (1, 0x0C): u16(33) + u16(210), (1, 0x2C): bytes([30, 20])}, flags=0x07)
              for k in range(10)})

# Flail (175, effect 99; battle-moves.md, Flail and Reversal) beside Tackle for the trainer's Pokémon under flags 0x07,
# faster (speed 200) or slower (speed 1) than the player, at 200, 130, 110, 70, 50, 30 and 10 of its 200 HP.
CASES.update({f"flail7-{pace}-{hp}-{k}": Case(TRAINER, (0xE9000000 + 0x4D5E6F7 * k + hp * 0x1000 + i) & 0xFFFFFFFF,
                                              None, 4, {**LONG, (1, 0x0C): u16(33) + u16(175),
                                                        (1, 0x2C): bytes([30, 15]), (1, HP): u16(hp),
                                                        (1, SPEED): u16(speed)}, flags=0x07)
              for i, (pace, speed) in enumerate((("fast", 200), ("slow", 1)))
              for hp in (200, 130, 110, 70, 50, 30, 10) for k in range(3)})

# The trainer's Metal Burst beside Tackle under flags 0x07: faster, slower (speed 1), slower at 50 and 20 of its 200
# HP, and slower at a sleeping player.
BURST_AI = {"fast": {}, "slow": {(1, SPEED): u16(1)}, "half": {(1, SPEED): u16(1), (1, HP): u16(50)},
            "low": {(1, SPEED): u16(1), (1, HP): u16(20)}, "asleep": {(1, SPEED): u16(1), (0, STATUS): bytes([3])}}
CASES.update({f"burst7-{at}-{k}": Case(TRAINER, (0xEE000000 + 0x4D5E6F7 * k + i * 0x10000) & 0xFFFFFFFF, None, 4,
                                       {**LONG, (1, 0x0C): u16(33) + u16(368), (1, 0x2C): bytes([35, 10]), **edit},
                                       flags=0x07)
              for i, (at, edit) in enumerate(BURST_AI.items()) for k in range(5)})

# Conversion 2 (176, effect 93; battle-moves-2.md, Conversion 2): the player's against the wild Starly's Tackle and
# Growl, against Ember in their place, and slower at +6 evasion so the foe's moves miss; and the trainer's beside
# Tackle under flags 0x07.
CONVERSION_2, EMBER = 176, 52
CONVERSION = {"tackle": (WILD, {}), "ember": (WILD, {(1, 0x0C): u16(EMBER), (1, 0x2C): bytes([25])}),
              "trainer": (TRAINER, None), "evade": (WILD, {(0, 0x1F): bytes([12]), (0, SPEED): u16(1)})}
CASES.update({f"conv2-{at}-{k}": Case(state, (0xEF000000 + 0x4D5E6F7 * k + i * 0x10000) & 0xFFFFFFFF, None, 5,
                                      {**LONG, **(player_move(CONVERSION_2, 30) if edit is not None else
                                                  {(1, 0x0C): u16(33) + u16(CONVERSION_2), (1, 0x2C): bytes([35, 30])}),
                                       **(edit or {})},
                                      flags=0x07 if edit is None else None)
              for i, (at, (state, edit)) in enumerate(CONVERSION.items()) for k in range(6)})
