"""battle_turns.py's cases of the abilities, with the trainer AI's reading of them."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import (ABILITY, BURNED, Case, CONDITION, CONFUSE_RAY, CUTE_CHARM, FEMALE_FOE, FOE_TACKLE,  # noqa: E402
                         GROWL, GUST, HAIL, HEATPROOF, HELD_ITEM, HP, HUGE, LEVEL, LEVITATE, led_state, LIMBER, LONG, MALE, MALE_FOE, MAX_HP,
                         MEGA_KICK, MUD_SLAP, NO_GUARD, OBLIVIOUS, OWN_TEMPO, PAIR, player_move, ROLE_PLAY, RUN_AWAY, SLOWPOKE,
                         SOLID, SPEED, STATIC, TRAINER, TYPES, u16, WILD)

CASES: dict[str, Case] = {}

# Levitate in the switch-out test's flags: a reserve with Ember and Levitate (written into its entry), behind
# a lead with Tackle, against the player's Mud-Slap: a Rattata, which Ground touches but Levitate lifts, so
# test h draws for it; a Gastly too; and the same Rattata with its own Run Away, where nothing draws.
CASES.update({f"levitate-{name}{k}": Case(TRAINER, (0x78000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF,
                                          None, 6, {**LONG, **player_move(MUD_SLAP, 10), (1, 0x0C): u16(33),
                                                    (1, LEVEL): bytes([2])},
                                          switch="enemy", reserves=((species, (52,), ability),))
              for i, (name, species, ability) in enumerate((("rattata", 19, LEVITATE),
                                                            ("gastly", 92, LEVITATE),
                                                            ("plain", 19, RUN_AWAY)))
              for k in range(6)})

# Intimidate (22): a trainer's lead at 5 HP falls to the player's Tackle and a reserve with Intimidate comes
# in: against the player as it is, with Hyper Cutter (52) or Clear Body (29), and with its Attack already at -6.
INTIMIDATE, HYPER_CUTTER, CLEAR_BODY = 22, 52, 29
CASES.update({
	**{f"intim-{name}{k}": Case(TRAINER, (0x83000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 5,
	                            {**LONG, (1, HP): u16(5), (1, LEVEL): bytes([2]), (1, 0x0C): u16(33) + u16(0),
	                             **extra},
	                            switch="enemy", reserves=((19, (33,), INTIMIDATE),))
	   for i, (name, extra) in enumerate((("plain", {}), ("cutter", {(0, ABILITY): bytes([HYPER_CUTTER])}),
	                                      ("clear", {(0, ABILITY): bytes([CLEAR_BODY])}),
	                                      ("floor", {(0, 0x19): bytes([0])})))
	   for k in range(4)},
})

# Static (9): the wild Starly holds it and the player Tackles it (contact) every turn: as the player is, with
# Limber (7), already burned, with the Starly at 5 HP so the Tackle knocks it out, and with Gust (16), which
# does not touch.
CASES.update({
	**{f"static-{name}{k}": Case(WILD, (0x84000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                             {**LONG, **player_move(33, 35), (1, ABILITY): bytes([STATIC]), **extra}, closing=True)
	   for i, (name, extra) in enumerate((("plain", {}), ("limber", {(0, ABILITY): bytes([LIMBER])}),
	                                      ("burned", {(0, 0x6C): bytes([BURNED])}),
	                                      ("faint", {(1, HP): u16(5)}),
	                                      ("gust", player_move(GUST, 35))))
	   for k in range(8)},
})

# Cute Charm (56) and infatuation: the player's Turtwig made male and the wild Starly female, each by its
# gender nibble (battler +0x7E) and its personality's low byte together (battle-moves.md, Captivate). The
# Starly holds it and the player's Tackle touches it; it holds it as a male (no infatuation); at 5 HP (it
# faints at the touch); and the player holds it and the Starly's Tackle touches it.
CASES.update({
	**{f"charm-{name}{k}": Case(WILD, (0x86000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 8,
	                            {**LONG, **player_move(33, 35), **MALE, **extra}, closing=True)
	   for i, (name, extra) in enumerate((("female", {**FEMALE_FOE, (1, ABILITY): bytes([CUTE_CHARM])}),
	                                      ("male", {**MALE_FOE, (1, ABILITY): bytes([CUTE_CHARM])}),
	                                      ("faint", {**FEMALE_FOE, (1, ABILITY): bytes([CUTE_CHARM]),
	                                                 (1, HP): u16(5)}),
	                                      ("player", {**FEMALE_FOE, (0, ABILITY): bytes([CUTE_CHARM]),
	                                                  (1, 0x0C): u16(33) + u16(33),
	                                                  (1, 0x2C): bytes([35, 35])})))
	   for k in range(8)},
})

# Infatuation's end: the player starts infatuated with the trainer's lead (condition bit 16 + 1), which
# falls to the player's Tackle at 1 HP and level 2 (too little experience for a level); its copy comes in,
# and no infatuation draw should follow.
CASES.update({
	f"love-faint{k}": Case(TRAINER, (0x87C00000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
	                       {(1, HP): u16(1), (1, LEVEL): bytes([2]),
	                        **{(0, f): u16(200) for f in (HP, MAX_HP)},
	                        **player_move(33, 35),
	                        (0, 0x70): (0x20000).to_bytes(4, "little")}, switch="enemy")
	for k in range(8)
})

# Pressure (46): the wild Starly holds it and the player uses Tackle (33, at one foe), Growl (45, both
# foes) or Withdraw (110, the user) every turn, or Tackle from 3 PP (2 turns: 3, 1, then 0, not below); and
# the player holds it and the Starly uses Tackle and Growl.
PRESSURE = 46
CASES.update({
	**{f"pressure-{name}{k}": Case(WILD, (0x8A000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None,
	                               turns,
	                               {**LONG, **player_move(move, pp), **extra})
	   for i, (name, move, pp, turns, extra) in enumerate((
	       ("tackle", 33, 35, 4, {(1, ABILITY): bytes([PRESSURE])}),
	       ("growl", 45, 40, 4, {(1, ABILITY): bytes([PRESSURE])}),
	       ("withdraw", 110, 40, 4, {(1, ABILITY): bytes([PRESSURE])}),
	       ("floor", 33, 3, 2, {(1, ABILITY): bytes([PRESSURE])}),
	       ("player", 33, 35, 4, {(0, ABILITY): bytes([PRESSURE]), (1, 0x0C): u16(33) + u16(45),
	                              (1, 0x2C): bytes([35, 40])})))
	   for k in range(4)},
})

# Hustle (55) and Pure Power (74): the player holds one and Tackles a wild Starly every turn, or uses Ember
# (52, special: neither the Attack nor, for Hustle, the accuracy changes); and a trainer's Pokémon given one,
# with Tackle and Ember, chooses under flags 0x01 and 0x03.
HUSTLE, PURE_POWER, HUGE_POWER = 55, 74, 37
CASES.update({
	**{f"attack-{name}{k}": Case(WILD, (0x8B000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 5,
	                             {**HUGE, **player_move(move, 35), (0, ABILITY): bytes([ability])})
	   for i, (name, ability, move) in enumerate((("hustle", HUSTLE, 33), ("hustle-ember", HUSTLE, 52),
	                                              ("pure", PURE_POWER, 33), ("pure-ember", PURE_POWER, 52),
	                                              ("huge", HUGE_POWER, 33)))
	   for k in range(6)},
	**{f"attack-ai{flags}-{name}{k}": Case(
		TRAINER, (0x8B800000 + 0x4D5E6F7 * k + flags * 0x100000 + i * 0x40000) & 0xFFFFFFFF, None, 4,
		{**HUGE, (1, ABILITY): bytes([ability]), (1, 0x0C): u16(33) + u16(52), (1, 0x2C): bytes([35, 25])},
		flags=flags)
	   for i, (name, ability) in enumerate((("hustle", HUSTLE), ("pure", PURE_POWER), ("huge", HUGE_POWER)))
	   for flags in (0x01, 0x03) for k in range(4)},
})

# Forewarn (108): as Intimidate's cases, a reserve with it comes in after the lead falls to the player's first
# move, against the player's moves: Tackle alone; a tie at power 40 (Pound and Scratch); Tackle before that tie;
# Counter and Mirror Coat after Tackle (a tie at 120); Horn Drill after Tackle (150, no tie).
FOREWARN = 108
FOREWARN_MOVES = {"one": (33,), "tie": (1, 10), "tackle-tie": (33, 1, 10), "counters": (33, 68, 243),
                  "ohko": (33, 32)}
CASES.update({f"forewarn-{name}-{k}": Case(
	TRAINER, (0x8F000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, HP): u16(5), (1, LEVEL): bytes([2]), (1, 0x0C): u16(33) + u16(0),
	 (0, 0x0C): b"".join(u16(m) for m in moves), (0, 0x2C): bytes([20] * len(moves))},
	switch="enemy", reserves=((19, (33,), FOREWARN),))
	for i, (name, moves) in enumerate(FOREWARN_MOVES.items()) for k in range(4)})

# Technician (101): the player holds it and uses Tackle (33, power 35), Bite (44, 60) or Headbutt (29, 70) at
# a wild Starly; and a trainer's Pokémon given it, with Bite and Headbutt, chooses under flags 0x01 and 0x03.
TECHNICIAN = 101
CASES.update({
	**{f"tech-{name}{k}": Case(WILD, (0x8E000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 5,
	                           {**HUGE, **player_move(move, 35), (0, ABILITY): bytes([TECHNICIAN])})
	   for i, (name, move) in enumerate((("tackle", 33), ("bite", 44), ("headbutt", 29)))
	   for k in range(5)},
	**{f"tech-ai{flags}-{k}": Case(
		TRAINER, (0x8E800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF, None, 4,
		{**HUGE, (1, ABILITY): bytes([TECHNICIAN]), (1, 0x0C): u16(44) + u16(29), (1, 0x2C): bytes([25, 15])},
		flags=flags)
	   for flags in (0x01, 0x03) for k in range(4)},
})

# Effect Spore (27): the wild Starly holds it and the player Tackles it every turn: as it is, with Limber (7),
# with Insomnia (15), with Immunity (17), already poisoned, and with Gust (16, no touch).
EFFECT_SPORE, LIMBER, INSOMNIA, IMMUNITY = 27, 7, 15, 17
CASES.update({
	f"spore-{name}{k}": Case(WILD, (0x90000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                         {**LONG, **player_move(33, 35), (1, ABILITY): bytes([EFFECT_SPORE]), **extra})
	for i, (name, extra, count) in enumerate((
		("plain", {}, 10), ("limber", {(0, ABILITY): bytes([LIMBER])}, 5),
		("insomnia", {(0, ABILITY): bytes([INSOMNIA])}, 5), ("immunity", {(0, ABILITY): bytes([IMMUNITY])}, 5),
		("poisoned", {(0, 0x6C): bytes([0x08])}, 3), ("gust", player_move(16, 35), 3)))
	for k in range(count)
})

# Poison Point (38): the wild Starly holds it and the player Tackles it every turn: as it is, with Immunity (17),
# as a Steel type, as a Poison type, already paralysed, and with Gust (16, no touch).
POISON_POINT = 38
CASES.update({
	f"poisonpt-{name}{k}": Case(WILD, (0x99000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                            {**LONG, **player_move(33, 35), (1, ABILITY): bytes([POISON_POINT]), **extra})
	for i, (name, extra, count) in enumerate((
		("plain", {}, 10), ("immunity", {(0, ABILITY): bytes([IMMUNITY])}, 4),
		("steel", {(0, TYPES): bytes([8, 8])}, 4), ("poison", {(0, TYPES): bytes([3, 3])}, 4),
		("paralysed", {(0, 0x6C): bytes([0x40])}, 3), ("gust", player_move(16, 35), 3)))
	for k in range(count)
})

# Flame Body (49): the wild Starly holds it and the player Tackles it every turn: as it is, with Water Veil
# (41), already paralysed, and with Gust (16, no touch). Steadfast (80): the player holds it, and the wild
# Starly's Headbutt (29, a flinch chance) comes first.
FLAME_BODY, WATER_VEIL, STEADFAST = 49, 41, 80
CASES.update({
	**{f"flame-{name}{k}": Case(WILD, (0x8C000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                            {**LONG, **player_move(33, 35), (1, ABILITY): bytes([FLAME_BODY]), **extra})
	   for i, (name, extra) in enumerate((("plain", {}), ("veil", {(0, ABILITY): bytes([WATER_VEIL])}),
	                                      ("paralysed", {(0, 0x6C): bytes([0x40])}),
	                                      ("gust", player_move(16, 35))))
	   for k in range(6)},
	# The touch as its holder faints: the wild Starly at 5 HP with Static, Flame Body or Poison Point.
	**{f"touchfaint-{ability}-{k}": Case(WILD, (0x8D000000 + 0x4D5E6F7 * k + ability * 0x10000) & 0xFFFFFFFF, None,
	                                     2, {**LONG, **player_move(33, 35), (1, ABILITY): bytes([ability]),
	                                         (1, HP): u16(5)}, closing=True)
	   for ability in (STATIC, FLAME_BODY, POISON_POINT) for k in range(16)},
	**{f"steadfast{k}": Case(WILD, (0x8C800000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                         {**LONG, **player_move(33, 35), (0, ABILITY): bytes([STEADFAST]),
	                          (1, 0x0C): u16(29) + u16(29), (1, 0x2C): bytes([15, 15]), (1, 0x06): u16(300)})
	   for k in range(8)},
})

# Water Absorb (11) and Volt Absorb (10): the wild Starly holds one, hurt or at full HP; the player uses Water
# Gun (55), Thunder Shock (84) or Thunder Wave (86) at it, or holds Mold Breaker (104).
WATER_ABSORB, VOLT_ABSORB, MOLD_BREAKER = 11, 10, 104
HURT = {(1, HP): u16(120)}
CASES.update({
	**{f"absorb-{name}{k}": Case(WILD, (0x8D000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                            {**LONG, **player_move(move, 35), (1, ABILITY): bytes([ability]), **extra})
	   for i, (name, move, ability, extra) in enumerate((
	       ("water", 55, WATER_ABSORB, HURT), ("full", 55, WATER_ABSORB, {}),
	       ("volt", 84, VOLT_ABSORB, HURT), ("wave", 86, VOLT_ABSORB, {}),
	       ("mold", 55, WATER_ABSORB, {**HURT, (0, ABILITY): bytes([MOLD_BREAKER])})))
	   for k in range(4)},
})

# Rivalry (79): the male player's Turtwig and the wild Starly made male or female (as the charm cases); the
# Starly with Rivalry Tackles the player, or the player with it Tackles the Starly; and a trainer's Pokémon
# given it chooses under flag 0x01, its gender left as the game made it.
RIVALRY = 79
TACKLER = {(1, 0x0C): u16(33) + u16(33), (1, 0x2C): bytes([35, 35])}
CASES.update({
	**{f"rival-{name}{k}": Case(WILD, (0x87000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 5,
	                            {**LONG, **player_move(33, 35), **MALE, **extra})
	   for i, (name, extra) in enumerate((("foe-same", {**MALE_FOE, **TACKLER, (1, ABILITY): bytes([RIVALRY])}),
	                                      ("foe-other", {**FEMALE_FOE, **TACKLER, (1, ABILITY): bytes([RIVALRY])}),
	                                      ("mine-same", {**MALE_FOE, (0, ABILITY): bytes([RIVALRY])}),
	                                      ("mine-other", {**FEMALE_FOE, (0, ABILITY): bytes([RIVALRY])})))
	   for k in range(6)},
	**{f"rival-ai{k}": Case(TRAINER, (0x87800000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 4,
	                        {**LONG, (1, ABILITY): bytes([RIVALRY])}, flags=0x01)
	   for k in range(6)},
})

# Thick Fat (47): the wild Starly holds it and the player uses Ember (52) or Powder Snow (181) every turn; and
# a trainer's Pokémon with Tackle and Ember chooses under flags 0x01 and 0x07 at a player that holds it.
THICK_FAT, EMBER, POWDER_SNOW = 47, 52, 181
CASES.update({
	**{f"fat-{name}{k}": Case(WILD, (0x85000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 5,
	                          {**LONG, **player_move(move, 25), (1, ABILITY): bytes([THICK_FAT])})
	   for i, (name, move) in enumerate((("ember", EMBER), ("snow", POWDER_SNOW)))
	   for k in range(6)},
	**{f"fat-ai{flags}-{k}": Case(TRAINER, (0x85400000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                              None, 4,
	                              {**LONG, (0, ABILITY): bytes([THICK_FAT]), (1, 0x0C): u16(33) + u16(EMBER),
	                               (1, 0x2C): bytes([35, 25])}, flags=flags)
	   for flags in (0x01, 0x07) for k in range(6)},
})

# Heatproof (85): the wild Starly holds it and takes the player's Ember, also from a Mold Breaker (104) player; and
# burned, with 200 HP and with 15, under the player's Growl. No Guard (99) on the player or on the Starly, and on the
# Starly at a Mold Breaker player, with the player's Mega Kick (25, accuracy 75) every turn.
LOW_BURNED = {(1, HP): u16(15), (1, MAX_HP): u16(15), (1, 0x6C): bytes([BURNED])}
CASES.update({
	**{f"heatproof-{name}{k}": Case(WILD, (0x95000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 5,
	                                {**LONG, (1, ABILITY): bytes([HEATPROOF]), **edits})
	   for i, (name, edits, count) in enumerate((
	       ("ember", player_move(EMBER, 25), 6),
	       ("mold", {**player_move(EMBER, 25), (0, ABILITY): bytes([MOLD_BREAKER])}, 3),
	       ("burn", {**player_move(GROWL), (1, 0x6C): bytes([BURNED])}, 4),
	       ("burnlow", {**player_move(GROWL), **LOW_BURNED}, 2)))
	   for k in range(count)},
	**{f"noguard-{name}{k}": Case(WILD, (0x96000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 5,
	                              {**LONG, **player_move(MEGA_KICK, 5), **edits})
	   for i, (name, edits, count) in enumerate((
	       ("self", {(0, ABILITY): bytes([NO_GUARD])}, 6),
	       ("foe", {(1, ABILITY): bytes([NO_GUARD])}, 6),
	       ("mold", {(0, ABILITY): bytes([MOLD_BREAKER]), (1, ABILITY): bytes([NO_GUARD])}, 3)))
	   for k in range(count)},
})

# Skill Link (92): the player holds it and uses Fury Attack (31, a multi-hit move) every turn.
SKILL_LINK, FURY_ATTACK = 92, 31
CASES.update({f"skilllink{k}": Case(WILD, (0x97000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
                                    {**LONG, **player_move(FURY_ATTACK, 20), (0, ABILITY): bytes([SKILL_LINK])})
              for k in range(6)})

# Chlorophyll (34) in sun: the player at speed 100 uses Sunny Day (241) every turn at a wild Starly with it and
# Tackle at speed 60 (first in sun) or 40 (second all the same), and without it at 60; and a trainer's Pokémon
# with it, Sunny Day and Tackle at speed 60 under flags 0 and 1, the player using Tackle.
CHLOROPHYLL = 34
CASES.update({
	**{f"chloro-wild-{name}-{k}": Case(WILD, (0xC7000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 5,
	                                   {**LONG, **player_move(241, 20), (0, 0x06): u16(100),
	                                    (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0]),
	                                    (1, 0x06): u16(speed), (1, ABILITY): bytes([ability])})
	   for i, (name, speed, ability) in enumerate((("fast", 60, CHLOROPHYLL), ("slow", 40, CHLOROPHYLL),
	                                              ("none", 60, 0)))
	   for k in range(5)},
	**{f"chloro-ai{flags}-{k}": Case(TRAINER, (0xC7800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF, None, 5,
	                                  {**LONG, **player_move(33, 35), (0, 0x06): u16(100),
	                                   (1, 0x0C): u16(241) + u16(33), (1, 0x2C): bytes([5, 35]),
	                                   (1, 0x06): u16(60), (1, ABILITY): bytes([CHLOROPHYLL])}, flags=flags)
	   for flags in (0, 1) for k in range(8)},
})

# Flower Gift (122; battle-moves-2.md, Flower Gift) in sun, on Cherrim (421) so its form changes: the wild one's
# Tackle (physical) and Swift (special) against the player's Sunny Day; the player's with Tackle or Swift against a
# trainer's Sunny Day, Tackle and Swift; and the trainer's own beside Sunny Day under flags 0x01 and 0x07.
FLOWER_GIFT, CHERRIM = 122, 421


def flowering(who: int) -> dict:
	return {(who, 0): u16(CHERRIM), (who, ABILITY): bytes([FLOWER_GIFT])}


CASES.update({
	**{f"flower-wild-{k}": Case(WILD, (0xF5000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 7,
	                            {**LONG, **player_move(241, 20), **flowering(1), (1, 0x0C): u16(33) + u16(129),
	                             (1, 0x2C): bytes([35, 20])}) for k in range(8)},
	**{f"flower-player-{move}-{k}": Case(TRAINER, (0xF5400000 + 0x4D5E6F7 * k + move * 0x1000) & 0xFFFFFFFF, None, 6,
	                                     {**LONG, **player_move(move, 35), **flowering(0),
	                                      (1, 0x0C): u16(241) + u16(33) + u16(129),
	                                      (1, 0x2C): bytes([5, 35, 20])}, flags=0x01)
	   for move in (33, 129) for k in range(8)},
	**{f"flower-ai{flags}-{k}": Case(TRAINER, (0xF5800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF, None, 7,
	                                 {**LONG, **player_move(33, 35), **flowering(1),
	                                  (1, 0x0C): u16(241) + u16(33) + u16(129),
	                                  (1, 0x2C): bytes([5, 35, 20])}, flags=flags)
	   for flags in (0x01, 0x07) for k in range(10)},
	# Its confusion's own hit in sun, its Attack high; flag 0's load of the player's ability (a species with two,
	# Bidoof); and flag 1's estimates, Tackle's below Swift's unless its Attack is read raised.
	**{f"flower-dazed-{k}": Case(WILD, (0xF5C00000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
	                             {**LONG, **player_move(241, 20), **flowering(1), (1, 0x02): u16(200),
	                              (1, 0x70): struct.pack("<I", 5), (1, 0x0C): u16(33)}) for k in range(10)},
	**{f"flower-load-{k}": Case(TRAINER, (0xF5D00000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 4,
	                            {**LONG, **player_move(33, 35), **flowering(1), (0, 0): u16(399),
	                             (1, 0x0C): u16(241) + u16(33), (1, 0x2C): bytes([5, 35])}, flags=0x01)
	   for k in range(6)},
	**{f"flower-guess-{k}": Case(TRAINER, (0xF5E00000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
	                             {**LONG, **player_move(33, 35), **flowering(1),
	                              (0, 0x04): u16(60), (0, 0x0A): u16(60), (1, 0x02): u16(400), (1, 0x08): u16(300),
	                              (1, 0x0C): u16(241) + u16(33) + u16(129), (1, 0x2C): bytes([5, 35, 20])}, flags=0x03)
	   for k in range(10)},
})
CASES.update({f"tempo-{ability}-{flags}-{k}": Case(TRAINER, (0xA4000000 + 0x1A2B3C5 * k + ability * 0x100 + flags)
                                                   & 0xFFFFFFFF, None, 3,
                                                   {(0, 0x00): u16(SLOWPOKE), (0, TYPES): bytes([11, 14]),
                                                    (0, ABILITY): bytes([ability]),
                                                    (1, 0x0C): u16(CONFUSE_RAY) + u16(33),
                                                    (1, 0x2C): bytes([10, 35])}, flags=flags)
              for ability in (OBLIVIOUS, OWN_TEMPO) for flags in (0x01, 0x07) for k in range(5)})

# Marvel Scale (63; battle.md, Abilities): the player's Tackle at the trainer's Pokémon given it, with no status,
# poisoned or paralysed, and from a player with Mold Breaker (104).
CASES.update({f"marvel-{name}-{k}": Case(
	TRAINER, (0xB9400000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, ABILITY): bytes([63]), **extra}, flags=0x01)
	for i, (name, extra) in enumerate((
		("plain", {}), ("poisoned", {(1, 0x6C): bytes([0x08])}), ("paralysed", {(1, 0x6C): bytes([0x40])}),
		("breaker", {(1, 0x6C): bytes([0x08]), (0, ABILITY): bytes([104])})))
	for k in range(4)})

# The AI's estimate with Marvel Scale: the trainer's Strength (70, physical 70) beside Swift (129, special 60) under
# flags 0x03 at a Normal player given Marvel Scale, with no status or poisoned.
CASES.update({f"marvel-ai-{name}-{k}": Case(
	TRAINER, (0xB9500000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (0, TYPES): bytes([0, 0]), (0, ABILITY): bytes([63]), (1, 0x0C): u16(70) + u16(129),
	 (1, 0x2C): bytes([15, 20]), **extra}, flags=0x03)
	for i, (name, extra) in enumerate((("plain", {}), ("poisoned", {(0, 0x6C): bytes([0x08])})))
	for k in range(6)})

# Adaptability (91; battle.md, Abilities): the player's Pokémon given it, using Tackle (not its type) or Razor Leaf
# (75, Grass, its type) at the trainer's; and the trainer's given it, with Ember beside Tackle under flags 0x03.
CASES.update({
	**{f"adapt-{name}-{k}": Case(TRAINER, (0xB9900000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	                             {**LONG, (0, ABILITY): bytes([91]), **extra}, flags=0x01)
	   for i, (name, extra) in enumerate((("tackle", {}), ("leaf", player_move(75, 25)))) for k in range(4)},
	**{f"adapt-ai-{k}": Case(TRAINER, (0xB9A00000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 3,
	                         {**LONG, (1, ABILITY): bytes([91]), (1, 0x0C): u16(52) + u16(33),
	                          (1, 0x2C): bytes([25, 35])}, flags=0x03) for k in range(6)},
	**{f"adapt-f{fl}-{k}": Case(TRAINER, (0xB9A00000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 3,
	                            {**LONG, (1, ABILITY): bytes([91]), (1, 0x0C): u16(52) + u16(33),
	                             (1, 0x2C): bytes([25, 35])}, flags=fl) for fl in (0, 1, 2) for k in range(3)},
	**{f"adapt-none-{k}": Case(TRAINER, (0xB9A00000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 3,
	                           {**LONG, (1, 0x0C): u16(52) + u16(33), (1, 0x2C): bytes([25, 35])}, flags=0x03)
	   for k in range(6)},
})

# Snow Cloak (81; battle-moves-2.md, Snow Cloak) in hail: the wild Starly's, using Hail beside Tackle, against the
# player's Tackle and its Swift, which never misses; the player's against a trainer's Hail and Tackle; and the
# trainer's own beside Hail under flags 0x07. Tackle's accuracy is 95, so 76 in hail.
SNOW_CLOAK = 81
CASES.update({
	**{f"cloak-wild-{move}-{k}": Case(
		WILD, (0xF6000000 + 0x1D2E3F5 * k + move * 0x100) & 0xFFFFFFFF, None, 6,
		{**LONG, **player_move(move, 35), (1, ABILITY): bytes([SNOW_CLOAK]), (1, 0x0C): u16(HAIL) + u16(33),
		 (1, 0x2C): bytes([10, 35])})
	   for move, count in ((33, 14), (129, 2)) for k in range(count)},
	**{f"cloak-player-{k}": Case(
		TRAINER, (0xF6400000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 6,
		{**LONG, **player_move(33, 35), (0, ABILITY): bytes([SNOW_CLOAK]), (1, 0x0C): u16(HAIL) + u16(33),
		 (1, 0x2C): bytes([10, 35])}, flags=0x01)
	   for k in range(12)},
	**{f"cloak-ai-{k}": Case(
		TRAINER, (0xF6800000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 6,
		{**LONG, **player_move(33, 35), (1, ABILITY): bytes([SNOW_CLOAK]), (1, 0x0C): u16(HAIL) + u16(33),
		 (1, 0x2C): bytes([10, 35])}, flags=0x07)
	   for k in range(12)},
})

# Filter (111; battle.md, Abilities): the wild Starly with it against the player's ThunderShock (84), super
# effective, and Tackle; and Charge Beam (451, effect 276; battle-moves.md, Stat raises by chance): the wild Starly's
# beside Tackle.
CASES.update({f"filter-{name}-{k}": Case(WILD, (0xC7000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, ABILITY): bytes([111]), **player_move(move)})
	for i, (name, move) in enumerate((("shock", 84), ("tackle", 33))) for k in range(4)})

# Speed Boost (3) and Rough Skin (24; battle.md, Abilities): the wild Starly's or the player's, against Tackle, and
# Rough Skin's holder against the player's ThunderShock (84), which does not touch.
CASES.update({f"marsh-{name}-{k}": Case(WILD, (0xC9000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 5,
	{**LONG, **extra})
	for i, (name, extra) in enumerate((
		("boost-foe", {(1, ABILITY): bytes([3]), **player_move(33)}),
		("boost-player", {(0, ABILITY): bytes([3]), **player_move(33)}),
		("rough-foe", {(1, ABILITY): bytes([24]), **player_move(33)}),
		("rough-player", {(0, ABILITY): bytes([24]), **player_move(33)}),
		("rough-shock", {(1, ABILITY): bytes([24]), **player_move(84)})))
	for k in range(3)})

# Simple (battle.md, Abilities): the trainer's Pokémon with Simple and Defense Curl (111) or Growl (45) beside Tackle
# under flags 0x07, its defence stage at +0, +2, +3 or +6.
CASES.update({f"simple-{move}-{stage}-{k}": Case(
	TRAINER, (0xC0000000 + 0x1D2E3F5 * k + move * 0x100 + stage) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, ABILITY): bytes([86]), (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([30, 35]),
	 (1, 0x18 + 2): bytes([stage])}, flags=0x07)
	for move in (111, 45) for stage in (6, 8, 9, 12) for k in range(3)})

# Tangled Feet (77; battle.md, Abilities): the wild Starly with it, confused or not, Tackled by the player, the
# player with Mold Breaker (104) too; and the player with it, confused, at the Starly's Tackle.
TANGLED = {
	"confused": {(1, ABILITY): bytes([77]), (1, 0x70): bytes([4])},
	"plain": {(1, ABILITY): bytes([77])},
	"breaker": {(1, ABILITY): bytes([77]), (1, 0x70): bytes([4]), (0, ABILITY): bytes([104])},
	"player": {(0, ABILITY): bytes([77]), (0, 0x70): bytes([4])},
}
CASES.update({f"tangled-{name}-{k}": Case(WILD, (0xBB000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, **extra}) for i, (name, extra) in enumerate(TANGLED.items()) for k in range(8)})

# Truant (54): the Starly with it, or the player's battler, acting on even turns and loafing on odd ones; the Starly
# confused too, so a loaf turn skips the confusion draw.
TRUANT = 54
CASES.update({
	**{f"truant-foe{k}": Case(WILD, (0xA1000000 + 0x3C6EF37 * k) & 0xFFFFFFFF, None, 6,
	                          {**LONG, (1, ABILITY): bytes([TRUANT])}) for k in range(6)},
	**{f"truant-player{k}": Case(WILD, (0xA2000000 + 0x3C6EF37 * k) & 0xFFFFFFFF, None, 6,
	                             {**LONG, (0, ABILITY): bytes([TRUANT])}) for k in range(6)},
	**{f"truant-confused{k}": Case(WILD, (0xA3000000 + 0x3C6EF37 * k) & 0xFFFFFFFF, None, 4,
	                               {**LONG, (1, ABILITY): bytes([TRUANT]), (1, CONDITION): struct.pack("<I", 4)})
	   for k in range(6)},
})

# Adaptability (91; battle.md, Flag 1's type reading): the trainer's Chimchar with it, Ember (52) and Flare Blitz (394)
# of its own type beside Tackle, under flags 0x07, at a Normal, Grass, Water, Rock and Steel player.
ADAPTABILITY = 91
CASES.update({f"adapt-{kind}-{k}": Case(
	TRAINER, (0xDE000000 + 0x4D5E6F7 * k + kind * 0x10000) & 0xFFFFFFFF, None, 4,
	{**LONG, (0, TYPES): bytes([kind, kind]), (1, ABILITY): bytes([ADAPTABILITY]),
	 (1, 0x0C): u16(52) + u16(394) + u16(33), (1, 0x2C): bytes([25, 15, 35])}, flags=0x07)
	for kind in (0, 12, 11, 5, 8) for k in range(4)})

# The same Chimchar made Grass, Absorb (71, a drain) beside Tackle at a Normal, a Fire and a Fire and Flying player:
# flag 2's draw for a resisted drain reads the doubled boost (battle-moves.md, Giga Drain).
CASES.update({f"adapt-drain-{name}-{k}": Case(
	TRAINER, (0xDE800000 + 0x4D5E6F7 * k + i * 0x10000) & 0xFFFFFFFF, None, 4,
	{**LONG, (0, TYPES): bytes(kinds), (1, TYPES): bytes([12, 12]), (1, ABILITY): bytes([ADAPTABILITY]),
	 (1, 0x0C): u16(71) + u16(33), (1, 0x2C): bytes([25, 35])}, flags=0x07)
	for i, (name, kinds) in enumerate((("normal", (0, 0)), ("fire", (10, 10)), ("fireflying", (10, 2))))
	for k in range(5)})

# Miracle Eye (357, effect 216; battle-moves-2.md, Miracle Eye): the player's every turn against the trainer's Tackle;
# and the trainer's beside Tackle under flags 0x01, 0x05 and 0x07 at the player's battler as it is, made Dark (17), or
# with its evasion at +3 (stage byte 0x1F).
MIRACLE_EYE, DARK = 357, 17
EYE_AT = {"plain": {}, "dark": {(0, TYPES): bytes([DARK, DARK])}, "evasive": {(0, 0x1F): bytes([9])}}
CASES.update({
	**{f"eye-player{k}": Case(TRAINER, (0xE5000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
	                          {**LONG, **player_move(MIRACLE_EYE, 40)}) for k in range(4)},
	**{f"eye{flags:x}-{at}-{k}": Case(TRAINER, (0xE6000000 + 0x4D5E6F7 * k + i * 0x10000 + flags) & 0xFFFFFFFF, None, 5,
	                                  {**LONG, (1, 0x0C): u16(33) + u16(MIRACLE_EYE), (1, 0x2C): bytes([30, 40]),
	                                   **edit}, flags=flags)
	   for flags in (0x01, 0x05, 0x07) for i, (at, edit) in enumerate(EYE_AT.items()) for k in range(4)},
})

# Worry Seed (388, effect 247; battle-moves-2.md, Worry Seed) beside Tackle for the trainer's Pokémon under flags 0x05
# and 0x07, the trainer's Pokémon at 200, 100 and 40 of 200 HP.
CASES.update({f"worry{flags:x}-{hp}-{k}": Case(TRAINER, (0xE4000000 + 0x4D5E6F7 * k + hp * 0x1000 + flags) & 0xFFFFFFFF,
                                               None, 6, {**LONG, (1, 0x0C): u16(33) + u16(388),
                                                         (1, 0x2C): bytes([30, 10]), (1, HP): u16(hp)}, flags=flags)
              for flags in (0x05, 0x07) for hp in (200, 100, 40) for k in range(4)})

# Rain Dance (240, effect 136; battle-moves.md, Rain Dance and Hail) beside Tackle for the trainer's Pokémon with Swift
# Swim (33) under flags 0x01, faster in rain than the player and slower out of it.
CASES.update({f"swim-plain-{k}": Case(TRAINER, (0xEB000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
                                      {**LONG, (1, ABILITY): bytes([33]), (1, 0x0C): u16(33) + u16(240),
                                       (1, 0x2C): bytes([30, 5]), (1, SPEED): u16(6)}, flags=0x01)
              for k in range(12)})

# Magic Coat (277, effect 183; battle-moves-2.md, Magic Coat) beside Tackle for the wild Starly, against the player's
# Tackle, which it does not bounce.
CASES.update({f"coat-wild{k}": Case(WILD, (0xEC000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
                                    {**LONG, (1, 0x0C): u16(277) + u16(33), (1, 0x2C): bytes([15, 35])})
              for k in range(10)})

# Recoil (battle-moves.md, Recoil): Take Down (36), Double-Edge (38), Flare Blitz (394) and Head Smash (457) by a player with
# Reckless (120) or Overgrow, and by one of 5 HP, which the recoil fells: a wild foe, or a trainer's; and the foe's.
CASES.update({f"reckless-{ability}-{move}-{k}": Case(WILD, (0xBC000000 + 0x3D4C5B7 * k + 0x51F2B3 * move + ability)
	& 0xFFFFFFFF, None, 3, {**LONG, **player_move(move, 20), (0, ABILITY): bytes([ability])})
	for ability in (65, 120) for move in (36, 38, 394, 457) for k in range(3)})

# Thick Fat (47) and Heatproof (85) against a player with Blaze (66) at a third of its HP or above it (battle.md,
# Abilities): Ember (52), Fire Punch (7) and Flamethrower (53), so the order of the halving and the boost shows.
CASES.update({f"pinchfat-{ability}-{move}-{hp}-{k}": Case(WILD, (0xBD000000 + 0x3D4C5B7 * k + 0x51F2B3 * move + ability
	+ hp) & 0xFFFFFFFF, None, 2, {**LONG, **player_move(move, 20), (0, ABILITY): bytes([66]), (0, HP): u16(hp),
	                          (0, 0x08): u16(300), (0, 0x02): u16(300), (1, ABILITY): bytes([ability]),
	                          **{(1, f): u16(900) for f in (HP, MAX_HP)}})
	for ability in (47, 85) for move in (52, 7, 53) for hp in (60, 200) for k in range(2)})

# The switch-out test at a player with Levitate (26) (battle.md): a lead with Earthquake (89) and Scratch, or with
# Earthquake and Mud-Slap alone, at a Fire type, and a reserve with Water Gun (55) or Mud Shot (341).
CASES.update({f"hover-{name}-{ability}-{k}": Case(TRAINER, (0xBE000000 + 0x4D5E6F7 * k + 0x51F2B3 * i + ability)
	& 0xFFFFFFFF, None, 4, {**LONG, **player_move(33, 35), (0, ABILITY): bytes([ability]), (0, TYPES): bytes([10, 10]),
	                    (1, 0x0C): u16(89) + u16(second), (1, 0x2C): bytes([10, 20])},
	switch="enemy", reserves=((92, (reserve,), 26),), player_hp=(200, 200), flags=1)
	for i, (name, second, reserve) in enumerate((("scratch", 10, 33), ("ground", MUD_SLAP, 55), ("mud", 10, 341)))
	for ability in (26, 65) for k in range(4)})

# Early Bird (48; battle.md, Asleep) on the wild Starly or the player: asleep with a counter of 2 to 5, or with another
# status; and a trainer's Pokemon with it that rests (156) at 60 of 200 HP. `earlyno`: the same sleep with ability 65.
EARLY_BIRD, REST, PLAIN_ABILITY = 48, 156, 65
EARLY = {**{f"sleep{c}": u16(c) for c in range(2, 6)}, "poison": u16(0x08), "toxic": u16(0x0180), "burn": u16(0x10),
         "freeze": u16(0x20), "paralysis": u16(0x40)}
CASES.update({
	**{f"early-{who}-{name}-{k}": Case(WILD, (0xBF000000 + 0x3D4C5B7 * k + 0x51F2B3 * i + who) & 0xFFFFFFFF, None, 6,
	                                   {**LONG, (who, 0x6C): status, (who, ABILITY): bytes([EARLY_BIRD])})
	   for i, (name, status) in enumerate(EARLY.items()) for who in (0, 1) for k in range(2)},
	**{f"earlyno-{c}": Case(WILD, 0xBF800000 + c, None, 6,
	                        {**LONG, (1, 0x6C): u16(c), (1, ABILITY): bytes([PLAIN_ABILITY])}) for c in range(2, 6)},
	**{f"early-rest-{k}": Case(TRAINER, (0xBFC00000 + 0x3D4C5B7 * k) & 0xFFFFFFFF, None, 6,
	                           {**LONG, (1, HP): u16(60), (1, 0x0C): u16(REST) + u16(33), (1, 0x2C): bytes([10, 35]),
	                            (1, ABILITY): bytes([EARLY_BIRD])}, flags=0x01) for k in range(4)}})

# Abilities at a damaging move's added chance (battle.md, Abilities at an added chance), 300 HP each. The wild Starly with
# Shield Dust (19) or Inner Focus (39), and the player with Serene Grace (32), at the player's moves with a chance of
# each kind; then a faster Starly's Bite beside Tackle at a player with either, and a Starly with Serene Grace.
SHIELD_DUST, SERENE_GRACE, INNER_FOCUS = 19, 32, 39
CHANCES = {"bite": 44, "stomp": 23, "spark": 209, "sting": 40, "ember": 52, "beam": 58, "dizzy": 146, "tail": 231,
           "tomb": 317, "tfang": 422, "claw": 232}
CHANCED = ("bite", "spark", "sting", "ember", "beam", "dizzy", "tail", "tomb", "tfang")
# Three cases of these show no draw between the chance and its double.
SELDOM = {("grace", "ember"), ("grace", "spark"), ("grace", "claw")}
CASES.update({
	**{f"{name}-{m}{k}": Case(WILD, (base + 0x2A3B4C1 * k + 0x51F2B3 * CHANCES[m]) & 0xFFFFFFFF, None, 6,
	                          {**SOLID, **player_move(CHANCES[m]), **FOE_TACKLE, (who, ABILITY): bytes([ability])})
	   for name, moves, who, ability, base in (("dust", CHANCED, 1, SHIELD_DUST, 0xC1000000),
	                                           ("inner", ("bite", "stomp"), 1, INNER_FOCUS, 0xC2000000),
	                                           ("grace", (*CHANCED, "claw"), 0, SERENE_GRACE, 0xC3000000))
	   for m in moves for k in range(9 if (name, m) in SELDOM else 3)},
	**{f"{name}{k}": Case(WILD, (base + 0x3B4C5D3 * k) & 0xFFFFFFFF, None, 6,
	                      {**SOLID, (1, SPEED): u16(30), (1, 0x0C): u16(33) + u16(CHANCES["bite"]),
	                       (1, 0x2C): bytes([30, 30]), (who, ABILITY): bytes([ability])})
	   for name, who, ability, base in (("dust-player", 0, SHIELD_DUST, 0xC4000000),
	                                    ("inner-player", 0, INNER_FOCUS, 0xC5000000),
	                                    ("grace-enemy", 1, SERENE_GRACE, 0xC6000000))
	   for k in range(4)},
})

# The AI's memory of a shown ability (battle.md, The AI's memory of an ability): Geodude, a species with two abilities,
# holds each ability in turn against a trainer's one move under flag 0, so the draws of each choice tell whether the AI
# still guesses. SHOWN: the message names the ability and the guesses end; KEPT: it acts and they go on. `seen-foe`: the
# trainer's shown Static, which changes nothing for its own choices.
GEODUDE, SPLASH, FLAG_ZERO = 74, 150, 0x01
SHOWN = {"static": (STATIC, 33), "point": (38, 33), "spore": (27, 33), "charm": (CUTE_CHARM, 33), "rough": (24, 33),
         "water": (11, 55), "volt": (10, 84), "flash": (18, 52), "motor": (78, 84), "sound": (43, 45),
         "insomnia": (15, 95), "immunity": (17, 77), "limber": (LIMBER, 86), "veil": (41, 261), "tempo": (OWN_TEMPO, 109),
         "oblivious": (OBLIVIOUS, 213), "sturdy": (5, 90), "sync": (28, 86), "colour": (16, 52), "levitate": (LEVITATE, 189),
         "inner": (INNER_FOCUS, 252), "cups": (21, 46)}
KEPT = {"boost": (3, 33), "clear": (CLEAR_BODY, 45), "cutter": (HYPER_CUTTER, 45), "keen": (51, 28), "none": (69, 33)}
SEEN = {(0, 0): u16(GEODUDE), (0, TYPES): bytes([0, 0]), **HUGE, **player_move(SPLASH)}
CASES.update({
	**{f"seen-{name}-{k}": Case(TRAINER, (0x5B000000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, 6,
	                            {**SEEN, (0, ABILITY): bytes([ability]), (1, 0x0C): u16(move) + u16(0),
	                             (1, 0x2C): bytes([35, 0]), **({**MALE, **FEMALE_FOE} if name == "charm" else {})},
	                            flags=FLAG_ZERO)
	   for i, (name, (ability, move)) in enumerate((SHOWN | KEPT).items()) for k in range(2)},
	**{f"seen-foe-{k}": Case(TRAINER, (0x5C000000 + 0x3D4C5B7 * k) & 0xFFFFFFFF, None, 6,
	                         {**SEEN, **player_move(33), (0, ABILITY): bytes([PLAIN_ABILITY]), (1, ABILITY): bytes([STATIC]),
	                          (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])}, flags=FLAG_ZERO) for k in range(2)},
})

# The same as the player's Geodude comes in against Tackle (or Water Gun, which Anticipation tells of): TOLD's message
# ends the guesses, UNTOLD's does not. `seen-out`: Static, shown, leaves by U-turn; `seen-down`: it faints; the member
# after it is guessed at again. `seen-seed`, `seen-role`: the trainer's Worry Seed, the player's Role Play.
TOLD = {"drizzle": (2, 33), "drought": (70, 33), "sand": (45, 33), "snow": (117, 33), "pressure": (46, 33), "mold": (104, 33),
        "forewarn": (108, 33), "anticipate": (107, 55)}
UNTOLD = {"calm": (107, 33), "intimidate": (22, 33), "frisk": (119, 33), "plain": (69, 33)}
ESCAPE_ROPE = 78   # an item that does nothing in a battle
ONIX = 95   # two abilities too; another species, as the recorder tells a newcomer by it
FOE_HUGE = {(1, HP): u16(999), (1, MAX_HP): u16(999)}
CASES.update({
	**{f"seen-in-{name}-{k}": Case(PAIR, (0x5D000000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, 4,
	                               {**FOE_HUGE, (1, 0x0C): u16(move) + u16(0), (1, 0x2C): bytes([35, 0]),
	                                **({(1, HELD_ITEM): u16(ESCAPE_ROPE)} if name == "frisk" else {})},
	                               switch="turn1", player_hp=(400, 400), mine=((GEODUDE, (SPLASH,), ability),),
	                               flags=FLAG_ZERO)
	   for i, (name, (ability, move)) in enumerate((TOLD | UNTOLD).items()) for k in range(2)},
	**{f"seen-out-{k}": Case(TRAINER, (0x5E000000 + 0x3D4C5B7 * k) & 0xFFFFFFFF, None, 5,
	                         {**FOE_HUGE, (0, 0): u16(GEODUDE), (0, TYPES): bytes([0, 0]), (0, SPEED): u16(5),
	                          (0, 0x0C): u16(369), (0, 0x2C): bytes([20]), (0, ABILITY): bytes([24]),
	                          (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])},
	                         switch="baton", player_hp=(400, 400), mine=((ONIX, (SPLASH,), PLAIN_ABILITY),),
	                         flags=FLAG_ZERO) for k in range(2)},
	**{f"seen-down-{k}": Case(PAIR, (0x5F000000 + 0x3D4C5B7 * k) & 0xFFFFFFFF, None, 9,
	                          {**FOE_HUGE, **player_move(SPLASH), (0, 0): u16(GEODUDE), (0, TYPES): bytes([0, 0]),
	                           (0, HP): u16(12), (0, ABILITY): bytes([24]), (1, 0x0C): u16(33) + u16(0),
	                           (1, 0x2C): bytes([35, 0])},
	                          switch="faint", mine=((ONIX, (SPLASH,), PLAIN_ABILITY),), send_after=1000, flags=FLAG_ZERO)
	   for k in range(2)},
	**{f"seen-{name}-{k}": Case(TRAINER, (0x5F800000 + 0x3D4C5B7 * k + 0x51F2B3 * mine) & 0xFFFFFFFF, None, 5,
	                            {**SEEN, **player_move(mine, 20), (0, ABILITY): bytes([PLAIN_ABILITY]),
	                             (1, ABILITY): bytes([STATIC]), (1, 0x0C): u16(foe) + u16(33), (1, 0x2C): bytes([10, 35])},
	                            flags=FLAG_ZERO)
	   for name, mine, foe in (("seed", SPLASH, 388), ("role", ROLE_PLAY, 33)) for k in range(2)},
})

# The leads' abilities of led_state()'s states, which `battle_turns.py led` makes.
LED = ({1: 22}, {1: 108}, {0: 22})

# Trace (battle.md, Trace). `trace-in`: the player's Geodude comes in with it against a foe that holds each ability;
# `boost-in`: it comes in with Speed Boost (battle.md, Rough Skin and Speed Boost).
# `trace-set`: it is written at the first choice, so the turn's first pass finds it; `trace-foe`: the trainer's Pokémon
# has it; `trace-next`: the foe's ability cannot be copied, then a foe with one that can comes in.
TRACE, SPEED_BOOST = 36, 3
TRACED = {"static": STATIC, "drizzle": 2, "sand": 45, "intimidate": 22, "pressure": 46, "forewarn": 108, "frisk": 119,
          "mold": 104, "wonder": 25, "truant": 54, "slow": 112, "download": 88, "flower": 122, "levitate": LEVITATE,
          "multitype": 121, "forecast": 59, "trace": TRACE, "boost": SPEED_BOOST}
CASES.update({
	**{f"trace-in-{name}-{k}": Case(PAIR, (0x61000000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, 4,
	                                {**FOE_HUGE, (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0]),
	                                 (1, ABILITY): bytes([ability])},
	                                switch="turn1", player_hp=(400, 400), mine=((GEODUDE, (SPLASH,), TRACE),),
	                                flags=FLAG_ZERO)
	   for i, (name, ability) in enumerate(TRACED.items()) for k in range(2)},
	**{f"boost-in-{k}": Case(PAIR, (0x64000000 + 0x3D4C5B7 * k) & 0xFFFFFFFF, None, 4,
	                         {**FOE_HUGE, (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])},
	                         switch="turn1", player_hp=(400, 400), mine=((GEODUDE, (SPLASH,), SPEED_BOOST),),
	                         flags=FLAG_ZERO) for k in range(3)},
	**{f"trace-{who}-{name}-{k}": Case(TRAINER, (base + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, 4,
	                                   {**SEEN, **player_move(33), (side, ABILITY): bytes([TRACE]),
	                                    (1 - side, ABILITY): bytes([TRACED[name]]), (1, 0x0C): u16(33) + u16(0),
	                                    (1, 0x2C): bytes([35, 0])}, flags=FLAG_ZERO)
	   for who, side, base in (("set", 0, 0x62000000), ("foe", 1, 0x63000000))
	   for i, name in enumerate(("static", "drizzle", "intimidate", "pressure", "forewarn")) for k in range(2)},
	# The same with the foe's ability there from the battle's start, so its opening has played it (LED's states).
	**{f"trace-led-in-{name}-{k}": Case(led_state({1: TRACED[name]}), (0x65000000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF,
	                                    None, 4, {**FOE_HUGE, (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])},
	                                    switch="turn1", player_hp=(400, 400), mine=((GEODUDE, (SPLASH,), TRACE),),
	                                    flags=FLAG_ZERO)
	   for i, name in enumerate(("intimidate", "forewarn")) for k in range(2)},
	**{f"trace-led-{who}-intimidate-{k}": Case(led_state({1 - side: INTIMIDATE}),
	                                           (0x66000000 + 0x3D4C5B7 * k + 0x51F2B3 * side) & 0xFFFFFFFF, None, 4,
	                                           {**SEEN, **player_move(33), (side, ABILITY): bytes([TRACE]),
	                                            (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])}, flags=FLAG_ZERO)
	   for who, side in (("set", 0), ("foe", 1)) for k in range(2)},
	**{f"trace-next-{k}": Case(TRAINER, (0x64000000 + 0x3D4C5B7 * k) & 0xFFFFFFFF, None, 5,
	                           {**LONG, **player_move(33, 35), (0, ABILITY): bytes([TRACE]), (1, ABILITY): bytes([121]),
	                            (1, HP): u16(5), (1, LEVEL): bytes([2]), (1, 0x0C): u16(33) + u16(0)},
	                           switch="enemy", reserves=((19, (33,), INTIMIDATE),)) for k in range(3)},
})

# A stage lowered on Hyper Cutter (52), Clear Body (29) or White Smoke (73), beside the seen- cases' Growl (battle.md,
# Stat-stage moves): the trainer's Leer; Aurora Beam's chance (62, 10 in 100) with Serene Grace's double; Rock Tomb's
# (317, always).
WHITE_SMOKE, LEER, AURORA_BEAM, ROCK_TOMB = 73, 43, 62, 317
CASES.update({
	f"kept-{name}-{k}": Case(TRAINER, (0x67000000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, turns,
	                         {**SEEN, (0, ABILITY): bytes([ability]), (1, ABILITY): bytes([SERENE_GRACE]),
	                          (1, 0x0C): u16(move) + u16(0), (1, 0x2C): bytes([35, 0])}, flags=FLAG_ZERO)
	for i, (name, ability, move, turns) in enumerate((
		("cutter-leer", HYPER_CUTTER, LEER, 4), ("clear-leer", CLEAR_BODY, LEER, 4), ("smoke-growl", WHITE_SMOKE, GROWL, 4),
		("cutter-aurora", HYPER_CUTTER, AURORA_BEAM, 10), ("clear-tomb", CLEAR_BODY, ROCK_TOMB, 4),
		("cutter-tomb", HYPER_CUTTER, ROCK_TOMB, 4))) for k in range(2)
})
