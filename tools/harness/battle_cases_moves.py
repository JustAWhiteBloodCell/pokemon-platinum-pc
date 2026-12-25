"""battle_turns.py's cases of the moves' effects: by the player, by the wild foe and by a trainer's Pokemon."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import (ABILITY, ACID, AS_WATER, BLIZZARD, BONDING, BURNED, Case, CLOSE_COMBAT,  # noqa: E402
                         CONFUSE_RAY, FEINT_SETUPS, FLY, FOE_TACKLE, FOUR, GEODUDE, GHOST_TYPES, GROUND_TYPE,
                         guard_case, GUARD_USED, HAIL, HP, HUGE, IRON_TAIL, LAST_RESORT, LEAF_STORM, LEVEL, LONG,
                         MAX_HP, MEGA_KICK, MIRROR_MOVE, MOLD_BREAKER, MUD_SLAP, ORDER, PLAYER_FASTER, player_move,
                         PLAYER_SLOWER, PSYWAVE, REVENGE_SETUPS, ROCK, ROCK_HEAD, ROCK_TOMB, ROLE_PLAY, SHADOW_FORCE,
                         SLOW, SOLARBEAM, SOLID, SPEED, SWAGGER, TAKE_DOWN, TRAINER, TWO, TYPES, u16, WHIRLPOOL, WILD,
                         YAWN)

CASES: dict[str, Case] = {}

# Stat-stage moves (battle.md, Stat-stage moves): the player uses one in slot 0 every turn, raising its own stage or
# lowering the wild Starly's, eight turns, past the limit for most; or the Starly, or the trainer's Pokémon, has stat
# moves beside Tackle, so its choice and the stages change the damage, the order and the hits.
STAT_SELF = {"withdraw": 110, "growth": 74, "double-team": 104, "defense-curl": 111, "swords-dance": 14,
             "agility": 97, "iron-defense": 334, "amnesia": 133, "meditate": 96, "nasty-plot": 417}
STAT_FOE = {"tail-whip": 39, "sand-attack": 28, "string-shot": 81, "screech": 103, "charm": 204,
            "sweet-scent": 230, "scary-face": 184, "metal-sound": 319}
ENEMY_STATS = {(1, 0x0C): u16(33) + u16(14) + u16(28) + u16(110), (1, 0x2C): bytes([30, 30, 15, 40])}
CASES.update({f"stat-{name}{k}": Case(WILD, (0x5A000000 + 0x2B3C4D5 * (7 * k + i)) & 0xFFFFFFFF, None, 8,
                                      {**LONG, **player_move(move)})
              for i, (name, move) in enumerate({**STAT_SELF, **STAT_FOE}.items()) for k in range(2)})
CASES.update({f"stat-enemy{k}": Case(WILD, (0x5B000000 + 0x3C4D5E6 * k) & 0xFFFFFFFF, None, 10, {**LONG, **ENEMY_STATS})
              for k in range(6)})
CASES.update({f"stat-trainer{k}": Case(TRAINER, (0x5C000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 10,
                                        {**LONG, **ENEMY_STATS}) for k in range(6)})

# Calm Mind (347, effect 211: the user's special attack and special defence +1): the player's every turn, from stage 6
# and with one or both stages at 12; the trainer's Pokémon's beside Tackle, and with its special attack at 12.
CALM_MIND = 347
ENEMY_CALM = {(1, 0x0C): u16(33) + u16(CALM_MIND), (1, 0x2C): bytes([30, 20])}
CASES.update({
	**{f"calm-{name}{k}": Case(WILD, (0x5D000000 + 0x2B3C4D5 * (5 * k + i)) & 0xFFFFFFFF, None, 8,
	                           {**LONG, **player_move(CALM_MIND), **extra})
	   for i, (name, extra) in enumerate((("player", {}), ("spdef-max", {(0, 0x1D): bytes([12])}),
	                                      ("both-max", {(0, 0x1C): bytes([12, 12])}))) for k in range(3)},
	**{f"calm-trainer{k}": Case(TRAINER, (0x5E000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8, {**LONG, **ENEMY_CALM})
	   for k in range(6)},
	**{f"calm-trainer-max{k}": Case(TRAINER, (0x5E800000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                                {**LONG, **ENEMY_CALM, (1, 0x1C): bytes([12])}) for k in range(4)},
	# Beside Growl at the player's attack stage 0, where flag 0 takes 10 off Growl: -8 for Calm Mind keeps it ahead.
	**{f"calm-trainer-spd{k}": Case(TRAINER, (0x5E900000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                                {**LONG, (1, 0x0C): u16(45) + u16(CALM_MIND), (1, 0x2C): bytes([40, 20]),
	                                 (1, 0x1D): bytes([12]), (0, 0x19): bytes([0])}) for k in range(8)},
})

# Dragon Dance (349, effect 212: the user's attack and speed +1): as Calm Mind's cases, with attack at
# 0x19 and speed at 0x1B, the trainer's under flags 0x03.
DRAGON_DANCE = 349
ENEMY_DANCE = {(1, 0x0C): u16(33) + u16(DRAGON_DANCE), (1, 0x2C): bytes([30, 20])}
CASES.update({
	**{f"dance-{name}{k}": Case(WILD, (0x6E000000 + 0x2B3C4D5 * (5 * k + i)) & 0xFFFFFFFF, None, 8,
	                            {**LONG, **player_move(DRAGON_DANCE), **extra})
	   for i, (name, extra) in enumerate((("player", {}), ("atk-max", {(0, 0x19): bytes([12])}),
	                                      ("spe-max", {(0, 0x1B): bytes([12])}),
	                                      ("both-max", {(0, 0x19): bytes([12]), (0, 0x1B): bytes([12])})))
	   for k in range(3)},
	**{f"dance-trainer{k}": Case(TRAINER, (0x6E800000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                             {**LONG, **ENEMY_DANCE}, flags=0x03) for k in range(6)},
	**{f"dance-trainer-{name}{k}": Case(TRAINER, (0x6E900000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF,
	                                    None, 6,
	                                    {**LONG, **ENEMY_DANCE, (1, at): bytes([12])}, flags=0x03)
	   for i, (name, at) in enumerate((("atk-max", 0x19), ("spe-max", 0x1B))) for k in range(4)},
	**{f"dance-trainer-growl{k}": Case(TRAINER, (0x6EC00000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                                   {**LONG, (1, 0x0C): u16(45) + u16(DRAGON_DANCE),
	                                    (1, 0x2C): bytes([40, 20]),
	                                    (1, 0x1B): bytes([12]), (0, 0x19): bytes([0])}, flags=0x03)
	   for k in range(8)},
})

# Yawn's place at the turn's end: the player's Yawn at the wild Starly with Future Sight and Tackle, so that a
# landing and a sleep meet at one end.
CASES.update({f"yawn-future{k}": Case(WILD, (0x73C00000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 10,
                                      {**LONG, **player_move(YAWN, 20), (1, 0x0C): u16(248) + u16(33),
                                       (1, 0x2C): bytes([20, 35])})
              for k in range(12)})

# Steel Wing (211, effect 138) and Recycle (278, effect 184, with nothing to recover): the player's at the
# wild Starly's Tackle; the Starly's beside Tackle; the trainer's beside Tackle under flags 0x01, 0x03, 0x04
# and 0x07.
STEEL_WING, RECYCLE = 211, 278
CASES.update({
	**{f"{tag}-{name}{k}": Case(WILD, (base + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                            {**LONG, **extra})
	   for tag, move, base in (("steelwing", STEEL_WING, 0x76000000), ("recycle", RECYCLE, 0x77000000))
	   for i, (name, extra) in enumerate((
	       ("player", {**player_move(move, 25), (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])}),
	       ("wild", {(1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35])})))
	   for k in range(6)},
	**{f"{tag}-ai{flags}-{k}": Case(TRAINER,
	                                (base + 0x800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                                None, 5, {**LONG, (1, 0x0C): u16(33) + u16(move),
	                                          (1, 0x2C): bytes([30, 10])},
	                                flags=flags)
	   for tag, move, base in (("steelwing", STEEL_WING, 0x76000000), ("recycle", RECYCLE, 0x77000000))
	   for flags in (0x01, 0x03, 0x04, 0x07) for k in range(4)},
})

# Whirlpool (250, effect 261) and Leaf Storm (437, effect 204): the player's at the wild Starly's Tackle; the
# Starly's beside Tackle; the trainer's beside Tackle under flags 0x01, 0x03 and 0x07.
CASES.update({
	**{f"{tag}-{name}{k}": Case(WILD, (base + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                            {**LONG, **extra})
	   for tag, move, base in (("whirl", WHIRLPOOL, 0x7B000000), ("lstorm", LEAF_STORM, 0x7C000000))
	   for i, (name, extra) in enumerate((
	       ("player", {**player_move(move, 5), (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])}),
	       ("wild", {(1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([5, 35])})))
	   for k in range(6)},
	**{f"{tag}-ai{flags}-{k}": Case(TRAINER,
	                                (base + 0x800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                                None, 6, {**LONG, (1, 0x0C): u16(33) + u16(move),
	                                          (1, 0x2C): bytes([30, 5])},
	                                flags=flags)
	   for tag, move, base in (("whirl", WHIRLPOOL, 0x7B000000), ("lstorm", LEAF_STORM, 0x7C000000))
	   for flags in (0x01, 0x03, 0x07) for k in range(4)},
})

# SolarBeam (76, effect 151), Last Resort (387, effect 246) and Role Play (272, effect 178): the player's at
# the wild Starly's Tackle; the Starly's beside Tackle; the trainer's beside Tackle under flags 0x01, 0x03 and
# 0x07.
CASES.update({
	**{f"{tag}-{name}{k}": Case(WILD, (base + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                            {**LONG, **extra})
	   for tag, move, base in (("solar", SOLARBEAM, 0x7F000000), ("resort", LAST_RESORT, 0x80000000),
	                           ("roleplay", ROLE_PLAY, 0x81000000))
	   for i, (name, extra) in enumerate((
	       ("player", {**player_move(move, 10), (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])}),
	       ("wild", {(1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35])})))
	   for k in range(6)},
	**{f"{tag}-ai{flags}-{k}": Case(TRAINER,
	                                (base + 0x800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                                None, 6, {**LONG, (1, 0x0C): u16(33) + u16(move),
	                                          (1, 0x2C): bytes([30, 10])},
	                                flags=flags)
	   for tag, move, base in (("solar", SOLARBEAM, 0x7F000000), ("resort", LAST_RESORT, 0x80000000),
	                           ("roleplay", ROLE_PLAY, 0x81000000))
	   for flags in (0x01, 0x03, 0x07) for k in range(4)},
})

# Water Spout (323, effect 190): the player's every turn at a wild Pokemon, at 200, 120 or 3 of 200 HP.
WATER_SPOUT = 323
CASES.update({f"spout-{hp}-{k}": Case(WILD, (0x8F700000 + 0x4D5E6F7 * k + hp * 0x100) & 0xFFFFFFFF, None, 4,
                                      {**HUGE, (0, HP): u16(hp), (0, MAX_HP): u16(200),
                                       **player_move(WATER_SPOUT, 5)})
              for hp in (200, 120, 3) for k in range(3)})

# Aqua Ring (392) and Jump Kick (26) beside Tackle under flags 0x07: the trainer's Pokemon at 200, 70 or 50 of 200
# HP (flag 2's Aqua Ring line is 30%).
CASES.update({f"r221-{name}-{hp}-{k}": Case(
	TRAINER, (0x8FB00000 + 0x4D5E6F7 * k + move * 0x1000 + hp) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, HP): u16(hp), (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([20, 35]), **player_move(33)},
	flags=0x07)
	for name, move in (("aquaring", 392), ("jumpkick", 26)) for hp in (200, 70, 50) for k in range(3)})

# Unaware (109) and Simple (86), Route 201's Bidoof's abilities, with stages set before the battle (the Attack
# 0x19, Defence 0x1A, accuracy 0x1E and evasion 0x1F stage bytes): the wild Starly with Unaware Tackled by the
# player at +6 Attack, or at -6 accuracy, or by the player with Mold Breaker at +6; the Starly with Unaware
# Tackling the player at +6 Defence or +6 evasion; the player with Unaware at the Starly's +6 Defence; the player
# with Simple at +2 Attack or -2 accuracy, or at +2 Attack against Unaware; the Starly with Simple at -2 Defence.
UNAWARE, SIMPLE = 109, 86
ATK, DEF, ACC, EVA = 0x19, 0x1A, 0x1E, 0x1F
STAGE_CASES = (
	("unaware-atk", {(1, ABILITY): bytes([UNAWARE]), (0, ATK): bytes([12])}),
	("unaware-acc", {(1, ABILITY): bytes([UNAWARE]), (0, ACC): bytes([0])}),
	("unaware-mold", {(1, ABILITY): bytes([UNAWARE]), (0, ATK): bytes([12]), (0, ABILITY): bytes([MOLD_BREAKER])}),
	("unaware-def", {(1, ABILITY): bytes([UNAWARE]), (0, DEF): bytes([12])}),
	("unaware-eva", {(1, ABILITY): bytes([UNAWARE]), (0, EVA): bytes([12])}),
	("unaware-self", {(0, ABILITY): bytes([UNAWARE]), (1, DEF): bytes([12])}),
	("simple-atk", {(0, ABILITY): bytes([SIMPLE]), (0, ATK): bytes([8])}),
	("simple-acc", {(0, ABILITY): bytes([SIMPLE]), (0, ACC): bytes([4])}),
	("simple-unaware", {(0, ABILITY): bytes([SIMPLE]), (0, ATK): bytes([8]), (1, ABILITY): bytes([UNAWARE])}),
	("simple-def", {(1, ABILITY): bytes([SIMPLE]), (1, DEF): bytes([4])}),
)
CASES.update({
	f"{name}{k}": Case(WILD, (0x8F000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 5,
	                   {**HUGE, **player_move(33, 35), **extra})
	for i, (name, extra) in enumerate(STAGE_CASES) for k in range(4)
})

# Destiny Bond (194): the wild Starly knows it beside Tackle, against a strong player: at 30 HP and faster (its bond
# comes before the player's knock-out); at 80 HP and faster (a bond from an earlier turn ends as it acts again); at 80
# HP and slower (a bond made after the player's hit lasts into the next turn). The player's fall comes after the
# Starly's message and drain: 900 frames are run after the first faint. Then a trainer's Pokémon with the two moves
# under flags 0x01 and 0x03.
CASES.update({f"dbond-{name}{k}": Case(WILD, (0x99000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
                                       {**BONDING, (1, 0x06): u16(speed), (1, HP): u16(hp), (1, MAX_HP): u16(hp)},
                                       tail=900)
              for i, (name, speed, hp) in enumerate((("fast", 200, 30), ("longfast", 200, 80), ("longslow", 5, 80)))
              for k in range(8)})
CASES.update({f"recoil-low{flags}-{k}": Case(TRAINER, (0x9E900000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
                                            None, 3, {(0, HP): u16(200), (0, MAX_HP): u16(200),
                                                      (1, 0x0C): u16(TAKE_DOWN) + u16(33), (1, 0x2C): bytes([20, 35]),
                                                      (1, HP): u16(20), (1, MAX_HP): u16(100)}, flags=flags)
              for flags in (0x01, 0x03, 0x07) for k in range(6)})

# Swift (129, effect 17) beside Tackle under flag 2, at the player's evasion stage 6, 9 and 11 and with the trainer's
# Pokémon's accuracy at 1 (the 0x1E and 0x1F stage bytes).
SWIFT = 129
SWIFT_STAGES = {"even": {}, "near": {(0, 0x1F): bytes([9])}, "far": {(0, 0x1F): bytes([11])},
                "blind": {(1, 0x1E): bytes([1])}}
CASES.update({f"swift-{name}-{k}": Case(TRAINER, (0xA1000000 + 0x3C4D5E7 * k + i * 0x1000000) & 0xFFFFFFFF, None, 3,
                                        {(1, 0x0C): u16(SWIFT) + u16(33), (1, 0x2C): bytes([20, 35]), **stages},
                                        flags=0x07)
              for i, (name, stages) in enumerate(SWIFT_STAGES.items()) for k in range(8)})

# Hyper Beam (63, effect 80) beside Tackle under flag 2: the trainer's Pokémon at 80%, 50% and 30% of its HP, slower
# (speed 5), as fast (100) and faster (300) than the player (100).
HYPER_BEAM = 63
CASES.update({f"beam-{hp}-{speed}-{k}": Case(TRAINER, (0xA2000000 + 0x2B3C4D5 * k + hp * 0x10000 + speed) & 0xFFFFFFFF,
                                             None, 3, {(0, 0x06): u16(100), (1, 0x06): u16(speed),
                                                       (1, 0x0C): u16(HYPER_BEAM) + u16(33),
                                                       (1, 0x2C): bytes([5, 35]),
                                                       (1, HP): u16(hp * 2), (1, MAX_HP): u16(200)}, flags=0x07)
              for hp in (80, 50, 30) for speed in (5, 100, 300) for k in range(6)})

# Confuse Ray (109, effect 49) and Swagger (207, effect 118) beside Tackle under flags 0x07, at the player's HP 200,
# 120, 80 and 40 of 200; and Confuse Ray at a Slowpoke (79: Oblivious or Own Tempo) with either ability under flags
# 0x01 and 0x07, for flag 0's Own Tempo load.
CASES.update({f"{name}-{hp}-{k}": Case(TRAINER, (0xA3000000 + 0x1A2B3C5 * k + hp * 0x10000 + move) & 0xFFFFFFFF,
                                       None, 3, {(0, HP): u16(hp), (0, MAX_HP): u16(200),
                                                 (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35])},
                                       flags=0x07)
              for name, move in (("confuse", CONFUSE_RAY), ("swagger", SWAGGER))
              for hp in (200, 120, 80, 40) for k in range(5)})

# Close Combat (370, effect 229) and Pursuit (228, effect 128) beside Tackle under flags 0x07: Close Combat at the trainer's Pokémon's HP 200, 140 and 100 of 200, slower (5), as fast (100) and faster (300)
# than the player (100); Pursuit at the player as a Grass, Ghost (7) and Psychic (14) type.
CASES.update({f"combat-{hp}-{speed}-{k}": Case(TRAINER, (0xA6000000 + 0x1B2C3D5 * k + hp * 0x10000 + speed)
                                               & 0xFFFFFFFF, None, 3,
                                               {(0, 0x06): u16(100), (1, 0x06): u16(speed),
                                                (1, 0x0C): u16(CLOSE_COMBAT) + u16(33), (1, 0x2C): bytes([5, 35]),
                                                (1, HP): u16(hp), (1, MAX_HP): u16(200)}, flags=0x07)
              for hp in (200, 140, 100) for speed in (5, 100, 300) for k in range(4)})

# Toxic (92, effect 33) and Leech Seed (73, effect 84) beside Tackle under flags 0x07, at the trainer's Pokémon's HP
# and the player's 100% or 40%, and with Protect (182) as a third move.
TOXIC_MOVE, LEECH_SEED, PROTECT_MOVE = 92, 73, 182
CASES.update({f"drain-{name}-{mine}-{theirs}-{guard}-{k}": Case(
	TRAINER, (0xA8000000 + 0x1C2D3E5 * k + move * 0x10000 + mine * 0x100 + theirs + guard * 0x1000000) & 0xFFFFFFFF,
	None, 3, {(0, HP): u16(theirs * 2), (0, MAX_HP): u16(200), (1, HP): u16(mine * 2), (1, MAX_HP): u16(200),
	          (1, 0x0C): u16(move) + u16(33) + u16(PROTECT_MOVE if guard else 0),
	          (1, 0x2C): bytes([10, 35, 10 if guard else 0])}, flags=0x07)
	for name, move in (("toxic", TOXIC_MOVE), ("seed", LEECH_SEED)) for mine in (100, 40) for theirs in (100, 40)
	for guard in (0, 1) for k in range(3)})

# Flag 2's raises (battle-moves-2.md, Flag 2's raises): Meditate (96, Attack) and Growth (74, Special Attack) beside
# Tackle under flags 0x07, the trainer's Pokémon's stage 6 or 9 and its HP 100%, 60% or 30%.
RAISES = {"meditate": (96, 0x19), "growth": (74, 0x1C)}
CASES.update({f"raise-{name}-{stage}-{hp}-{k}": Case(
	TRAINER, (0xAB000000 + 0x1D2E3F5 * k + move * 0x10000 + stage * 0x100 + hp) & 0xFFFFFFFF, None, 3,
	{(1, HP): u16(hp * 2), (1, MAX_HP): u16(200), (1, at): bytes([stage]),
	 (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=0x07)
	for name, (move, at) in RAISES.items() for stage in (6, 9) for hp in (100, 60, 30) for k in range(4)})

# Flag 2's Defence raises, Agility and Reflect (battle-moves-2.md, Flag 2's raises), beside Tackle under flags 0x07:
# Harden (106) and Barrier (112) at the trainer's Pokémon's HP 100%, 80%, 50% or 30%, Reflect (115) at 100%, 70%
# or 40%, the player using Ember, Tackle or Growl; Agility (97) with the trainer's Pokémon slower, faster or as fast.
CASES.update({f"guard-{name}-{hp}-{u}-{k}": guard_case(move, hp, used, k, 0xAD000000)
              for name, move in (("harden", 106), ("barrier", 112)) for hp in (100, 80, 50, 30)
              for u, used in GUARD_USED.items() for k in range(2)})

# Calm Mind (347) the same way, under flag 2's Sp. Def raise (battle-moves-2.md, Flag 2's raises).
CASES.update({f"guard-calm-{hp}-{u}-{k}": guard_case(347, hp, used, k, 0xAC000000)
              for hp in (100, 80, 50, 30) for u, used in GUARD_USED.items() for k in range(2)})

# Amnesia (133) the same way, under flag 2's Sp. Def raise (battle-moves-2.md, Flag 2's raises).
CASES.update({f"guard-amnesia-{hp}-{u}-{k}": guard_case(133, hp, used, k, 0xAB000000)
              for hp in (100, 80, 50, 30) for u, used in GUARD_USED.items() for k in range(2)})
CASES.update({f"guard-reflect-{hp}-{u}-{k}": guard_case(115, hp, used, k, 0xAE000000)
              for hp in (100, 70, 40) for u, used in GUARD_USED.items() for k in range(3)})

# Beside Double-Edge (38), Heal Bell (215) and Safeguard (219), as trainer 235's Chimecho has it, plain and at Geodude.
CASES.update({f"psywave-four-{name}-{k}": Case(
	TRAINER, (0xA2000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(PSYWAVE) + u16(38) + u16(215) + u16(219),
	 (1, 0x2C): bytes([15, 15, 5, 25]), **edit}, flags=0x05)
	for i, (name, edit) in enumerate((
		("plain", {}),
		("pair", {(0, 0x00): u16(GEODUDE), (0, TYPES): bytes([ROCK, GROUND_TYPE]), (0, ABILITY): bytes([ROCK_HEAD])})))
	for k in range(5)})
AGILITY_ORDER = {"slower": (100, 50), "faster": (50, 100), "tie": (80, 80)}
CASES.update({f"guard-agility-{order}-{k}": Case(
	TRAINER, (0xAF000000 + 0x1D2E3F5 * k + i) & 0xFFFFFFFF, None, 3,
	{**LONG, (0, 0x06): u16(mine), (1, 0x06): u16(theirs), (1, 0x0C): u16(97) + u16(33),
	 (1, 0x2C): bytes([30, 35])}, flags=0x07)
	for i, (order, (mine, theirs)) in enumerate(AGILITY_ORDER.items()) for k in range(6)})

# Flag 2's Protect (battle-moves.md, Protect and Detect, The trainer's AI): Protect (182) beside Tackle under flags
# 0x07, four turns, so its chain grows; the player knowing Feint (364) or Recover (105) beside Tackle, or either side
# badly poisoned; the player using Feint, Recover (hurt) or Defense Curl (111), so the AI sees them.
PROTECT_SETUPS = {
	"plain": {},
	"feint": {(0, 0x0C): u16(33) + u16(364), (0, 0x2C): bytes([35, 10])},
	"recover": {(0, 0x0C): u16(33) + u16(105), (0, 0x2C): bytes([35, 10])},
	"toxic-player": {(0, 0x6C): bytes([0x80, 0x01])},
	"toxic-ai": {(1, 0x6C): bytes([0x80, 0x01])},
	"feint-used": {(0, 0x0C): u16(364) + u16(33), (0, 0x2C): bytes([10, 35])},
	"recover-used": {(0, 0x0C): u16(105) + u16(33), (0, 0x2C): bytes([10, 35]), (0, HP): u16(120)},
	"curl-used": {(0, 0x0C): u16(111) + u16(33), (0, 0x2C): bytes([40, 35])},
}
CASES.update({f"protect-{name}-{k}": Case(
	TRAINER, (0xB0000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(182) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07)
	for i, (name, extra) in enumerate(PROTECT_SETUPS.items()) for k in range(7)})

# Flag 2's Revenge (battle-moves.md, Revenge and Avalanche): Revenge (279) beside Tackle under flags 0x07, the
# player plain, asleep or confused.
CASES.update({f"revenge-{name}-{k}": Case(
	TRAINER, (0xB1000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(279) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07)
	for i, (name, extra) in enumerate(REVENGE_SETUPS.items()) for k in range(8)})

# Flag 2's Dig and Bounce (battle-moves.md, Dig) and Payback (battle-moves.md, Payback): Dig (91), Bounce (340) or
# Payback (371) beside Tackle under flags 0x07; the trainer's Pokémon slower, faster or as fast; Dig and Bounce also
# at a player using Protect, of a type that resists them, or badly poisoned; Payback also at 20% of its HP.
CHARGE_SETUPS = {**ORDER, "protect": {(0, 0x0C): u16(182) + u16(33), (0, 0x2C): bytes([10, 35])},
                 "toxic": {(0, 0x6C): bytes([0x80, 0x01]), **ORDER["slower"]}}
CASES.update({f"charge-{name}-{setup}-{k}": Case(
	TRAINER, (0xB2000000 + 0x1D2E3F5 * k + move * 0x100 + i) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07)
	for name, move, resist in (("dig", 91, 12), ("bounce", 340, 8))
	for i, (setup, extra) in enumerate({**CHARGE_SETUPS, "resisted": {(0, TYPES): bytes([resist, resist])}}.items())
	for k in range(4)})
CASES.update({f"payback-{order}-{hp}-{k}": Case(
	TRAINER, (0xB3000000 + 0x1D2E3F5 * k + i * 0x100 + hp) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, HP): u16(hp * 2), (1, 0x0C): u16(371) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07)
	for i, (order, extra) in enumerate(ORDER.items()) for hp in (100, 20) for k in range(4)})

# Flag 2's Disable (battle-moves.md, Disable): Disable (50) beside Tackle under flags 0x07, by the order, the player
# using Tackle or Growl (45).
CASES.update({f"disable-{order}-{last}-{k}": Case(
	TRAINER, (0xB4000000 + 0x1D2E3F5 * k + i * 0x100 + move) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(50) + u16(33), (1, 0x2C): bytes([10, 35]), (0, 0x0C): u16(move), (0, 0x2C): bytes([35]),
	 **extra}, flags=0x07)
	for i, (order, extra) in enumerate(ORDER.items()) for last, move in (("tackle", 33), ("growl", 45))
	for k in range(4)})

# Flag 2's Endeavor (battle-moves.md, Endeavor): Endeavor (283) beside Tackle under flags 0x07, by the order, the
# player at 100% or 60%, the trainer's Pokémon at 100%, 45% or 30%.
CASES.update({f"endeavor-{order}-{theirs}-{own}-{k}": Case(
	TRAINER, (0xB5000000 + 0x1D2E3F5 * k + i * 0x10000 + theirs * 0x100 + own) & 0xFFFFFFFF, None, 2,
	{**LONG, (0, HP): u16(theirs * 2), (1, HP): u16(own * 2), (1, 0x0C): u16(283) + u16(33),
	 (1, 0x2C): bytes([5, 35]), **extra}, flags=0x07)
	for i, (order, extra) in enumerate(ORDER.items()) for theirs in (100, 60) for own in (100, 45, 30)
	for k in range(2)})

# Pain Split (220; battle-moves.md, Pain Split): beside Tackle under flags 0x07, by the order, the player at 100% or
# 70%, the trainer's Pokémon at 100%, 50% or 35%; and the wild Starly's at 30% against the player's Tackle.
CASES.update({f"painsplit-{order}-{theirs}-{own}-{k}": Case(
	TRAINER, (0xCB000000 + 0x1D2E3F5 * k + i * 0x10000 + theirs * 0x100 + own) & 0xFFFFFFFF, None, 3,
	{**LONG, (0, HP): u16(theirs * 2), (1, HP): u16(own * 2), (1, 0x0C): u16(220) + u16(33),
	 (1, 0x2C): bytes([20, 35]), **extra}, flags=0x07)
	for i, (order, extra) in enumerate(ORDER.items()) for theirs in (100, 70) for own in (100, 50, 35)
	for k in range(2)})
CASES.update({f"painsplit-wild-{k}": Case(WILD, (0xCB800000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 5,
	{**LONG, (1, HP): u16(60), (1, 0x0C): u16(220) + u16(33), (1, 0x2C): bytes([20, 35]), **player_move(33)})
	for k in range(6)})

# Flag 0's block 0x450 and the flags past it (battle-moves.md: Frustration; Psywave; Flail and Reversal): Frustration
# (218) under flags 0x05, Psywave (149) under 0x01 and 0x05, and Flail (175) under 0x21, at the trainer's full HP and
# a quarter, each beside Tackle.
BLOCK_450 = (("frust", 218, 0x05), ("psy1", 149, 0x01), ("psy5", 149, 0x05), ("flail", 175, 0x21))
CASES.update({f"blk450-{name}-{hp}-{k}": Case(
	TRAINER, (0xB7800000 + 0x1D2E3F5 * k + move * 0x100 + hp) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, HP): u16(hp), (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=flags)
	for name, move, flags in BLOCK_450 for hp in (200, 50) for k in range(6)})

# The frust seeds under flag 0 alone (O232): whether the gap under 0x05 is flag 2's.
CASES.update({f"blk450-frust0-{hp}-{k}": Case(
	TRAINER, (0xB7800000 + 0x1D2E3F5 * k + 218 * 0x100 + hp) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, HP): u16(hp), (1, 0x0C): u16(218) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=0x01)
	for hp in (200, 50) for k in range(6)})

# Blizzard (59, effect 260; battle-moves.md, Thunder and Blizzard): the wild Starly's beside Tackle, the player
# using Hail (258) or Tackle; the trainer's under flags 0x07 the same; and the player's at the Starly, which uses
# Hail beside Tackle or Tackle alone. A knock-out by Blizzard is recorded 500 frames after it: its animation is long.
CASES.update({
	**{f"blizz-wild-{w}-{k}": Case(
		WILD, (0xBD000000 + 0x1D2E3F5 * k + used * 0x100) & 0xFFFFFFFF, None, 5,
		{**LONG, **player_move(used, 10), (1, 0x0C): u16(BLIZZARD) + u16(33), (1, 0x2C): bytes([5, 35])}, settle=500)
	   for w, used in (("hail", HAIL), ("none", 33)) for k in range(6)},
	**{f"blizz-trainer-{w}-{k}": Case(
		TRAINER, (0xBD800000 + 0x1D2E3F5 * k + used * 0x100) & 0xFFFFFFFF, None, 5,
		{**LONG, **player_move(used, 10), (1, 0x0C): u16(BLIZZARD) + u16(33), (1, 0x2C): bytes([5, 35])},
		flags=0x07)
	   for w, used in (("hail", HAIL), ("none", 33)) for k in range(6)},
	**{f"blizz-player-{w}-{k}": Case(
		WILD, (0xBE000000 + 0x1D2E3F5 * k + foe * 0x100) & 0xFFFFFFFF, None, 5,
		{**LONG, **player_move(BLIZZARD, 5), (1, 0x0C): u16(foe) + u16(33), (1, 0x2C): bytes([10, 35])}, settle=500)
	   for w, foe in (("hail", HAIL), ("none", 33)) for k in range(6)},
})

# Thunder (87, effect 152): the wild Starly's beside Tackle, the player using Rain Dance (240), Sunny Day (241) or
# Tackle; the trainer's under flags 0x07 in rain or none.
THUNDER, RAIN_DANCE, SUNNY_DAY = 87, 240, 241
CASES.update({
	**{f"thunder-wild-{w}-{k}": Case(
		WILD, (0xBE800000 + 0x1D2E3F5 * k + used * 0x100) & 0xFFFFFFFF, None, 5,
		{**LONG, **player_move(used, 10), (1, 0x0C): u16(THUNDER) + u16(33), (1, 0x2C): bytes([10, 35])})
	   for w, used in (("rain", RAIN_DANCE), ("sun", SUNNY_DAY), ("none", 33)) for k in range(6)},
	**{f"thunder-trainer-{w}-{k}": Case(
		TRAINER, (0xBF800000 + 0x1D2E3F5 * k + used * 0x100) & 0xFFFFFFFF, None, 5,
		{**LONG, **player_move(used, 10), (1, 0x0C): u16(THUNDER) + u16(33), (1, 0x2C): bytes([10, 35])},
		flags=0x07)
	   for w, used in (("rain", RAIN_DANCE), ("none", 33)) for k in range(4)},
})

# Torment (259, effect 165; battle-moves.md, Torment): the player's at the trainer's Tackle and Growl under flags
# 0x01 and 0x07, and at the wild Starly's Tackle and Growl. Each turn after the first a second Torment fails.
TORMENT = 259
CASES.update({
	**{f"torment-trainer-{flags:x}-{k}": Case(
		TRAINER, (0xC6000000 + 0x1D2E3F5 * k + flags * 0x100) & 0xFFFFFFFF, None, 5,
		{**LONG, **player_move(TORMENT, 15), (1, 0x0C): u16(33) + u16(45), (1, 0x2C): bytes([35, 40])}, flags=flags)
	   for flags in (0x01, 0x07) for k in range(6)},
	**{f"torment-wild-{k}": Case(
		WILD, (0xC6800000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 1,
		{**LONG, **player_move(TORMENT, 15), (1, 0x0C): u16(33), (1, 0x2C): bytes([35])})
	   for k in range(4)},
})

# Confusion beside a status (battle.md, Confusion): the player confused for 4 turns (the condition word +0x70) and
# poisoned, badly poisoned, burned, paralysed or asleep for 3 turns, using Tackle at the wild Starly's Tackle.
CONFUSED_STATUSES = {"poison": u16(0x08), "toxic": u16(0x0180), "burn": u16(0x10), "paralysis": u16(0x40),
                     "sleep": u16(0x03)}
CASES.update({f"confstat-{name}-{k}": Case(
	WILD, (0xC4000000 + 0x1D2E3F5 * k + i * 0x10000) & 0xFFFFFFFF, None, 5,
	{**LONG, (0, 0x6C): status, (0, 0x70): bytes([4])})
	for i, (name, status) in enumerate(CONFUSED_STATUSES.items()) for k in range(6)})

# Flag 2's Feint (battle-moves-2.md, Feint): Feint (364) beside Tackle under flags 0x07, at a player using Tackle or
# Protect, or with the trainer's Pokémon badly poisoned.
CASES.update({f"feint-{name}-{k}": Case(
	TRAINER, (0xB8000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(364) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07)
	for i, (name, extra) in enumerate(FEINT_SETUPS.items()) for k in range(6)})

# Heal Bell (215, effect 102): the wild Starly's beside Tackle, poisoned, badly poisoned, burned, paralysed or well,
# against the player's Tackle (battle-moves.md, Heal Bell).
CASES.update({f"healbell-{name}-{k}": Case(WILD, (0xC5000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(215) + u16(33), (1, 0x2C): bytes([5, 35]), (1, 0x6C): struct.pack("<I", status),
	 **player_move(33)})
	for i, (name, status) in enumerate((("poisoned", 0x08), ("toxic", 0x80), ("burned", BURNED), ("paralysed", 0x40),
	                                    ("well", 0))) for k in range(3)})

# Embargo (373, effect 232; battle-moves.md, Embargo): the trainer's beside Tackle under flags 0x01 and 0x07, and
# the player's at a trainer's Tackle, eight turns, so its five run out and it is used again.
CASES.update({f"embargo-{name}-{k}": Case(TRAINER, (0xC6000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 8,
	{**LONG, **extra}, flags=flags)
	for i, (name, flags, extra) in enumerate((
		("ai1", 0x01, {(1, 0x0C): u16(373) + u16(33), (1, 0x2C): bytes([15, 35]), **player_move(33)}),
		("ai2", 0x07, {(1, 0x0C): u16(373) + u16(33), (1, 0x2C): bytes([15, 35]), **player_move(33)}),
		("player", 0x01, {**player_move(373, 15)})))
	for k in range(4)})
CASES.update({f"chargebeam-{k}": Case(WILD, (0xC8000000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(451) + u16(33), (1, 0x2C): bytes([10, 35]), **player_move(33)}) for k in range(8)})

# Substitute (164, effect 79; battle-moves.md, Substitute): the wild Starly's beside Tackle, at full HP or at 40 of
# 200 (no more than the cost), or at 24 of 24 so its substitute of 6 breaks, against the player's Tackle; and the
# player's at the Starly's Tackle.
CASES.update({f"substitute-{name}-{k}": Case(WILD, (0xCA000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 6,
	{**LONG, **extra})
	for i, (name, extra) in enumerate((
		("foe", {(1, 0x0C): u16(164) + u16(33), (1, 0x2C): bytes([10, 35]), **player_move(33)}),
		("low", {(1, 0x0C): u16(164) + u16(33), (1, 0x2C): bytes([10, 35]), (1, HP): u16(40), **player_move(33)}),
		("player", {**player_move(164, 10), (1, 0x0C): u16(33) + u16(33)}),
		("break", {(1, 0x0C): u16(164) + u16(33), (1, 0x2C): bytes([10, 35]), (1, HP): u16(24), (1, MAX_HP): u16(24),
		           **player_move(33)})))
	for k in range(4)})

# Mist (battle-moves.md, Mist): the trainer's Mist (54) beside Tackle under flags 0x07 and 0x27, eight turns, the
# player using Tackle, Growl (45) or Bubble (145, a speed drop by chance at 10%); and the player's Mist at the
# Starly's Growl.
MIST_PLAYER = {"tackle": 33, "growl": 45, "bubble": 145}
CASES.update({f"mist-{name}-{flags:x}-{k}": Case(
	TRAINER, (0xBC000000 + 0x1D2E3F5 * k + i * 0x100 + flags) & 0xFFFFFFFF, None, 8,
	{**LONG, (1, 0x0C): u16(54) + u16(33), (1, 0x2C): bytes([30, 35]), (0, 0x0C): u16(move), (0, 0x2C): bytes([30])},
	flags=flags)
	for i, (name, move) in enumerate(MIST_PLAYER.items()) for flags in (0x07, 0x27) for k in range(3)})
CASES.update({f"mist-mine-{k}": Case(WILD, (0xBC800000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
                                     {**LONG, **player_move(54, 30), (1, 0x0C): u16(45), (1, 0x2C): bytes([30])})
              for k in range(4)})

# Rapid Spin (battle-moves.md, Rapid Spin): the player's Rapid Spin (229) every turn against the Starly using
# Tackle, Wrap (35) or Leech Seed (73, at a Normal player), six turns.
SPIN_FOES = {"tackle": (33, {}), "wrap": (35, {}), "seed": (73, {(0, TYPES): bytes([0, 0])})}
CASES.update({f"spin-{name}-{k}": Case(WILD, (0xBF000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
                                       {**LONG, **player_move(229, 40), (1, 0x0C): u16(move), (1, 0x2C): bytes([20]),
                                        **extra})
              for i, (name, (move, extra)) in enumerate(SPIN_FOES.items()) for k in range(4)})

# Self-Destruct under flags 1 and 2 (battle-moves.md, Self-Destruct): Explosion (153) beside Tackle under flags 0x07,
# by the order, the trainer's Pokémon at 100%, 60%, 40% or 20%, and the player's evasion at +0, +1 or +4.
CASES.update({f"blast-{order}-{own}-{ev}-{k}": Case(
	TRAINER, (0xB6000000 + 0x1D2E3F5 * k + i * 0x10000 + own * 0x100 + ev) & 0xFFFFFFFF, None, 2,
	{**LONG, (1, HP): u16(own * 2), (1, 0x0C): u16(153) + u16(33), (1, 0x2C): bytes([5, 35]),
	 (0, 0x18 + 7): bytes([ev]), **extra}, flags=0x07, compared=True)
	for i, (order, extra) in enumerate(ORDER.items()) for own in (100, 60, 40, 20) for ev in (6, 7, 10)
	for k in range(2)})

# Flag 2's Double Team (battle-moves.md, Double Team) and Mean Look (battle-moves.md, Mean Look): Double Team (104)
# or Mean Look (212) beside Tackle under flags 0x07, the trainer's Pokémon at 100%, 60% or 30% of its HP, its evasion
# at +3, the player badly poisoned, seeded, cursed or infatuated, the trainer's Pokémon rooted.
MARK_SETUPS = {
	"plain": {}, "hurt": {(1, HP): u16(120)}, "low": {(1, HP): u16(60)},
	"evasive": {(1, HP): u16(120), (1, 0x18 + 7): bytes([9])},
	"toxic": {(0, 0x6C): bytes([0x80, 0x01])}, "toxic-hurt": {(0, 0x6C): bytes([0x80, 0x01]), (1, HP): u16(80)},
	"seeded": {(0, 0x80): bytes([0x05])}, "cursed": {(0, 0x73): bytes([0x10])},
	"infatuated": {(0, 0x72): bytes([0x02])}, "rooted": {(1, 0x81): bytes([0x04]), (1, HP): u16(120)},
}
CASES.update({f"mark-{move}-{name}-{k}": Case(
	TRAINER, (0xB7000000 + 0x1D2E3F5 * k + i * 0x100 + move) & 0xFFFFFFFF, None, 2,
	{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([15, 35]), **extra}, flags=0x07)
	for move in (104, 212, 107) for i, (name, extra) in enumerate(MARK_SETUPS.items()) for k in range(4)})

# Scrappy (113) and Anger Point (83; battle.md, Abilities): the wild Starly holds one and uses Tackle against the
# player's Slash (163) with Focus Energy's mark (0x70 bit 0x00100000), so critical hits come often.
CASES.update({f"r210ab-{name}-{k}": Case(WILD, (0xCF800000 + 0x1D2E3F5 * k + ability) & 0xFFFFFFFF, None, 5,
	{**LONG, (1, ABILITY): bytes([ability]), (1, 0x0C): u16(33), (1, 0x2C): bytes([35]), **player_move(163),
	 (0, 0x70): struct.pack("<I", 0x00100000)})
	for name, ability in (("scrappy", 113), ("anger", 83)) for k in range(8)})

# Snore (173, effect 92; battle-moves.md, Snore): the wild Starly's, asleep for 3 or 5 turns, against the player's
# Tackle; and a trainer's beside Tackle under flags 0x01 and 0x07, asleep or awake.
CASES.update({f"snore-wild-{sleep}-{k}": Case(WILD, (0xD1000000 + 0x1D2E3F5 * k + sleep) & 0xFFFFFFFF, None, 5,
	{**LONG, (1, 0x6C): bytes([sleep]), (1, 0x0C): u16(173), (1, 0x2C): bytes([15]), **player_move(33)})
	for sleep in (3, 5) for k in range(5)})

# Sketch (166, effect 95; battle-moves.md, Sketch): the wild Starly's, beside Tackle or alone, against the player's
# Tackle or Growl; four turns.
CASES.update({f"sketch-{name}-{k}": Case(WILD, (0xD2000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): moves, (1, 0x2C): pp, **player_move(player)})
	for i, (name, moves, pp, player) in enumerate((("alone", u16(166), bytes([1]), 33),
	                                                ("tackle", u16(166) + u16(33), bytes([1, 35]), 33),
	                                                ("growl", u16(166) + u16(33), bytes([1, 35]), 45)))
	for k in range(5)})

# Flag 2's Bug Bite (450) at a plain player or a Fire one (it resists Bug), and Rollout (205) under flags 0x21 and
# 0x07, beside Tackle; and Bug Bite with the trainer's Pokémon sent in after a faint.
CASES.update({f"r208-{name}-{k}": Case(
	TRAINER, (0xD3000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([20, 35]), **extra}, flags=flags)
	for i, (name, move, flags, extra) in enumerate((
		("bite", 450, 0x07, {}), ("bite-fire", 450, 0x07, {(0, TYPES): bytes([10, 10])}),
		("rollout21", 205, 0x21, {}), ("rollout7", 205, 0x07, {})))
	for k in range(6)})

# Ingrain (275) and Double Hit (458) beside Tackle under flags 0x07, which have no flag 2 block.
CASES.update({f"r210-{name}-{k}": Case(
	TRAINER, (0xCF000000 + 0x1D2E3F5 * k + move) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=0x07)
	for name, move in (("ingrain", 275), ("doublehit", 458)) for k in range(8)})

# Cross Poison (440, effect 209; battle-moves-2.md, Cross Poison): the player's against the wild Starly using Tackle,
# four turns; and the trainer's beside Tackle under flags 0x07 at a player of type Grass, Normal or Rock.
CASES.update({f"cross-wild-{k}": Case(WILD, (0xB8000000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
	{**LONG, (0, 0x0C): u16(440), (0, 0x2C): bytes([20])}) for k in range(8)})

# Tri Attack (161, effect 36; battle-moves.md, Tri Attack): the player's against the wild Starly using Tackle, five
# turns; and the trainer's beside Tackle under flags 0x07.
CASES.update({f"tri-wild-{k}": Case(WILD, (0xB9000000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 5,
	{**LONG, (0, 0x0C): u16(161), (0, 0x2C): bytes([20])}) for k in range(16)})

# Cosmic Power (322, effect 206; battle-moves.md, Cosmic Power): the player's against the wild Starly using Tackle,
# with its defences at +0 or +6; and the trainer's beside Tackle under flag 0, its Defence and Sp. Def stages set.
CASES.update({f"cosmic-wild-{name}-{k}": Case(WILD, (0xBA000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (0, 0x0C): u16(322), (0, 0x2C): bytes([20]), (0, 0x18 + 2): bytes(stages)})
	for i, (name, stages) in enumerate((("plain", [6, 6, 6, 6]), ("top", [12, 6, 6, 12]))) for k in range(4)})

# Horn Drill (32, effect 38; battle-moves.md, Horn Drill): the wild Starly's against the player, the Starly's level
# above, equal to or below the player's; and the player's against the Starly using Tackle, and at a Ghost-type one;
# and the player's Tackle at the Starly at 1 HP. The one-hit KO's message comes before the experience, so each case
# is recorded 450 frames after a faint.
OHKO = {
	"wild-above": {(1, 0x0C): u16(32), (1, 0x2C): bytes([5]), (1, LEVEL): bytes([20])},
	"wild-equal": {(1, 0x0C): u16(32), (1, 0x2C): bytes([5])},
	"wild-below": {(1, 0x0C): u16(32), (1, 0x2C): bytes([5]), (1, LEVEL): bytes([3])},
	"player": {(0, 0x0C): u16(32), (0, 0x2C): bytes([5]), (0, LEVEL): bytes([30])},
	"tackle": {(0, 0x0C): u16(33), (0, 0x2C): bytes([5]), (0, LEVEL): bytes([30]), (1, HP): u16(1)},
	"ghost": {(0, 0x0C): u16(32), (0, 0x2C): bytes([5]), (0, LEVEL): bytes([30]), (1, TYPES): bytes([7, 7])},
}
CASES.update({f"ohko-{name}-{k}": Case(WILD, (0xBD000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, **extra}, settle=450) for i, (name, extra) in enumerate(OHKO.items()) for k in range(8)})

# Compound Eyes (14): the player holds it and uses Mega Kick (accuracy 75), at a neutral stage and with the Starly's
# evasion two stages up.
COMPOUND_EYES = 14
CASES.update({f"eyes-{name}{k}": Case(WILD, (0x9A000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 5,
                                      {**LONG, **player_move(MEGA_KICK, 5), (0, ABILITY): bytes([COMPOUND_EYES]),
                                       **edits})
              for i, (name, edits) in enumerate((("plain", {}), ("evasive", {(1, 0x18 + 7): bytes([8])})))
              for k in range(6)})

# Psywave (149, accuracy 80): the player's every turn at the Starly, at the player's level 30.
PSYWAVE = 149
CASES.update({f"psywave{k}": Case(WILD, (0x9B000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
                                  {**LONG, **player_move(PSYWAVE, 15), (0, LEVEL): bytes([30])})
              for k in range(8)})

# Lucky Chant (381, effect 240: no critical hits on the user's side for 5 turns): the player's every turn, and the
# trainer's Pokémon's beside Tackle; in the wild battle, where critical hits are drawn, the player's against the
# Starly's Tackle and Growl, and the Starly's beside Tackle against the player's Tackle.
LUCKY_CHANT = 381
CASES.update({
	**{f"chant-player{k}": Case(TRAINER, (0x5F100000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 10,
	                            {**LONG, **player_move(LUCKY_CHANT, 30)}) for k in range(6)},
	**{f"chant-trainer{k}": Case(TRAINER, (0x5F200000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 10,
	                             {**LONG, (1, 0x0C): u16(33) + u16(LUCKY_CHANT), (1, 0x2C): bytes([30, 30])})
	   for k in range(6)},
	**{f"chant-wild{k}": Case(WILD, (0x5F300000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 10,
	                          {**LONG, **player_move(LUCKY_CHANT, 30)}) for k in range(6)},
	**{f"chant-wild-foe{k}": Case(WILD, (0x5F400000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 10,
	                              {**LONG, **player_move(33), (1, 0x0C): u16(33) + u16(LUCKY_CHANT),
	                               (1, 0x2C): bytes([30, 30])}) for k in range(6)},
})

# Lock-On (199, effect 94: the user's next move at the target hits whatever the accuracy draw): the wild Starly's
# and the trainer's Pokémon's beside Tackle, with their accuracy stage at 0 so most of their other hits would miss.
LOCK_ON = 199
ENEMY_LOCK = {**LONG, (1, 0x0C): u16(33) + u16(LOCK_ON), (1, 0x2C): bytes([30, 30]), (1, 0x1E): bytes([0])}
CASES.update({
	**{f"lock-wild{k}": Case(WILD, (0x5F500000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 10, ENEMY_LOCK) for k in range(8)},
	**{f"lock-trainer{k}": Case(TRAINER, (0x5F600000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 10, ENEMY_LOCK)
	   for k in range(6)},
})

# SonicBoom (49, effect 130: 20 damage) for the player and for the trainer's Pokémon beside Tackle; Teleport (100,
# effect 153) for the trainer's Pokémon beside Tackle and for the player in the trainer battle.
SONIC_BOOM, TELEPORT = 49, 100
CASES.update({
	**{f"sonic-player{k}": Case(WILD, (0x5F700000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                            {**LONG, **player_move(SONIC_BOOM, 20)}) for k in range(4)},
	**{f"sonic-trainer{k}": Case(TRAINER, (0x5F800000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                             {**LONG, (1, 0x0C): u16(33) + u16(SONIC_BOOM), (1, 0x2C): bytes([30, 20])})
	   for k in range(6)},
	**{f"tele-trainer{k}": Case(TRAINER, (0x5F900000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                            {**LONG, (1, 0x0C): u16(33) + u16(TELEPORT), (1, 0x2C): bytes([30, 20])})
	   for k in range(6)},
	**{f"tele-player{k}": Case(TRAINER, (0x5FA00000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                           {**LONG, **player_move(TELEPORT, 20)}) for k in range(3)},
})

# Freeze (status 0x20; battle.md, Freeze): Ice Fang (423, effect 274: freeze and flinch chances of 10%) for the player
# and the trainer's Pokémon beside Tackle; the wild Starly frozen at the start against the player's Tackle or Ember
# (a Fire hit thaws it), and the player frozen against the Starly. Twister (239, effect 146: flinch chance 20%) for
# the player.
ICE_FANG, TWISTER = 423, 239
THUNDER_FANG, FIRE_FANG, POISON_FANG = 422, 424, 305
FROZEN = 0x20
CASES.update({
	# Thunder Fang (422, effect 275) and Fire Fang (424, effect 273): a paralysis or burn chance of 10%, then a
	# flinch chance, as Ice Fang, for the player against the wild Starly and for the trainer beside Tackle.
	**{f"{name}-player{k}": Case(WILD, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                             {**LONG, **player_move(move, 15)})
	   for name, move, base in (("tfang", THUNDER_FANG, 0x61100000), ("ffang", FIRE_FANG, 0x61300000))
	   for k in range(10)},
	**{f"{name}-trainer{k}": Case(TRAINER, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                              {**LONG, (1, 0x0C): u16(33) + u16(move), (1, 0x2C): bytes([30, 15])})
	   for name, move, base in (("tfang", THUNDER_FANG, 0x61200000), ("ffang", FIRE_FANG, 0x61400000))
	   for k in range(8)},
	# Struggle (165): the player's battler with no PP left against the wild Starly; the wild Starly with none
	# against the player's Tackle; and the trainer's with none, under flags 0x01. 200 HP each, so the quarter
	# of the user's maximum HP that Struggle costs fells it on the fourth use.
	**{f"struggle-{name}{k}": Case(state, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                               {**LONG, (who, 0x2C): bytes(4)}, flags=flags)
	   for name, state, who, flags, base in (("player", WILD, 0, 0, 0x61800000), ("wild", WILD, 1, 0, 0x61900000),
	                                         ("trainer", TRAINER, 1, 0x01, 0x61A00000))
	   for k in range(6)},
	# Brick Break (280, effect 186) against Reflect (115): the player's Reflect against the trainer's Brick Break
	# beside Tackle, forced or chosen under flags 0x01 and 0x07; at a Ghost player, which it cannot touch; at a
	# player with evasion +6, so it misses often; and the player's Brick Break against the trainer's forced
	# Reflect. Both sides at 200 HP, six turns (battle-moves-2.md, Brick Break).
	**{f"brick-{name}{k}": Case(TRAINER, (0x40000000 + 0x5D6E7F1 * k + i * 0x1000000) & 0xFFFFFFFF, forced, 6,
	                            {(1, 0x0C): u16(mine[1]), (1, 0x0E): u16(33), (1, 0x2C): bytes([15]),
	                             (1, 0x2D): bytes([35]), (1, HP): u16(200), (1, MAX_HP): u16(200),
	                             (0, 0x0C): u16(mine[0]), (0, 0x2C): bytes([20]), **extra},
	                            player_hp=(200, 200), flags=flags)
	   for i, (name, forced, flags, mine, extra) in enumerate((
	       ("forced", 0, 0, (115, 280), {}),
	       ("ai1-", None, 0x01, (115, 280), {}),
	       ("ai7-", None, 0x07, (115, 280), {}),
	       ("ghost", 0, 0, (115, 280), {(0, TYPES): bytes([7, 7])}),
	       ("evade", 0, 0, (115, 280), {(0, 0x1F): bytes([12])}),
	       ("mine", 0, 0, (280, 115), {})))
	   for k in range(4)},
	# The trainer's Brick Break beside Strength (70), which outscores it, under flags 0x07, against the player's
	# Reflect: flag 2's term for a screen up (battle-moves-2.md, Brick Break).
	**{f"brick-strength{k}": Case(TRAINER, (0x46000000 + 0x5D6E7F1 * k) & 0xFFFFFFFF, None, 6,
	                              {(1, 0x0C): u16(280) + u16(70), (1, 0x2C): bytes([15, 15]), (1, HP): u16(200),
	                               (1, MAX_HP): u16(200), (0, 0x0C): u16(115), (0, 0x2C): bytes([20])},
	                              player_hp=(200, 200), flags=0x07)
	   for k in range(6)},
	# Bounce (340, effect 263): the player's against the wild Starly's Tackle, and against its Gust (16) and
	# Twister (239), which reach a battler in the air; the Starly's beside Tackle; the trainer's beside Tackle
	# under flags 0x01 and 0x03 (battle-moves.md, Bounce).
	**{f"bounce-{name}{k}": Case(WILD, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                             {**LONG, **extra, (1, 0x2C): bytes([20, 20])})
	   for name, base, extra in (
	       ("tackle", 0x65A00000, {**player_move(340, 20), (1, 0x0C): u16(33) + u16(33)}),
	       ("gust", 0x65B00000, {**player_move(340, 20), (1, 0x0C): u16(16) + u16(239)}),
	       ("wild", 0x65C00000, {(1, 0x0C): u16(340) + u16(33)}))
	   for k in range(6)},
	**{f"bounce-{name}{k}": Case(TRAINER, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                             {**LONG, (1, 0x0C): u16(340) + u16(33), (1, 0x2C): bytes([20, 30])}, flags=flags)
	   for name, flags, base in (("ai1-", 0x01, 0x65D00000), ("ai3-", 0x03, 0x65E00000)) for k in range(6)},
	# Moves at a type they cannot touch, in a wild battle: the Starly's Earthquake (89) and Mud-Slap (189) at a
	# Flying player and at a player with Levitate (26), its Lick (122) at a Normal player, its Thunder Shock (84)
	# at a Ground player, and the player's Tackle at a Ghost Starly (battle.md, A type it cannot touch).
	**{f"immune-{name}{k}": Case(WILD, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                             {**LONG, **extra, (1, 0x2C): bytes([20, 20])})
	   for name, base, extra in (
	       ("quake", 0x64A00000, {(0, TYPES): bytes([2, 2]), (1, 0x0C): u16(89) + u16(189)}),
	       ("levitate", 0x64B00000, {(0, ABILITY): bytes([26]), (1, 0x0C): u16(89) + u16(189)}),
	       ("lick", 0x64C00000, {(0, TYPES): bytes([0, 0]), (1, 0x0C): u16(122) + u16(122)}),
	       ("shock", 0x64D00000, {(0, TYPES): bytes([4, 4]), (1, 0x0C): u16(84) + u16(84)}),
	       ("tackle", 0x64E00000, {(1, TYPES): bytes([7, 7]), (1, 0x0C): u16(33) + u16(45)}))
	   for k in range(6)},
	# Multi-strike moves and Selfdestruct at a type they cannot touch: the player's Double Kick (24) and Fury
	# Attack (31) at a Ghost Starly beside Tackle and Growl; the Starly's Selfdestruct (120) beside Tackle at a
	# Ghost player (battle.md, A type it cannot touch).
	**{f"immune2-{name}{k}": Case(WILD, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6, {**LONG, **extra})
	   for name, base, extra in (
	       ("dkick", 0x66A00000, {**player_move(24, 20), (1, TYPES): bytes([7, 7]), (1, 0x0C): u16(33) + u16(45),
	                              (1, 0x2C): bytes([20, 20])}),
	       ("fury", 0x66B00000, {**player_move(31, 20), (1, TYPES): bytes([7, 7]), (1, 0x0C): u16(33) + u16(45),
	                             (1, 0x2C): bytes([20, 20])}),
	       ("boom", 0x66C00000, {(0, TYPES): bytes([7, 7]), (1, 0x0C): u16(120) + u16(33),
	                             (1, 0x2C): bytes([5, 20])}))
	   for k in range(6)},
	# A confused battler knocking itself out: the wild Starly confused for four turns at 3 HP, against the
	# player's Growl, which does no damage (battle.md, Confusion).
	**{f"confko-wild{k}": Case(WILD, (0x67A00000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 4,
	                           {**player_move(45, 40), (1, 0x70): bytes([4, 0, 0, 0]), (1, HP): u16(3)})
	   for k in range(10)},
	# The trainer's first Pokémon the same, with a copy of it behind, sent in after it faints: the player's
	# Turtwig rises a level first.
	**{f"confko-trainer{k}": Case(TRAINER, (0x67B00000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 4,
	                              {**player_move(45, 40), (1, 0x70): bytes([4, 0, 0, 0]), (1, HP): u16(3)},
	                              switch="enemy") for k in range(10)},
	# Ingrain (275, effect 181): the player's, used again each turn, below its maximum HP against the Starly's
	# Tackle and Growl; the wild Starly's beside Tackle; the trainer's beside Tackle under flags 0x01 and
	# 0x03.
	**{f"ingrain-{name}{k}": Case(WILD, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                              {**LONG, **extra, (1, 0x2C): bytes([20, 20])})
	   for name, base, extra in (
	       ("player", 0x68A00000, {**player_move(275, 20), (0, HP): u16(100), (1, 0x0C): u16(33) + u16(45)}),
	       ("wild", 0x68B00000, {(1, HP): u16(100), (1, 0x0C): u16(275) + u16(33)}))
	   for k in range(6)},
	**{f"ingrain-{name}{k}": Case(TRAINER, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                              {**LONG, (1, HP): u16(100), (1, 0x0C): u16(275) + u16(33),
	                               (1, 0x2C): bytes([20, 30])}, flags=flags)
	   for name, flags, base in (("ai1-", 0x01, 0x68D00000), ("ai3-", 0x03, 0x68E00000)) for k in range(6)},
	# The trainer's next Pokémon after the player's Turtwig rose a level on the first faint (battle.md, The
	# trainer's next Pokémon): Rattata with Tackle, then Squirtle with Swift (129), and a first at 1 HP whose
	# level, Attack and Special Attack make the damage estimates pick one against the Turtwig's old Defence and
	# Special Defence (11) and the other against its new (13 at level 6, 14 at 7); the first has only Scratch,
	# so no stage changes.
	**{f"pick-level-{name}{k}": Case(TRAINER, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 4,
	                                 {(1, HP): u16(1), (1, LEVEL): bytes([level]), (1, 0x02): u16(attack),
	                                  (1, 0x08): u16(special), (1, 0x0C): u16(10) + u16(0)},
	                                 switch="enemy", reserves=((19, (33,)), (7, (129,))))
	   for name, base, level, attack, special in (("a", 0x6AA00000, 5, 14, 10), ("b", 0x6AB00000, 5, 16, 11),
	                                              ("c", 0x6AC00000, 8, 16, 11), ("d", 0x6AD00000, 8, 19, 12))
	   for k in range(4)},
	# U-turn (369, effect 228): the player's and the wild Starly's, with no one to switch to, and the
	# trainer's with one reserve and with two (Rattata with Tackle, then a copy with U-turn), under flags
	# 0x01 and 0x03, against the player's Growl: the trainer's Pokémon keep the HP of their party entries,
	# and none faints.
	**{f"uturn-{name}{k}": Case(WILD, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                            {**LONG, **extra, (1, 0x2C): bytes([20, 20])})
	   for name, base, extra in (("player", 0x6BA00000,
	                              {**player_move(369, 20), (1, 0x0C): u16(33) + u16(45)}),
	                             ("wild", 0x6BB00000, {(1, 0x0C): u16(369) + u16(33)}))
	   for k in range(6)},
	**{f"uturn-{name}{k}": Case(TRAINER, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                            {**player_move(45, 40), **{(0, f): u16(200) for f in (HP, MAX_HP)},
	                             (1, 0x0C): u16(369) + u16(33), (1, 0x2C): bytes([20, 30])},
	                            flags=flags, switch="enemy", reserves=reserves)
	   for name, flags, base, reserves in (("one1-", 0x01, 0x6BC00000, ((19, (33,)),)),
	                                       ("one3-", 0x03, 0x6BD00000, ((19, (33,)),)),
	                                       ("two1-", 0x01, 0x6BE00000, ((19, (33,)), (390, (369, 33)))),
	                                       ("two3-", 0x03, 0x6BF00000, ((19, (33,)), (390, (369, 33)))))
	   for k in range(4)},
	# Rest (156, effect 37): the player's at 100 of 200 HP, then used again while asleep and awake, against
	# the Starly's Tackle and Growl; the same poisoned (0x08); at full HP; the wild Starly's below its maximum
	# beside Tackle; the trainer's beside Tackle under flags 0x01 and 0x03.
	**{f"rest-{name}{k}": Case(WILD, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                           {**LONG, **extra, (1, 0x2C): bytes([20, 20])})
	   for name, base, extra in (
	       ("player", 0x6CA00000, {**player_move(156, 10), (0, HP): u16(100), (1, 0x0C): u16(33) + u16(45)}),
	       ("poison", 0x6CB00000, {**player_move(156, 10), (0, HP): u16(100), (0, 0x6C): bytes([8, 0, 0, 0]),
	                               (1, 0x0C): u16(33) + u16(45)}),
	       ("full", 0x6CC00000, {**player_move(156, 10), (1, 0x0C): u16(33) + u16(45)}),
	       ("wild", 0x6CD00000, {(1, HP): u16(100), (1, 0x0C): u16(156) + u16(33)}))
	   for k in range(6)},
	**{f"rest-{name}{k}": Case(TRAINER, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                           {**LONG, (1, HP): u16(100), (1, 0x0C): u16(156) + u16(33),
	                            (1, 0x2C): bytes([10, 30])}, flags=flags)
	   for name, flags, base in (("ai1-", 0x01, 0x6CE00000), ("ai3-", 0x03, 0x6CF00000)) for k in range(6)},
	# The player's U-turn with its second member, a Chimchar with Tackle, picked on the party screen as after
	# Baton Pass, against the trainer's lead at 200 HP with Tackle and Leer, under flags 0 and 0x03.
	**{f"uturn-mine{flags}-{k}": Case(TRAINER, (0x6DA00000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                                  None, 5,
	                                  {(0, 0x0C): u16(369), (0, 0x2C): bytes([20]), (1, HP): u16(200),
	                                   (1, MAX_HP): u16(200)},
	                                  switch="baton", player_hp=(200, 200), mine=((390, (33,)),), flags=flags)
	   for flags in (0, 3) for k in range(6)},
	# Roost (355, effect 214): the player's, at 100 of 200 HP, Flying alone or Fire and Flying, against the wild
	# Starly's Earthquake (89), which a Flying type takes nothing from, and Lick (122), a Ghost move a Normal type
	# takes nothing from; the player moves first. The trainer's Roost at 100 of 200 HP beside Tackle, under flags
	# 0x01 and 0x03 (battle-moves.md, Roost).
	**{f"roost-{name}{k}": Case(WILD, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                            {**LONG, **player_move(355, 20), (0, TYPES): types, (0, HP): u16(100),
	                             (1, 0x0C): u16(89) + u16(122), (1, 0x2C): bytes([20, 20])})
	   for name, types, base in (("fly", bytes([2, 2]), 0x62A00000), ("flyfire", bytes([10, 2]), 0x62B00000))
	   for k in range(6)},
	**{f"roost-{name}{k}": Case(TRAINER, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                            {**LONG, (1, HP): u16(100), (1, 0x0C): u16(355) + u16(33),
	                             (1, 0x2C): bytes([20, 30])},
	                            flags=flags)
	   for name, flags, base in (("ai1-", 0x01, 0x62C00000), ("ai3-", 0x03, 0x62D00000)) for k in range(6)},
	# Assurance (372, effect 231): the player's against the wild Starly's Take Down (36), whose recoil costs the
	# Starly HP before a slower player's Assurance, and Tackle; slower and faster; and the trainer's beside
	# Tackle under flags 0x01 and 0x03 (battle-moves.md, Assurance).
	**{f"assure-{name}{k}": Case(WILD, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                             {**LONG, **speed, **player_move(372, 20), (1, 0x0C): u16(36) + u16(33),
	                              (1, 0x2C): bytes([20, 20])})
	   for name, speed, base in (("slow", SLOW, 0x63A00000), ("fast", {}, 0x63B00000)) for k in range(6)},
	**{f"assure-{name}{k}": Case(TRAINER, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                             {**LONG, (1, 0x0C): u16(372) + u16(33), (1, 0x2C): bytes([20, 30])}, flags=flags)
	   for name, flags, base in (("ai1-", 0x01, 0x63C00000), ("ai3-", 0x03, 0x63D00000)) for k in range(6)},
	# A trainer's slot with no PP beside one with: its first slot at 0 PP, its second with 30, under flags
	# 0x01 and 0x07 (battle-moves.md, Struggle).
	**{f"barred-{name}{k}": Case(TRAINER, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
	                             {**LONG, (1, 0x2C): bytes([0, 30])}, flags=flags)
	   for name, flags, base in (("ai1-", 0x01, 0x61B00000), ("ai7-", 0x07, 0x61C00000)) for k in range(6)},
	# The combined accuracy stage held at the table's floor: the player's Tackle at accuracy -6 against the
	# wild Starly at evasion +6, a combined -6 (battle.md, Accuracy and evasion).
	**{f"accfloor{k}": Case(WILD, (0x61700000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                        {**LONG, (0, 0x1E): bytes([0]), (1, 0x1F): bytes([12])}) for k in range(8)},
	# Poison Fang (305, effect 202): a bad poison chance of 30%, for the player against the wild Starly and
	# for the trainer beside Tackle, both sides at 999 HP, so the poison's growing hurt fells few.
	**{f"pfang-player{k}": Case(WILD, (0x61500000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                            {**HUGE, **player_move(POISON_FANG, 15)}, player_hp=(999, 999))
	   for k in range(8)},
	**{f"pfang-trainer{k}": Case(TRAINER, (0x61600000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                             {**HUGE, (1, 0x0C): u16(33) + u16(POISON_FANG), (1, 0x2C): bytes([30, 15])},
	                             player_hp=(999, 999))
	   for k in range(8)},
	**{f"fang-player{k}": Case(WILD, (0x60100000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                           {**LONG, **player_move(ICE_FANG, 15)}) for k in range(8)},
	**{f"fang-trainer{k}": Case(TRAINER, (0x60200000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                            {**LONG, (1, 0x0C): u16(33) + u16(ICE_FANG), (1, 0x2C): bytes([30, 15])})
	   for k in range(6)},
	**{f"frozen-foe{k}": Case(WILD, (0x60300000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                          {**LONG, (1, 0x6C): FROZEN.to_bytes(4, "little")}) for k in range(6)},
	**{f"frozen-ember{k}": Case(WILD, (0x60400000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 4,
	                            {**LONG, **player_move(52, 25), (1, 0x6C): FROZEN.to_bytes(4, "little")})
	   for k in range(4)},
	**{f"frozen-player{k}": Case(WILD, (0x60500000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                             {**LONG, (0, 0x6C): FROZEN.to_bytes(4, "little")}) for k in range(6)},
	**{f"twister-player{k}": Case(WILD, (0x60600000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                              {**LONG, **player_move(TWISTER, 20)}) for k in range(6)},
})

# Thunder Shock (84, effect 6, a 10% chance to paralyse; battle.md, Paralysis): the player's in slot 0 on a faster
# Starly, so a paralysed Starly's quartered speed puts it last; the faster Starly's beside Tackle; the trainer's beside
# Tackle.
SHOCK = 84
ENEMY_SHOCK = {(1, 0x0C): u16(33) + u16(SHOCK), (1, 0x2C): bytes([30, 30])}
CASES.update({
	**{f"para-player{k}": Case(WILD, (0x62000000 + 0x1A2B3C5 * k) & 0xFFFFFFFF, None, 10,
	                           {**LONG, **player_move(SHOCK), (1, SPEED): u16(20)}) for k in range(6)},
	**{f"para-enemy{k}": Case(WILD, (0x63000000 + 0x2B3C4D7 * k) & 0xFFFFFFFF, None, 10,
	                          {**LONG, **ENEMY_SHOCK, (0, SPEED): u16(20)}) for k in range(6)},
	**{f"para-trainer{k}": Case(TRAINER, (0x64000000 + 0x3C4D5E9 * k) & 0xFFFFFFFF, None, 10,
	                            {**LONG, **ENEMY_SHOCK}) for k in range(6)},
})

# Supersonic (48, confuses) and Confusion (93, a 10% chance to confuse) for the player against the wild Starly's
# Tackle; Supersonic for the Starly beside Tackle, so the player's battler hurts itself.
SUPERSONIC, CONFUSION = 48, 93
CASES.update({
	**{f"conf-player{k}": Case(WILD, (0x65000000 + 0x2A3B4C7 * k) & 0xFFFFFFFF, None, 10,
	                           {**LONG, **player_move(SUPERSONIC), (1, 0x0C): u16(33) + u16(33)}) for k in range(6)},
	**{f"conf-chance{k}": Case(WILD, (0x66000000 + 0x3B4C5D9 * k) & 0xFFFFFFFF, None, 10,
	                           {**LONG, **player_move(CONFUSION), (1, 0x0C): u16(33) + u16(33)}) for k in range(6)},
	**{f"conf-enemy{k}": Case(WILD, (0x67000000 + 0x4C5D6EB * k) & 0xFFFFFFFF, None, 10,
	                          {**LONG, (1, 0x0C): u16(33) + u16(SUPERSONIC), (1, 0x2C): bytes([30, 30])}) for k in range(6)},
	**{f"conf-trainer{k}": Case(TRAINER, (0x68000000 + 0x5D6E7FD * k) & 0xFFFFFFFF, None, 10,
	                            {**LONG, (1, 0x0C): u16(33) + u16(SUPERSONIC), (1, 0x2C): bytes([30, 30])})
	   for k in range(6)},
})

# Absorb (71, effect 3: the user regains half the damage) from a hurt player against a Starly of special defence 5,
# with Overgrow's boost at 60 of 200 HP; against a Starly of 1 HP with the boost too, so the heal shows whether it is
# half the damage or half the HP lost; and the Starly's Absorb beside Tackle. The trainer's Absorb beside Tackle,
# scored by its flags.
ABSORB = 71
SOFT = {(1, 0x0A): u16(5)}
CASES.update({
	**{f"drain-player{k}": Case(WILD, (0x69000000 + 0x2B3C4D9 * k) & 0xFFFFFFFF, None, 8,
	                            {**LONG, **player_move(ABSORB), **SOFT, (0, HP): u16(60)}) for k in range(6)},
	**{f"drain-ko{k}": Case(WILD, (0x6A000000 + 0x3C4D5EB * k) & 0xFFFFFFFF, None, 2,
	                        {**player_move(ABSORB), **SOFT, (0, HP): u16(7), (1, HP): u16(1)}) for k in range(6)},
	**{f"drain-enemy{k}": Case(WILD, (0x6B000000 + 0x4D5E6FD * k) & 0xFFFFFFFF, None, 8,
	                           {**LONG, (1, 0x0C): u16(33) + u16(ABSORB), (1, 0x2C): bytes([30, 30]), (1, HP): u16(90),
	                            (0, 0x0A): u16(4)}) for k in range(6)},
	**{f"drain-trainer{k}": Case(TRAINER, (0x6C000000 + 0x5E6F70F * k) & 0xFFFFFFFF, None, 8,
	                             {**LONG, (1, 0x0C): u16(33) + u16(ABSORB), (1, 0x2C): bytes([30, 30]), (1, HP): u16(90),
	                              (0, 0x0A): u16(4)}) for k in range(6)},
})

# Hypnosis (95, effect 1: sleep) and Thunder Wave (86, effect 67: paralysis) for the player against the wild Starly
# with Tackle in both slots, for the Starly beside Tackle, and for the trainer's Pokémon beside Tackle.
HYPNOSIS, WAVE = 95, 86


def status_cases(name: str, move: int, base: int) -> dict:
	enemy = {(1, 0x0C): u16(33) + u16(move), (1, 0x2C): bytes([30, 30])}
	return {
		**{f"{name}-player{k}": Case(WILD, (base + 0x2A3B4C1 * k) & 0xFFFFFFFF, None, 10,
		                             {**LONG, **player_move(move), (1, 0x0C): u16(33) + u16(33)}) for k in range(6)},
		**{f"{name}-enemy{k}": Case(WILD, (base + 0x1000000 + 0x3B4C5D3 * k) & 0xFFFFFFFF, None, 10, {**LONG, **enemy})
		   for k in range(6)},
		**{f"{name}-trainer{k}": Case(TRAINER, (base + 0x2000000 + 0x4C5D6E5 * k) & 0xFFFFFFFF, None, 10,
		                              {**LONG, **enemy}) for k in range(6)},
	}


CASES.update({**status_cases("sleep", HYPNOSIS, 0x6D000000), **status_cases("wave", WAVE, 0x70000000)})

# Bite (44, effect 31: a 30% chance to flinch) for the player against the slower wild Starly with Tackle in both slots,
# for a faster Starly beside Tackle, and for the trainer's faster Pokémon beside Tackle.
BITE = 44
FAST_FOE = {(1, SPEED): u16(30), (1, 0x0C): u16(33) + u16(BITE), (1, 0x2C): bytes([30, 30])}
CASES.update({
	**{f"flinch-player{k}": Case(WILD, (0x73000000 + 0x2A3B4C1 * k) & 0xFFFFFFFF, None, 10,
	                             {**LONG, **player_move(BITE), (1, 0x0C): u16(33) + u16(33)}) for k in range(6)},
	**{f"flinch-enemy{k}": Case(WILD, (0x74000000 + 0x3B4C5D3 * k) & 0xFFFFFFFF, None, 10, {**LONG, **FAST_FOE})
	   for k in range(6)},
	**{f"flinch-trainer{k}": Case(TRAINER, (0x75000000 + 0x4C5D6E5 * k) & 0xFFFFFFFF, None, 10, {**LONG, **FAST_FOE})
	   for k in range(6)},
})

# Fury Attack (31, effect 29: 2-5 strikes) for the player against the wild Starly with Tackle in both slots, for the
# Starly beside Tackle, and against a Starly of 10 HP, so a strike before the last can knock it out.
FURY = 31
CASES.update({
	**{f"multi-player{k}": Case(WILD, (0x79000000 + 0x2A3B4C1 * k) & 0xFFFFFFFF, None, 8,
	                            {**LONG, **player_move(FURY), (1, 0x0C): u16(33) + u16(33)}) for k in range(6)},
	**{f"multi-enemy{k}": Case(WILD, (0x7A800000 + 0x3B4C5D3 * k) & 0xFFFFFFFF, None, 8,
	                           {**LONG, (1, 0x0C): u16(33) + u16(FURY), (1, 0x2C): bytes([30, 30])}) for k in range(6)},
	**{f"multi-ko{k}": Case(WILD, (0x7B800000 + 0x4C5D6E5 * k) & 0xFFFFFFFF, None, 3,
	                        {**player_move(FURY), (1, HP): u16(10)}) for k in range(6)},
})

# Take Down (36, effect 48: the user loses a quarter of the damage) for the player against the wild Starly with Tackle
# in both slots, for the Starly beside Tackle, and against a Starly of 6 HP, so the recoil shows whether it is a quarter
# of the damage or of the HP lost.
TAKE_DOWN = 36
CASES.update({
	**{f"recoil-player{k}": Case(WILD, (0x7C800000 + 0x2A3B4C1 * k) & 0xFFFFFFFF, None, 8,
	                             {**LONG, **player_move(TAKE_DOWN), (1, 0x0C): u16(33) + u16(33)}) for k in range(6)},
	**{f"recoil-enemy{k}": Case(WILD, (0x7D800000 + 0x3B4C5D3 * k) & 0xFFFFFFFF, None, 8,
	                            {**LONG, (1, 0x0C): u16(33) + u16(TAKE_DOWN), (1, 0x2C): bytes([30, 30])})
	   for k in range(6)},
	**{f"recoil-ko{k}": Case(WILD, (0x7E800000 + 0x4C5D6E5 * k) & 0xFFFFFFFF, None, 3,
	                         {**player_move(TAKE_DOWN), (1, HP): u16(6)}) for k in range(6)},
})

# Brave Bird (413, effect 198: a third of the HP lost back), Close Combat (370, effect 229: the user's defence and
# special defence down) and Double Hit (458, effect 44: two strikes) for the player, for the trainer's Pokémon beside
# Tackle (trainer 237's moves), and against a Starly of 6 HP, so the recoil is of the HP lost, the drops come on a
# knock-out, and a knock-out at the first strike ends Double Hit.
BRAVE_BIRD, CLOSE_COMBAT, DOUBLE_HIT = 413, 370, 458
STRONG_MOVES = (("bbird", BRAVE_BIRD, 0x60700000), ("ccombat", CLOSE_COMBAT, 0x60800000), ("dhit", DOUBLE_HIT, 0x60900000))
CASES.update({
	**{f"{name}-player{k}": Case(WILD, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6, {**LONG, **player_move(move, 15)})
	   for name, move, base in STRONG_MOVES for k in range(6)},
	**{f"{name}-trainer{k}": Case(TRAINER, (base + 0x3000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                              {**LONG, (1, 0x0C): u16(33) + u16(move), (1, 0x2C): bytes([30, 15])})
	   for name, move, base in STRONG_MOVES for k in range(6)},
	**{f"{name}-ko{k}": Case(WILD, (base + 0x6000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 3,
	                         {**player_move(move, 15), (1, HP): u16(6)})
	   for name, move, base in STRONG_MOVES for k in range(6)},
})

# Foresight (193, effect 113), Haze (114, effect 25), Mean Look (212, effect 106), Jump Kick (26, effect 45: the user
# crashes on a miss) and Pursuit (228, effect 128: double power at a battler switching out). For the player against
# the wild Starly (with Growl and Sand Attack for Haze, so there are stages to reset; with Double Team and Sand Attack
# for Jump Kick, so it misses); for the trainer's Pokémon beside Tackle; the Starly's Foresight beside Tackle against a
# Ghost-type player; Jump Kick at a Ghost-type Starly; a run from the Starly's Mean Look; and the Starly's Pursuit at
# the player's switch on the first turn. Jump Kick's player cases stop before the eighth turn, where Sand Attack takes
# the accuracy stage below its floor; at the Ghost the player has 400 HP, so no crash knocks it out.
FORESIGHT, HAZE, MEAN_LOOK, JUMP_KICK, PURSUIT = 193, 114, 212, 26, 228
GROWL_MOVE, DOUBLE_TEAM, SAND_ATTACK = 45, 104, 28
HELD_MOVES = (("foresight", FORESIGHT, 0x21000000, u16(33) + u16(33)),
              ("haze", HAZE, 0x22000000, u16(GROWL_MOVE) + u16(SAND_ATTACK)),
              ("meanlook", MEAN_LOOK, 0x23000000, u16(33) + u16(33)),
              ("jumpkick", JUMP_KICK, 0x24000000, u16(DOUBLE_TEAM) + u16(SAND_ATTACK)),
              ("pursuit", PURSUIT, 0x25000000, u16(33) + u16(33)))
CASES.update({
	**{f"{name}-player{k}": Case(WILD, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 7 if move == JUMP_KICK else 8,
	                             {**LONG, **player_move(move, 20), (1, 0x0C): foe, (1, 0x2C): bytes([30, 30])})
	   for name, move, base, foe in HELD_MOVES for k in range(6)},
	**{f"{name}-trainer{k}": Case(TRAINER, (base + 0x800000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                              {**LONG, (1, 0x0C): u16(33) + u16(move), (1, 0x2C): bytes([30, 20])})
	   for name, move, base, _ in HELD_MOVES for k in range(6)},
	**{f"foresight-ghost{k}": Case(WILD, (0x26000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                               {**LONG, (0, TYPES): GHOST_TYPES, (1, 0x0C): u16(FORESIGHT) + u16(33),
	                                (1, 0x2C): bytes([20, 30])}) for k in range(6)},
	**{f"jumpkick-ghost{k}": Case(WILD, (0x27000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 3,
	                              {**LONG, **player_move(JUMP_KICK, 20), (1, TYPES): GHOST_TYPES, (0, HP): u16(400),
	                               (0, MAX_HP): u16(400)}) for k in range(4)},
	**{f"meanlook-run{k}": Case(WILD, (0x28000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                           {**SLOW, (1, 0x0C): u16(MEAN_LOOK) + u16(MEAN_LOOK), (1, 0x2C): bytes([20, 20])}, True)
	   for k in range(6)},
	**{f"pursuit-switch{k}": Case(TWO, (0x29000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 4,
	                              {**LONG, (1, 0x0C): u16(PURSUIT) + u16(PURSUIT), (1, 0x2C): bytes([20, 20])},
	                              switch="turn1") for k in range(6)},
})

# Swift (129, effect 17: never misses) for the player against the wild Starly using Double Team and Sand Attack, so its
# evasion rises and the player's accuracy falls; for the Starly beside Double Team; and for the trainer beside Tackle.
SWIFT = 129
CASES.update({
	**{f"swift-player{k}": Case(WILD, (0x7F800000 + 0x2A3B4C1 * k) & 0xFFFFFFFF, None, 8,
	                            {**LONG, **player_move(SWIFT), (1, 0x0C): u16(DOUBLE_TEAM) + u16(SAND_ATTACK),
	                             (1, 0x2C): bytes([15, 15])}) for k in range(6)},
	**{f"swift-enemy{k}": Case(WILD, (0x80800000 + 0x3B4C5D3 * k) & 0xFFFFFFFF, None, 8,
	                           {**LONG, (1, 0x0C): u16(DOUBLE_TEAM) + u16(SWIFT), (1, 0x2C): bytes([15, 20])})
	   for k in range(6)},
	**{f"swift-trainer{k}": Case(TRAINER, (0x81800000 + 0x4C5D6E5 * k) & 0xFFFFFFFF, None, 8,
	                             {**LONG, (1, 0x0C): u16(33) + u16(SWIFT), (1, 0x2C): bytes([30, 20])})
	   for k in range(6)},
})

# Burn and poison chances: Ember (52, effect 4, chance 10), Flame Wheel (172, effect 125) and Poison Sting (40, effect
# 2, chance 30) for the player against the wild Starly with Tackle in both slots, for the Starly beside Tackle, and for
# the trainer's Pokémon beside Tackle. 300 HP, so six turns of an eighth each and the hits leave both standing. Stomp
# (23, effect 150: a flinch chance of 30) for the player, and for a faster Starly beside Tackle.
EMBER, FLAME_WHEEL, POISON_STING, STOMP = 52, 172, 40, 23
CASES.update({
	**{f"{name}-player{k}": Case(WILD, (base + 0x2A3B4C1 * k) & 0xFFFFFFFF, None, 6,
	                             {**SOLID, **player_move(move), **FOE_TACKLE}) for k in range(8)
	   for name, move, base in (("burn", EMBER, 0x82800000), ("wheel", FLAME_WHEEL, 0x83800000),
	                            ("poison", POISON_STING, 0x84800000), ("stomp", STOMP, 0x85800000))},
	**{f"{name}-enemy{k}": Case(WILD, (base + 0x3B4C5D3 * k) & 0xFFFFFFFF, None, 6,
	                            {**SOLID, (1, 0x0C): u16(33) + u16(move), (1, 0x2C): bytes([30, 30])}) for k in range(8)
	   for name, move, base in (("burn", EMBER, 0x86800000), ("poison", POISON_STING, 0x87800000))},
	**{f"{name}-trainer{k}": Case(TRAINER, (base + 0x4C5D6E5 * k) & 0xFFFFFFFF, None, 6,
	                              {**SOLID, (1, 0x0C): u16(33) + u16(move), (1, 0x2C): bytes([30, 30])})
	   for k in range(6) for name, move, base in (("burn", EMBER, 0x88800000), ("poison", POISON_STING, 0x89800000))},
	**{f"stomp-enemy{k}": Case(WILD, (0x8A800000 + 0x3B4C5D3 * k) & 0xFFFFFFFF, None, 6,
	                           {**SOLID, (1, SPEED): u16(30), (1, 0x0C): u16(33) + u16(STOMP), (1, 0x2C): bytes([30, 30])})
	   for k in range(8)},
})

# Stat drops by chance, effects 68-73: Rock Tomb (317, speed, chance 100), Acid (51, special defence, 10) and Iron Tail
# (231, defence, 30) for the player against the wild Starly with Tackle in both slots; Mud-Slap (189, accuracy, 100)
# for the Starly beside Tackle, down to stage 0; Mud-Slap and Rock Tomb for the trainer's Pokémon beside Tackle. 300 HP.
CASES.update({
	**{f"drop-{name}-player{k}": Case(WILD, (base + 0x2A3B4C1 * k) & 0xFFFFFFFF, None, 6,
	                                  {**SOLID, **player_move(move), **FOE_TACKLE})
	   for name, move, base, count in (("rock", ROCK_TOMB, 0x8E800000, 6), ("acid", ACID, 0x8F800000, 4),
	                                   ("iron", IRON_TAIL, 0x90800000, 4)) for k in range(count)},
	**{f"drop-mud-enemy{k}": Case(WILD, (0x91800000 + 0x3B4C5D3 * k) & 0xFFFFFFFF, None, 8,
	                              {**SOLID, (1, 0x0C): u16(33) + u16(MUD_SLAP), (1, 0x2C): bytes([30, 30])})
	   for k in range(6)},
	**{f"drop-{name}-trainer{k}": Case(TRAINER, (base + 0x4C5D6E5 * k) & 0xFFFFFFFF, None, 6,
	                                   {**SOLID, (1, 0x0C): u16(33) + u16(move), (1, 0x2C): bytes([30, 30])})
	   for k in range(6) for name, move, base in (("mud", MUD_SLAP, 0x92800000), ("rock", ROCK_TOMB, 0x93800000))},
})

# The trainer AI's flags 2, 3 and 10 with stat moves (battle.md, Flag 2; Flag 3; Flag 10), the flags written over the
# trainer's at every choice: the trainer's Pokémon with Tackle beside Growl, Leer, Charm, String Shot or Sand Attack
# under flags 0 and 2, at full HP and with both sides hurt (the player at 50%, the trainer at 66%), and String Shot
# with the trainer's Pokémon the faster; Growl and Withdraw under flags 0 and 3; String Shot, Scary Face and Growl
# under flags 0 and 10. 300 HP.
GROWL, LEER, CHARM, STRING_SHOT, SAND_ATTACK, SCARY_FACE, WITHDRAW = 45, 43, 204, 81, 28, 184, 110
FURY_ATTACK, NIGHT_SHADE, SEISMIC_TOSS = 31, 101, 69
NORMAL_TYPES, GHOST_PAIR = bytes([0, 0]), bytes([7, 7])
LOW = {(0, HP): u16(150), (1, HP): u16(200)}
FAST = {(1, SPEED): u16(30)}
FLAG_CASES = (
	("f2-growl", 0x5, GROWL, {}), ("f2-growl-low", 0x5, GROWL, LOW), ("f2-leer", 0x5, LEER, {}),
	("f2-leer-low", 0x5, LEER, LOW), ("f2-charm", 0x5, CHARM, {}), ("f2-charm-low", 0x5, CHARM, LOW),
	("f2-string", 0x5, STRING_SHOT, {}), ("f2-string-fast", 0x5, STRING_SHOT, FAST), ("f2-sand", 0x5, SAND_ATTACK, {}),
	("f2-sand-low", 0x5, SAND_ATTACK, LOW), ("f3-growl", 0x9, GROWL, {}), ("f3-withdraw", 0x9, WITHDRAW, {}),
	("f10-string", 0x401, STRING_SHOT, {}), ("f10-scary", 0x401, SCARY_FACE, {}), ("f10-growl", 0x401, GROWL, {}),
	# Multi-hit and level damage scored as one strike and as the level (battle.md, The enemy's choice: multi-hit and
	# level damage); the low cases put a knock-out in reach.
	("fx-fury", 0x83, FURY_ATTACK, {}), ("fx-fury-low", 0x83, FURY_ATTACK, {(0, HP): u16(9)}),
	("fx-shade", 0x83, NIGHT_SHADE, {}), ("fx-shade-low", 0x83, NIGHT_SHADE, {(0, HP): u16(9)}),
	("fx-shade-f5", 0x21, NIGHT_SHADE, {}),
	# At a type the move cannot touch: Night Shade at a Normal-type player, whose Tackle still lands; Seismic Toss at a
	# Ghost-type player, where Tackle cannot touch it either (both score as useless under flag 0, and estimate 0).
	("fx-shade-normal", 0x83, NIGHT_SHADE, {(0, TYPES): NORMAL_TYPES}),
	("fx-toss-ghost", 0x83, SEISMIC_TOSS, {(0, TYPES): GHOST_PAIR}),
	("fx-toss-ghost-f0", 0x1, SEISMIC_TOSS, {(0, TYPES): GHOST_PAIR}),
)
CASES.update({
	f"{name}{k}": Case(TRAINER, (0x96800000 + 0x1000000 * i + 0x4C5D6E5 * k) & 0xFFFFFFFF, None, 6,
	                   {**SOLID, **extra, (1, 0x0C): u16(33) + u16(move), (1, 0x2C): bytes([30, 30])}, flags=flags)
	for i, (name, flags, move, extra) in enumerate(FLAG_CASES) for k in range(4)
})

# Night Shade (101) at the wild Starly, a Normal type it cannot touch, and Seismic Toss (69) at a Ghost-type Starly:
# the player's level damage that has no effect (battle.md, Fixed damage).
CASES.update({
	**{f"shade-normal{k}": Case(WILD, (0x2A000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                            {**LONG, **player_move(NIGHT_SHADE, 15)}) for k in range(6)},
	**{f"toss-ghost{k}": Case(WILD, (0x2B000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                          {**LONG, **player_move(SEISMIC_TOSS, 20), (1, TYPES): GHOST_TYPES}) for k in range(6)},
})

# Mirror Move (119, effect 9: the last move with the mirror flag aimed at the user) in a single battle: for the
# player against the wild Starly, for the wild Starly beside Tackle, and for the player against the trainer's
# Pokemon with Scratch, Leer, Tackle and Growl. Eight turns, 200 HP each.
CASES.update({
	**{f"mirror-player{k}": Case(WILD, (0x2C000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                             {**LONG, **player_move(MIRROR_MOVE, 20)}) for k in range(6)},
	**{f"mirror-wild{k}": Case(WILD, (0x2D000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                           {**LONG, (1, 0x0C): u16(33) + u16(MIRROR_MOVE), (1, 0x2C): bytes([35, 20])})
	   for k in range(6)},
	**{f"mirror-trainer{k}": Case(TRAINER, (0x2E000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                              {**FOUR, **LONG, **player_move(MIRROR_MOVE, 20)}) for k in range(4)},
})
CASES.update({f"help-wild-{k}": Case(
	WILD, (0x2F800000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	{**LONG, **player_move(270, 20), (1, 0x0C): u16(270) + u16(33), (1, 0x2C): bytes([20, 35])})
	for k in range(4)})

# False Swipe (206, effect 101; battle-moves.md, False Swipe) beside Tackle for the trainer's Pokémon under flags 0x05
# and 0x07, the player's battler at 200 HP, and at 12 and 6 HP, where a hit's estimate knocks it out.
SWIPE_EDITS = {**LONG, (1, 0x0C): u16(206) + u16(33), (1, 0x2C): bytes([40, 35])}
CASES.update({f"fswipe{flags:x}-{hp}-{k}": Case(TRAINER, (0xE1000000 + 0x4D5E6F7 * k + hp * 0x1000 + flags)
                                                & 0xFFFFFFFF,
                                                None, 5, {**SWIPE_EDITS, (0, HP): u16(hp)}, flags=flags)
              for flags in (0x05, 0x07) for hp in (200, 12, 6) for k in range(4)})

# Lucky Chant beside Tackle for the trainer's Pokémon under flags 0x05 and 0x07, its HP at 200, 100 and 40 of 200.
CASES.update({f"chant{flags:x}-{hp}-{k}": Case(TRAINER, (0xE2000000 + 0x4D5E6F7 * k + hp * 0x1000 + flags) & 0xFFFFFFFF,
                                               None, 8, {**LONG, (1, 0x0C): u16(33) + u16(LUCKY_CHANT),
                                                         (1, 0x2C): bytes([30, 30]), (1, HP): u16(hp)}, flags=flags)
              for flags in (0x05, 0x07) for hp in (200, 100, 40) for k in range(4)})

# The same at full HP against the player's Slash (163), a move with a high critical-hit chance, after its first use.
CASES.update({f"chantslash{flags:x}-{k}": Case(TRAINER, (0xE3000000 + 0x4D5E6F7 * k + flags) & 0xFFFFFFFF, None, 8,
                                               {**LONG, (1, 0x0C): u16(33) + u16(LUCKY_CHANT),
                                                (1, 0x2C): bytes([30, 30]), **player_move(163, 20)}, flags=flags)
              for flags in (0x05, 0x07) for k in range(6)})

# Foresight (193, effect 113; battle-moves-2.md, Foresight) beside Tackle for the trainer's Pokémon under flags 0x05
# and 0x07: as it is, made a Ghost (7) itself, at a Ghost-type player, or at the player with its evasion at +3.
GHOST = 7
SIGHT_AT = {"plain": {}, "ghost": {(1, TYPES): bytes([GHOST, GHOST])}, "atghost": {(0, TYPES): bytes([GHOST, GHOST])},
            "evasive": {(0, 0x1F): bytes([9])}}
CASES.update({f"sight{flags:x}-{at}-{k}": Case(TRAINER, (0xE7000000 + 0x4D5E6F7 * k + i * 0x10000 + flags) & 0xFFFFFFFF,
                                               None, 5, {**LONG, (1, 0x0C): u16(33) + u16(193),
                                                         (1, 0x2C): bytes([30, 40]), **edit}, flags=flags)
              for flags in (0x05, 0x07) for i, (at, edit) in enumerate(SIGHT_AT.items()) for k in range(4)})

# Copycat (383, effect 242; battle-moves.md, Copycat) beside Tackle for the trainer's Pokémon under flags 0x21 and
# 0x23.
CASES.update({f"copycat{flags:x}-{k}": Case(TRAINER, (0xEA000000 + 0x4D5E6F7 * k + flags) & 0xFFFFFFFF, None, 5,
                                            {**LONG, (1, 0x0C): u16(33) + u16(383), (1, 0x2C): bytes([30, 20])},
                                            flags=flags)
              for flags in (0x21, 0x23) for k in range(8)})

# The same under flags 0x21 with the trainer's Pokémon slower (speed 1), where flag 0's -10 at the first turn is not.
CASES.update({f"copycat-slow{k}": Case(TRAINER, (0xEA800000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
                                       {**LONG, (1, 0x0C): u16(33) + u16(383), (1, 0x2C): bytes([30, 20]),
                                        (1, SPEED): u16(1)}, flags=0x21) for k in range(8)})

# Metal Burst (368, effect 227; battle-moves-2.md, Metal Burst) for the player every turn against the wild Starly's
# Tackle and Growl (45): slower than it (speed 1), so hit first, or faster (speed 200), so it fails.
BURST_PACE = {"slow": u16(1), "fast": u16(200)}
CASES.update({f"burst-{pace}-{k}": Case(WILD, (0xED000000 + 0x4D5E6F7 * k + i * 0x10000) & 0xFFFFFFFF, None, 5,
                                        {**LONG, **player_move(368, 40), (0, SPEED): speed,
                                         (1, 0x0C): u16(33) + u16(45), (1, 0x2C): bytes([35, 40])})
              for i, (pace, speed) in enumerate(BURST_PACE.items()) for k in range(8)})

# Present (217, effect 122; battle-moves-2.md, Present): the player's against the wild Starly at 200 HP, and at 120
# of 200 so a heal shows.
PRESENT = 217
CASES.update({f"present-{at}-{k}": Case(WILD, (0xEF800000 + 0x4D5E6F7 * k + i * 0x10000) & 0xFFFFFFFF, None, 5,
                                        {**LONG, **player_move(PRESENT, 15), **edit})
              for i, (at, edit) in enumerate({"full": {}, "hurt": {(1, HP): u16(120)}}.items()) for k in range(8)})

# Fly (19, effect 155) and Shadow Force (467, effect 272; battle-moves-2.md, Fly; Shadow Force): the player's, faster and
# slower than the wild Starly, against its Tackle, a move that reaches some hidden battlers (Gust, Earthquake, Surf), its
# Growl, and its Protect beside Tackle; the player paralysed; the wild Starly's beside Tackle, and beside Giratina's
# other moves; the trainer's beside Tackle under flags 0x01, 0x03 and 0x07 (the charge setups of Dig and Bounce).
HIDING_FOES = {"tackle": (33, 0), "gust": (16, 0), "quake": (89, 0), "surf": (57, 0), "growl": (45, 0),
               "protect": (182, 33)}
for number, (move_name, move) in enumerate((("fly", FLY), ("shadow", SHADOW_FORCE))):
	seed = 0xC7000000 + number * 0x800000
	CASES.update({f"{move_name}-{foe}-{order}-{k}": Case(
		WILD, (seed + 0x4D5E6F7 * k + i * 0x10000 + j * 0x1000) & 0xFFFFFFFF, None, 6,
		{**LONG, **player_move(move, 10), **AS_WATER, (1, 0x0C): u16(first) + u16(second), (1, 0x2C): bytes([20, 20]), **speeds})
		for i, (foe, (first, second)) in enumerate(HIDING_FOES.items())
		for j, (order, speeds) in enumerate((("first", PLAYER_FASTER), ("last", PLAYER_SLOWER))) for k in range(3)})
	CASES.update({f"{move_name}-{name}-{k}": Case(
		WILD, (seed + 0x4D5E6F7 * k + i * 0x10000 + 0x200000) & 0xFFFFFFFF, None, 8, {**LONG, **extra})
		for i, (name, extra) in enumerate((
			("untouched", {**player_move(move, 10), (1, TYPES): bytes([8, 8] if move == FLY else [0, 0]),
			               (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])}),
			("paralysed", {**player_move(move, 10), **AS_WATER, (0, 0x6C): struct.pack("<I", 0x40),
			               (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])}),
			("wild", {(1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35])}),
			("wild4", {(1, 0x0C): u16(466) + u16(246) + u16(337) + u16(move), (1, 0x2C): bytes([5, 5, 15, 10])})))
		for k in range(4)})
	CASES.update({f"{move_name}-ai{flags}-{k}": Case(
		TRAINER, (seed + 0x4D5E6F7 * k + flags * 0x10000 + 0x400000) & 0xFFFFFFFF, None, 8,
		{**LONG, (1, 0x0C): u16(33) + u16(move), (1, 0x2C): bytes([30, 10])}, flags=flags)
		for flags in (0x01, 0x03) for k in range(4)})
	CASES.update({f"{move_name}-charge-{setup}-{k}": Case(
		TRAINER, (seed + 0x1D2E3F5 * k + i * 0x100 + 0x600000) & 0xFFFFFFFF, None, 4,
		{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07)
		for i, (setup, extra) in enumerate({**CHARGE_SETUPS, "resisted": {(0, TYPES): bytes(
			[8, 8] if move == FLY else [17, 17])}}.items()) if setup != "tie" for k in range(4)})

# Metal Burst beside Taunt (269) and Tackle under flags 0x07, the trainer slower (battle-moves-2.md, Metal Burst).
CASES.update({f"bursttaunt-{name}-{k}": Case(TRAINER, (0xBE800000 + 0x4D5E6F7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, 6,
	{**LONG, **player_move(move, 35), (1, 0x0C): u16(269) + u16(368) + u16(33), (1, 0x2C): bytes([20, 10, 35]),
	 (1, SPEED): u16(speed)}, flags=0x07)
	for i, (name, move, speed) in enumerate((("tackle", 33, 1), ("fast", 33, 200))) for k in range(6)})
