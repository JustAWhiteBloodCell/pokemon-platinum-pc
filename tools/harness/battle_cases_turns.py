"""battle_turns.py's cases of the turn itself: the order, switches, balls and items, faints, what lasts over turns, and
battlers out of sight."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import (ABILITY, AS_WATER, BALLS, BATTLER_SPEED, Case, CONDITION, DESTINY_BOUND, FLY,  # noqa: E402
                         FOE_TACKLE, FOUR, HEALER, HEALS, HELD_ITEM, HP, LEAF_STORM, LEVEL, LEVITATE, LONG, MAX_HP,
                         MEMENTO, MUD_SLAP, PAIR, PLAYER_FASTER, player_move, PLAYER_SLOWER, PURSUIT, QUICK, SHADOW_FORCE,
                         SLOW, SOLID, SOOTHE_BELL, SPEED, STATUS, STRONG, TRAINER, TWO, TYPES, u16, WILD)

RUN_AWAY = 0x32
CASES = {
	"wild-1": Case(WILD, 0x12345678, None, 8, {}),
	"wild-2": Case(WILD, 0xF2A74DE4, None, 8, {}),
	"wild-3": Case(WILD, 0x0BADF00D, None, 8, {}),
	"wild-force0": Case(WILD, 0x5EED0001, 0, 8, {}),
	"wild-force1": Case(WILD, 0x5EED0002, 1, 5, {}),
	"wild-strong": Case(WILD, 0x5EED0003, None, 8, STRONG),
	**{f"wild-seed{k}": Case(WILD, 0xA0000000 + 0x1234567 * k, None, 8, STRONG) for k in range(8)},
	**{f"wild-long{k}": Case(WILD, 0xC0000000 + 0x3141592 * k, None, 10, LONG) for k in range(6)},
	**{f"run-slow{k}": Case(WILD, 0xE0000000 + 0x1F2E3D4 * k, None, 10, SLOW, True) for k in range(6)},
	**{f"run-slower{k}": Case(WILD, 0xE8000000 + 0x2E3D4C5 * k, None, 10, {**SLOW, (0, 0x06): u16(30)}, True)
	   for k in range(4)},
	"run-fast": Case(WILD, 0xEF000001, None, 2, {**SLOW, (0, 0x06): u16(150)}, True),
	"run-away": Case(WILD, 0xEF000002, None, 2, {**SLOW, (0, 0x27): bytes([RUN_AWAY])}, True),
	**{f"switch{k}": Case(TWO, (0xF1000000 + 0x1357913 * k) & 0xFFFFFFFF, None, 6, LONG, switch="turn1") for k in range(6)},
	**{f"faint{k}": Case(TWO, (0xF8000000 + 0x2468ACE * k) & 0xFFFFFFFF, None, 6, {(0, HP): u16(1), (1, HP): u16(60), (1, MAX_HP): u16(60)},
	   switch="faint") for k in range(6)},
	**{f"faint-slow{k}": Case(TWO, (0xFC000000 + 0x1234567 * k) & 0xFFFFFFFF, None, 6, {(0, HP): u16(1), (1, HP): u16(60),
	   (1, MAX_HP): u16(60), (1, 0x06): u16(200)}, switch="faint") for k in range(4)},
	"trainer-1": Case(TRAINER, 0x12345678, None, 8, {}),
	**{f"trainer-long{k}": Case(TRAINER, 0xD0000000 + 0x2718281 * k, None, 10, {**FOUR, **LONG}) for k in range(6)},
	**{f"trainer-seed{k}": Case(TRAINER, 0xB0000000 + 0x7654321 * k, None, 8, {**FOUR, **STRONG}) for k in range(8)},
	"trainer-2": Case(TRAINER, 0xF2A74DE4, None, 8, {}),
	"trainer-force0": Case(TRAINER, 0x5EED0004, 0, 8, {}),
	"trainer-four": Case(TRAINER, 0x5EED0005, None, 8, FOUR),
	"trainer-strong": Case(TRAINER, 0x5EED0006, None, 8, {**FOUR, **STRONG}),
	**{f"trainer-next{k}": Case(TRAINER, (0x9E000000 + 0x2B7E151 * k) & 0xFFFFFFFF, None, 6, {(1, HP): u16(1), (1, LEVEL): bytes([2]), **{(0, f): u16(200) for f in (HP, MAX_HP)}},
	   switch="enemy") for k in range(6)},
}
NEXT = {(1, HP): u16(1), (1, LEVEL): bytes([2]), **{(0, f): u16(200) for f in (HP, MAX_HP)}}

# The trainer's choice of its next Pokémon (battle.md, The trainer's next Pokémon), against the player's Turtwig: by
# damage (none has a super-effective move: Squirtle's Mega Punch), by type (Pidgey's Peck), and the first of two
# Pidgeys on a tie. With Pidgey out and reserves left, the switch-out test draws before each choice (battle.md, The
# trainer's switch-out test).
RESERVES = {
	"damage": ((19, (33,)), (4, (10,)), (7, (5,))),
	"type": ((4, (10,)), (19, (33,)), (16, (64, 33))),
	"tie": ((16, (64, 33)), (16, (64,)), (19, (33,))),
}
CASES.update({f"trainer-pick-{kind}{k}": Case(TRAINER, (0x7A000000 + 0x1F3B5D7 * (3 * k + i)) & 0xFFFFFFFF, None, 5, NEXT,
                                              switch="enemy", reserves=r)
              for i, (kind, r) in enumerate(RESERVES.items()) for k in range(2)})

# A lead with a super-effective move (Peck against the grass Turtwig) and one reserve: the switch-out test draws from
# the first turn.
CASES.update({f"trainer-lead-peck{k}": Case(TRAINER, (0x3C000000 + 0x2D4F1A3 * k) & 0xFFFFFFFF, None, 6,
                                             {(1, 0x0C): u16(64), (1, LEVEL): bytes([2]), **{(0, f): u16(200) for f in (HP, MAX_HP)}},
                                             switch="enemy", reserves=((16, (64, 33)),)) for k in range(3)})

# Test h: one reserve with Peck, super effective against the Turtwig: a Gastly, immune to the player's Tackle (a draw
# % 2 from the second turn on), or a Geodude, which resists it (% 3). On 0 the trainer switches out.
CASES.update({f"trainer-{name}{k}": Case(TRAINER, (0x6A000000 + 0x3B9ACA07 * k) & 0xFFFFFFFF, None, 5,
                                         {(1, LEVEL): bytes([2]), **{(0, f): u16(200) for f in (HP, MAX_HP)}},
                                         switch="enemy", reserves=((species, (64,)),))
              for name, species in (("immune", 92), ("resist", 74)) for k in range(6)})

# Balls at the wild Starly (catch rate 255, 16 HP), the player's HP raised so the case outlasts its turns: a Poké Ball
# at full HP, a Great Ball at half, an Ultra Ball at 1 HP (a catch value of 255 or more: no draw), a Master Ball.
TOUGH = {(0, f): u16(200) for f in (HP, MAX_HP)}
CASES.update({
	**{f"ball-poke{k}": Case(BALLS, (0x7B000000 + 0x2F1E3D5B * k) & 0xFFFFFFFF, None, 6, TOUGH, ball=4) for k in range(8)},
	**{f"ball-pokeb{k}": Case(BALLS, (0x9E3779B9 * (k + 1)) & 0xFFFFFFFF, None, 6, TOUGH, ball=4) for k in range(8)},
	**{f"ball-tackle{k}": Case(BALLS, (0x6C8E9CF5 * (k + 1)) & 0xFFFFFFFF, 0, 6, TOUGH, ball=4) for k in range(6)},
	**{f"ball-great{k}": Case(BALLS, (0x7C000000 + 0x3E2D1C0B * k) & 0xFFFFFFFF, None, 6, {**TOUGH, (1, HP): u16(8)},
	                          ball=3) for k in range(4)},
	"ball-ultra-hp1": Case(BALLS, 0x7D000001, None, 1, {**TOUGH, (1, HP): u16(1)}, ball=2),
	**{f"ball-master{k}": Case(BALLS, 0x7E000000 + 0x1D3C5B7A * k, None, 1, TOUGH, ball=1) for k in range(3)},
})

# Healing items on the first member (10 of 250 HP at the start) whenever it is hurt, against a Starly forced to Tackle with its attack
# raised and 200 HP; the player fights on the other turns.
HARD = {(1, 0x02): u16(70), (1, HP): u16(200), (1, MAX_HP): u16(200)}
CASES.update({f"heal-{name}{k}": Case(HEALS, (seed * (k + 1)) & 0xFFFFFFFF, 0, 8, HARD, heal=item, player_hp=(10, 250))
              for name, item, seed in (("potion", 17, 0x51ED2701), ("super", 26, 0x52ED2703), ("hyper", 25, 0x53ED2705),
                                       ("max", 24, 0x54ED2707), ("full", 23, 0x55ED2709)) for k in range(2)})

# The trainer's Memento and Leaf Storm against a faster player (speed 60), under flag 0x07: flag 2's
# turn-order test. Wring Out (378, effect 237): the player's at the wild Starly at full and lowered HP; the
# Starly's beside Tackle; the trainer's beside Tackle under flags 0x01, 0x03 and 0x07, at full HP and at half.
WRING_OUT = 378
CASES.update({
	**{f"fast-memento{k}": Case(TRAINER, (0x7D000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                            {(0, BATTLER_SPEED): u16(60), (1, 0x0C): u16(33) + u16(MEMENTO),
	                             (1, 0x2C): bytes([30, 10])},
	                            switch="enemy", flags=0x07)
	   for k in range(8)},
	**{f"fast-lstorm{k}": Case(TRAINER, (0x7D100000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                           {**LONG, (0, BATTLER_SPEED): u16(60), (1, 0x0C): u16(33) + u16(LEAF_STORM),
	                            (1, 0x2C): bytes([30, 5])}, flags=0x07)
	   for k in range(8)},
	**{f"wring-{name}{k}": Case(WILD, (0x7E000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                            {**LONG, **extra})
	   for i, (name, extra) in enumerate((
	       ("player", {**player_move(WRING_OUT, 5), (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])}),
	       ("low", {**player_move(WRING_OUT, 5), (1, HP): u16(9), (1, 0x0C): u16(33) + u16(0),
	                (1, 0x2C): bytes([35, 0])}),
	       ("wild", {(1, 0x0C): u16(WRING_OUT) + u16(33), (1, 0x2C): bytes([5, 35])})))
	   for k in range(6)},
	**{f"wring-ai{flags}-{h}{k}": Case(TRAINER, (0x7E800000 + 0x4D5E6F7 * k + flags * 0x100000 + h * 0x80000)
	                                   & 0xFFFFFFFF, None, 6,
	                                   {**LONG, (1, HP): u16(200 if h == 0 else 100),
	                                    (1, 0x0C): u16(33) + u16(WRING_OUT), (1, 0x2C): bytes([30, 5])},
	                                   flags=flags)
	   for flags in (0x01, 0x03, 0x07) for h in (0, 1) for k in range(3)},
})

# Leaf Storm's flag 2 between its HP limits: the trainer's at 140 of 200 HP against a Normal player, faster
# (speed 60) and slower (speed 1), under flag 0x07.
CASES.update({
	f"order-lstorm-{name}{k}": Case(TRAINER, (0x7D200000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF,
	                                None, 4,
	                                {**LONG, (1, HP): u16(140), (0, TYPES): bytes([0, 0]),
	                                 (0, BATTLER_SPEED): u16(speed), (1, 0x0C): u16(33) + u16(LEAF_STORM),
	                                 (1, 0x2C): bytes([30, 5])}, flags=0x07)
	for i, (name, speed) in enumerate((("fast", 60), ("slow", 1))) for k in range(8)
})

# The weather abilities: a trainer's lead at 1 HP falls to the player's move and a reserve comes in with
# Drizzle (2), Sand Stream (45), Drought (70) or Snow Warning (117). In sand and hail the player Tackles with
# its Attack cut to 1, so the reserve lasts, and the reserve uses Ember: the weather outlasts five turn ends.
# In rain and sun the player uses Ember and the reserve Tackle (the AI's estimate of Ember there is not
# measured).
DRIZZLE, SAND_STREAM, DROUGHT, SNOW_WARNING = 2, 45, 70, 117
CASES.update({
	**{f"weather-{name}{k}": Case(
		TRAINER, (0x8D000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 8,
		{**NEXT, (0, 0x02): u16(1)}, switch="enemy", reserves=((19, (52,), ability),))
	   for i, (name, ability) in enumerate((("sand", SAND_STREAM), ("hail", SNOW_WARNING))) for k in range(4)},
	**{f"weather-{name}{k}": Case(
		TRAINER, (0x8D800000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 4,
		{**NEXT, **player_move(52, 25)}, switch="enemy", reserves=((19, (33,), ability),))
	   for i, (name, ability) in enumerate((("rain", DRIZZLE), ("sun", DROUGHT))) for k in range(4)},
})

# Soft-Boiled (135, effect 32) under flag 2 (0x07): the trainer's Pokémon with it and Tackle, at full HP, at 85% and
# at 50% of 100, faster than the player (speed 200) or slower (5).
CASES.update({f"heal-ai-{name}{k}": Case(TRAINER, (0x9C000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 4,
                                         {**HEALER, (1, HP): u16(hp), (1, 0x06): u16(speed)}, flags=0x07)
              for i, (name, hp, speed) in enumerate((("full", 100, 200), ("high", 85, 200), ("low", 50, 200),
                                                     ("slow", 50, 5)))
              for k in range(5)})
CASES.update({f"heal-ai2-{hp}-{k}": Case(TRAINER, (0x9C800000 + 0x2F4051F * k + hp * 0x10000) & 0xFFFFFFFF, None, 4,
                                         {**HEALER, (1, HP): u16(hp), (1, 0x06): u16(5)}, flags=0x07)
              for hp in (65, 75, 95) for k in range(6)})
CASES.update({f"pursuit-{kind}-{k}": Case(TRAINER, (0xA7000000 + 0x1B2C3D5 * k + kind * 0x100000) & 0xFFFFFFFF,
                                          None, 3, {(0, TYPES): bytes([kind, kind]),
                                                    (1, 0x0C): u16(PURSUIT) + u16(33), (1, 0x2C): bytes([20, 35])},
                                          flags=0x07)
              for kind in (12, 7, 14) for k in range(6)})

# Flag 2's U-turn (battle-moves.md, U-turn): U-turn (369) beside Tackle under flags 0x07, alone, with a reserve
# weaker than the lead (Tackle only), and with a stronger one (Flamethrower, a Chimchar like the lead), the player at full HP
# and at a quarter.
UTURN_BENCH = {"alone": (), "weak": ((390, (33,)),), "strong": ((390, (53,)),)}
CASES.update({f"uturn2-{bench}-{hp}-{k}": Case(
	TRAINER, (0xB7C00000 + 0x1D2E3F5 * k + i * 0x1000 + hp) & 0xFFFFFFFF, None, 3,
	{**LONG, (0, HP): u16(hp), (1, 0x0C): u16(369) + u16(33), (1, 0x2C): bytes([20, 35])},
	switch="enemy", reserves=r, flags=0x07)
	for i, (bench, r) in enumerate(UTURN_BENCH.items()) for hp in (200, 50) for k in range(6)})

# Teleport (100, effect 153; battle.md, Teleport) in a wild battle: the wild Starly with Teleport alone or beside
# Tackle, the player faster or slower; it ends the battle as a run.
CASES.update({f"tele-wild-{name}-{pace}-{k}": Case(
	WILD, (0xB9E00000 + 0x1D2E3F5 * k + i * 0x100 + j) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): moves_, (1, 0x2C): pps, (1, BATTLER_SPEED): u16(speed)})
	for i, (name, moves_, pps) in enumerate((("alone", u16(100) + u16(0), bytes([20, 0])),
	                                         ("tackle", u16(100) + u16(33), bytes([20, 35]))))
	for j, (pace, speed) in enumerate((("fast", 5), ("slow", 60))) for k in range(4)})

# The calling and copying moves in a single battle (battle-moves.md: Mimic; Metronome; Encore; Copycat): each
# beside Tackle for the player against Tackle and Growl, and for the trainer under flags 0x01 and 0x07.
SINGLES_CALLERS = (("mimic", 102), ("metronome", 118), ("encore", 227), ("copycat", 383))
CASES.update({f"sg-{name}-player-{k}": Case(
	TRAINER, (0xBA000000 + 0x1D2E3F5 * k + move * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (0, 0x0C): u16(move) + u16(33), (0, 0x2C): bytes([20, 35]), (1, 0x0C): u16(33) + u16(45),
	 (1, 0x2C): bytes([35, 40])}, flags=0x01)
	for name, move in SINGLES_CALLERS for k in range(6)})
CASES.update({f"sg-{name}-enemy{flags:02x}-{k}": Case(
	TRAINER, (0xBA800000 + 0x1D2E3F5 * k + move * 0x100 + flags) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=flags)
	for name, move in SINGLES_CALLERS for flags in (0x01, 0x07) for k in range(6)})

# Perish Song (195, effect 114; battle-moves.md, Perish Song): the wild Starly's beside Tackle, against the player's
# Tackle, and with the player's Soundproof (43); the player's own at the Starly's Tackle; and the trainer's beside
# Tackle under flags 0x01 and 0x05. Four turns: a count from turn 1 ends at the fourth turn's end.
PERISH_SONG, SOUNDPROOF_ABILITY = 195, 43
CASES.update({
	**{f"perish-{name}-{k}": Case(
		WILD, (0xC2000000 + 0x1D2E3F5 * k + i * 0x100000) & 0xFFFFFFFF, None, 4,
		{**LONG, (1, 0x0C): u16(PERISH_SONG) + u16(33), (1, 0x2C): bytes([5, 35]), **extra})
	   for i, (name, extra) in enumerate((("wild", {}), ("sound", {(0, ABILITY): bytes([SOUNDPROOF_ABILITY])})))
	   for k in range(5)},
	**{f"perish-player-{k}": Case(
		WILD, (0xC2800000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
		{**LONG, **player_move(PERISH_SONG, 5), (1, 0x0C): u16(33), (1, 0x2C): bytes([35])})
	   for k in range(5)},
	**{f"perish-trainer-{flags:x}-{k}": Case(
		TRAINER, (0xC3000000 + 0x1D2E3F5 * k + flags * 0x100) & 0xFFFFFFFF, None, 4,
		{**LONG, (1, 0x0C): u16(PERISH_SONG) + u16(33), (1, 0x2C): bytes([5, 35])}, flags=flags)
	   for flags in (0x01, 0x05) for k in range(5)},
	# A faint from the count with a member left: the player's second member sent in, or the trainer's copy. Both faint
	# together in perish-two, the second 700 to 800 frames after the first, so its record waits 1200.
	**{f"perish-two-{k}": Case(
		TWO, (0xC5000000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 6,
		{**LONG, (1, 0x0C): u16(PERISH_SONG) + u16(33), (1, 0x2C): bytes([5, 35])}, switch="faint", settle=1200)
	   for k in range(5)},
	**{f"perish-reserve-{k}": Case(
		TRAINER, (0xC5800000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 6,
		{**LONG, (1, 0x0C): u16(PERISH_SONG) + u16(33), (1, 0x2C): bytes([5, 35])}, flags=0x01,
		switch="enemy", reserves=((396, (33,)),))
	   for k in range(5)},
})

# Thief (168) and Covet (343), effect 105 (battle-moves-2.md, Thief and Covet): the wild Starly's Covet beside Tackle
# and the trainer's Thief beside Tackle under flag 0x01, the player holding Soothe Bell (218, at +0x78) or
# nothing; and the player's Thief while holding Soothe Bell, which takes nothing.
CASES.update({
	**{f"thief-wild-{held}-{k}": Case(
		WILD, (0xBB000000 + 0x1D2E3F5 * k + held * 0x100) & 0xFFFFFFFF, None, 4,
		{**LONG, (1, 0x0C): u16(343) + u16(33), (1, 0x2C): bytes([25, 35]), (0, HELD_ITEM): u16(held)})
	   for held in (0, SOOTHE_BELL) for k in range(5)},
	**{f"thief-trainer-{held}-{k}": Case(
		TRAINER, (0xBB800000 + 0x1D2E3F5 * k + held * 0x100) & 0xFFFFFFFF, None, 4,
		{**LONG, (1, 0x0C): u16(168) + u16(33), (1, 0x2C): bytes([25, 35]), (0, HELD_ITEM): u16(held)}, flags=0x01)
	   for held in (0, SOOTHE_BELL) for k in range(5)},
	**{f"thief-player-{k}": Case(
		WILD, (0xBC000000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
		{**LONG, (0, 0x0C): u16(168) + u16(33), (0, 0x2C): bytes([25, 35]), (0, HELD_ITEM): u16(SOOTHE_BELL)})
	   for k in range(5)},
})

# Quick Attack (98, effect 103, priority +1; battle.md, Turn order): the slower player's in slot 0, the slower Starly's
# or the trainer's Pokémon's beside Tackle, and both at one speed, where the priorities differ on a tie.
ENEMY_QUICK = {(1, 0x0C): u16(33) + u16(QUICK), (1, 0x2C): bytes([30, 30])}
CASES.update({
	**{f"quick-player{k}": Case(WILD, (0x5D000000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 8,
	                            {**LONG, **player_move(QUICK), (0, SPEED): u16(5)}) for k in range(4)},
	**{f"quick-enemy{k}": Case(WILD, (0x5E000000 + 0x2E3F4A7 * k) & 0xFFFFFFFF, None, 8,
	                           {**LONG, **ENEMY_QUICK, (1, SPEED): u16(5)}) for k in range(4)},
	**{f"quick-trainer{k}": Case(TRAINER, (0x5F000000 + 0x3F4A5B9 * k) & 0xFFFFFFFF, None, 8,
	                             {**LONG, **ENEMY_QUICK, (1, SPEED): u16(5)}) for k in range(4)},
	# Both knock the player out: Quick Attack, weaker than Mega Punch (5, plain, 80), wins only with flag 1's +2 more
	# for a knock-out by effect 103 (battle.md, Quick Attack).
	**{f"quick-ko{k}": Case(TRAINER, (0x61000000 + 0x5B6C7DF * k) & 0xFFFFFFFF, None, 1,
	                        {(0, HP): u16(1), (1, 0x0C): u16(5) + u16(QUICK), (1, 0x2C): bytes([15, 30])})
	   for k in range(4)},
	**{f"quick-tie{k}": Case(WILD, (0x60000000 + 0x4A5B6CB * k) & 0xFFFFFFFF, None, 8,
	                         {**LONG, **player_move(QUICK), (0, SPEED): u16(30), (1, SPEED): u16(30)}) for k in range(4)},
})

# Seismic Toss (69, effect 87: damage equal to the user's level) for the player against the wild Starly with Tackle in
# both slots, and for the Starly beside Tackle; against 12 HP, so it knocks the Starly out.
TOSS = 69
CASES.update({
	**{f"fixed-player{k}": Case(WILD, (0x76000000 + 0x2A3B4C1 * k) & 0xFFFFFFFF, None, 8,
	                            {**LONG, **player_move(TOSS), (1, 0x0C): u16(33) + u16(33)}) for k in range(6)},
	**{f"fixed-enemy{k}": Case(WILD, (0x77000000 + 0x3B4C5D3 * k) & 0xFFFFFFFF, None, 8,
	                           {**LONG, (1, 0x0C): u16(33) + u16(TOSS), (1, 0x2C): bytes([30, 30])}) for k in range(6)},
	**{f"fixed-ko{k}": Case(WILD, (0x78000000 + 0x4C5D6E5 * k) & 0xFFFFFFFF, None, 4,
	                        {**player_move(TOSS), (1, HP): u16(12)}) for k in range(6)},
})

# Future Sight (248, effect 148: the damage worked out at use lands on the slot two turns' ends later; it fails while
# one is due). For the player against the wild Starly with Tackle, every turn; for the trainer's Pokemon beside Tackle.
FUTURE_SIGHT = 248
CASES.update({
	**{f"future-player{k}": Case(WILD, (0x2A000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                             {**LONG, **player_move(FUTURE_SIGHT, 20), (1, 0x0C): u16(33) + u16(33),
	                              (1, 0x2C): bytes([30, 30])}) for k in range(6)},
	**{f"future-trainer{k}": Case(TRAINER, (0x2B000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                              {**LONG, (1, 0x0C): u16(33) + u16(FUTURE_SIGHT), (1, 0x2C): bytes([30, 20])})
	   for k in range(6)},
})

# Wrap (35) and Bind (20), effect 42: the target is held for 2-5 turn ends, losing a sixteenth each. Wrap for the
# player against the wild Starly with Tackle in both slots, Bind for the Starly beside Tackle, and Wrap for the
# trainer's Pokémon beside Tackle, so the trainer's switch-out test meets a held battler too. 200 HP.
WRAP, BIND = 35, 20
CASES.update({
	**{f"wrap-player{k}": Case(WILD, (0x8B800000 + 0x2A3B4C1 * k) & 0xFFFFFFFF, None, 8,
	                           {**LONG, **player_move(WRAP), **FOE_TACKLE}) for k in range(6)},
	**{f"wrap-enemy{k}": Case(WILD, (0x8C800000 + 0x3B4C5D3 * k) & 0xFFFFFFFF, None, 8,
	                          {**LONG, (1, 0x0C): u16(33) + u16(BIND), (1, 0x2C): bytes([30, 30])}) for k in range(6)},
	**{f"wrap-trainer{k}": Case(TRAINER, (0x8D800000 + 0x4C5D6E5 * k) & 0xFFFFFFFF, None, 8,
	                            {**LONG, (1, 0x0C): u16(33) + u16(WRAP), (1, 0x2C): bytes([30, 30])}) for k in range(6)},
})

# Bide (117, effect 26): the player's against the wild Starly with Tackle in both slots, and the Starly's beside Tackle.
# 300 HP; seven or eight turns, so a Bide starts again after its release.
BIDE = 117
CASES.update({
	**{f"bide-player{k}": Case(WILD, (0x94800000 + 0x2A3B4C1 * k) & 0xFFFFFFFF, None, 7,
	                           {**SOLID, **player_move(BIDE), **FOE_TACKLE}) for k in range(6)},
	**{f"bide-enemy{k}": Case(WILD, (0x95800000 + 0x3B4C5D3 * k) & 0xFFFFFFFF, None, 8,
	                          {**SOLID, (1, 0x0C): u16(33) + u16(BIDE), (1, 0x2C): bytes([30, 10])}) for k in range(6)},
})

# Counter (68, effect 89) and Mirror Coat (243, effect 144): the player's against the wild Starly with Tackle (33,
# physical), Gust (16, special), Growl (45, status) or Tackle beside Gust; and the Starly's beside Tackle.
COUNTER, MIRROR_COAT, GUST, GROWL = 68, 243, 16, 45
CASES.update({
	f"counter-{name}{k}": Case(WILD, (0x96800000 + 0x2A3B4C1 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                           {**SOLID, **player_move(move), (1, 0x0C): u16(a) + u16(b)})
	for i, (name, move, a, b) in enumerate((
		("tackle", COUNTER, 33, 33), ("gust", COUNTER, GUST, GUST), ("growl", COUNTER, GROWL, GROWL),
		("mixed", COUNTER, 33, GUST), ("coat-gust", MIRROR_COAT, GUST, GUST),
		("coat-tackle", MIRROR_COAT, 33, 33), ("coat-mixed", MIRROR_COAT, 33, GUST)))
	for k in range(4)
})
CASES.update({
	f"counter-enemy{k}": Case(WILD, (0x97800000 + 0x3B4C5D3 * k) & 0xFFFFFFFF, None, 6,
	                          {**SOLID, **player_move(33, 35), (1, 0x0C): u16(33) + u16(COUNTER),
	                           (1, 0x2C): bytes([30, 20])}) for k in range(6)
})

# The trainer AI with Counter beside Tackle, and beside Mirror Coat and Tackle, under flags 0-1 and 0-2: the
# player Tackles (physical), Gusts (special) or Growls (power 0) every turn.
CASES.update({
	f"counter-ai-{fname}-{pname}{'-coat' if coat else ''}{k}": Case(
		TRAINER, (0x98000000 + 0x4D5E6F7 * k + (6 * i + 2 * j + coat) * 0x100000) & 0xFFFFFFFF, None, 6,
		{**LONG, **player_move(pmove, 35),
		 (1, 0x0C): u16(33) + u16(COUNTER) + (u16(MIRROR_COAT) if coat else b""),
		 (1, 0x2C): bytes([30, 20, 20] if coat else [30, 20])}, flags=flags)
	for i, (fname, flags) in enumerate((("f01", 0x03), ("f012", 0x07)))
	for j, (pname, pmove) in enumerate((("tackle", 33), ("gust", GUST), ("growl", GROWL)))
	for coat in (0, 1) for k in range(3)
})

# The trainer's bag items (battle.md, The trainer's items): two Potions (17), a Full Restore (23), an X Attack
# (57), a Burn Heal (19) and a Super Potion (26), the trainer's Pokémon hurt or burned as each needs.
POTION, FULL_RESTORE, X_ATTACK, BURN_HEAL, SUPER_POTION = 17, 23, 57, 19, 26
CASES.update({
	f"items-{name}{k}": Case(TRAINER, (0x9A000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
	                         {**LONG, **player_move(33, 35), **extra}, items=items)
	for i, (name, items, extra) in enumerate((
		("potions", (POTION, POTION), {(1, HP): u16(170)}),
		("potion-near", (POTION,), {(1, HP): u16(185)}),
		("restore", (FULL_RESTORE,), {(1, HP): u16(45)}),
		("xattack", (X_ATTACK,), {}),
		("burnheal", (BURN_HEAL,), {(1, 0x6C): bytes([0x10])}),
		("mixed", (SUPER_POTION, X_ATTACK, POTION), {(1, HP): u16(150)})))
	for k in range(3)
})

# Which slots the trainer looks at: an item in slot 1 or 2 alone, and two Potions, with one, two or three
# Pokémon (copies of the first as reserves).
CASES.update({
	f"items-gate-{name}-p{size}-{k}": Case(TRAINER, (0x9B000000 + 0x4D5E6F7 * k + (8 * i + size) * 0x100000)
	                                       & 0xFFFFFFFF, None, 6, {**LONG, **player_move(33, 35), (1, HP): u16(150)},
	                                       items=items, switch="enemy" if size > 1 else "",
	                                       reserves=((390, (10, 43)),) * (size - 1))
	for i, (name, items) in enumerate((("slot1", (0, POTION)), ("slot2", (0, 0, POTION)),
	                                    ("potions", (POTION, POTION)), ("xslot1", (0, X_ATTACK))))
	for size in (1, 2, 3) for k in range(2)
})

# The slots after a faint: the trainer's first Pokémon, level 2 so the player gains no level, at 5 HP falls to the player's Tackle, and a copy comes in with
# an X Attack in slot 1 or 2 (two or three Pokémon), or in slot 0 (the copy's first turn out).
CASES.update({
	f"items-faint-{name}-p{size}-{k}": Case(TRAINER, (0x9C000000 + 0x4D5E6F7 * k + (8 * i + size) * 0x100000)
	                                        & 0xFFFFFFFF, None, 6, {**LONG, **player_move(33, 35), (1, HP): u16(5),
	                                                    (1, LEVEL): bytes([2])}, items=items, switch="enemy", reserves=((390, (10, 43)),) * (size - 1))
	for i, (name, items, sizes) in enumerate((("x0", (X_ATTACK,), (2,)), ("x1", (0, X_ATTACK), (2, 3)),
	                                           ("x2", (0, 0, X_ATTACK), (3,))))
	for size in sizes for k in range(2)
})

# The other X items: each on the first turn, and the stage it raises.
CASES.update({
	f"items-x{item}-{k}": Case(TRAINER, (0x9D000000 + 0x4D5E6F7 * k + item * 0x100000) & 0xFFFFFFFF, None, 2,
	                           {**LONG, **player_move(33, 35), (1, HP): u16(150)}, items=(item,))
	for item in (58, 59, 60, 61, 62) for k in range(2)
})

# Roar (46) and Whirlwind (18), effect 28, by the player at the trainer's Pokemon in a single battle, the trainer
# with two reserves (Pidgey with Tackle, Rattata with Tackle): each use that hits forces a switch, the newcomer
# picked by draws over the party. With the player at level 2, below the trainer's, a level draw comes first.
# At the wild Starly the battle ends; with the player at level 1 and the Starly at 60, the level draw fails often.
# Only the player's HP is raised: a battler's edit would not reach its party entry, which a switch reads back.
ROAR, WHIRLWIND = 46, 18
STEALTH_ROCK = 446
BATON_PASS = 226
VITAL_THROW = 233
WITHDRAW = 110
FOCUSED = 0x100000   # the condition word's Focus Energy bit (battle-moves-2.md, Focus Energy)
PHAZED = ((16, (33,)), (19, (33,)))
PLAYER_LONG = {(0, f): u16(200) for f in (HP, MAX_HP)}
CASES.update({
	**{f"roar-trainer{k}": Case(TRAINER, (0x2F000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                            {**PLAYER_LONG, **player_move(ROAR, 20)}, switch="enemy", reserves=PHAZED) for k in range(6)},
	**{f"roar-whirl{k}": Case(TRAINER, (0x30000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                          {**PLAYER_LONG, **player_move(WHIRLWIND, 20)}, switch="enemy", reserves=PHAZED)
	   for k in range(4)},
	**{f"roar-wild{k}": Case(WILD, (0x32000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 4,
	                         {**PLAYER_LONG, **player_move(ROAR, 20)}) for k in range(4)},
	**{f"roar-wildlow{k}": Case(WILD, (0x33000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                            {**PLAYER_LONG, **player_move(WHIRLWIND, 20), (0, LEVEL): bytes([1]),
	                             (1, LEVEL): bytes([60])}) for k in range(6)},
	# The trainer's lead with Roar in slot 0, forced, at the player with two more members, copies of the first
	# with Tackle (a Turtwig and a Chimchar): each Roar that hits picks one of them by draws over the party.
	# At the trainer's level 2, below the player's, a level test comes first. The trainer's AI flags are 0:
	# its scores for Roar at a side with a member to come in are not measured.
	**{f"roar-mine{k}": Case(TRAINER, (0x36000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, 0, 6,
	                         {(1, 0x0C): u16(ROAR), (1, 0x2C): bytes([20])}, player_hp=(200, 200),
	                         mine=((387, (33,)), (390, (33,))), flags=0) for k in range(6)},
	**{f"roar-minelow{k}": Case(TRAINER, (0x37000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, 0, 6,
	                            {(1, 0x0C): u16(ROAR), (1, 0x2C): bytes([20]), (1, LEVEL): bytes([2])},
	                            player_hp=(200, 200), mine=((387, (33,)), (390, (33,))), flags=0)
	   for k in range(6)},
	# Flag 0 alone: the trainer's lead with Stealth Rock beside Tackle. Stealth Rock loses 10 at a side with
	# no member to come in, so with the player alone the AI picks Tackle; with two more members both score the
	# same.
	**{f"rocks-{name}{k}": Case(TRAINER, (0x38000000 + 0x4D5E6F7 * k + (name == "mine") * 0x1000000)
	                            & 0xFFFFFFFF, None, 4,
	                            {(1, 0x0C): u16(STEALTH_ROCK), (1, 0x0E): u16(33), (1, 0x2C): bytes([20]),
	                             (1, 0x2D): bytes([35])}, player_hp=(200, 200), mine=mine, flags=1)
	   for name, mine in (("alone", ()), ("mine", ((387, (33,)), (390, (33,))))) for k in range(6)},
	# The AI's own choice of Roar beside Tackle at the player with two more members, under flag 0, flags 0
	# and 1, and the rival's own flags 0, 1 and 5 (0x23): flag 0 has no term for it there, flag 1 none.
	**{f"roar-ai{flags:x}-{k}": Case(TRAINER, (0x39000000 + 0x4D5E6F7 * k + flags * 0x10000) & 0xFFFFFFFF,
	                                 None, 4,
	                                 {(1, 0x0C): u16(ROAR), (1, 0x0E): u16(33), (1, 0x2C): bytes([20]),
	                                  (1, 0x2D): bytes([35])}, player_hp=(200, 200),
	                                 mine=((387, (33,)), (390, (33,))), flags=flags)
	   for flags in (0x01, 0x03, 0x23) for k in range(6)},
	# The trainer's lead with Baton Pass in slot 0, forced, two reserves behind it: the one it passes to comes
	# in as after a faint. With its Attack at +2 and Defence at -2, or confused with Focus Energy, what
	# passes. The player's slot 0 is Withdraw: a faint would raise its level, which sets its HP from the
	# party's own stats.
	**{f"baton-{name}{k}": Case(TRAINER, (0x3A000000 + 0x4D5E6F7 * k + i * 0x1000000) & 0xFFFFFFFF, 0, 5,
	                            {(1, 0x0C): u16(BATON_PASS), (1, 0x2C): bytes([20]), (0, 0x0C): u16(WITHDRAW),
	                             **extra},
	                            switch="enemy", reserves=PHAZED, player_hp=(200, 200), flags=0)
	   for i, (name, extra) in enumerate((("plain", {}),
	                                      ("stages", {(1, 0x19): bytes([8]), (1, 0x1A): bytes([4])}),
	                                      ("confused", {(1, 0x70): (7 | FOCUSED).to_bytes(4, "little")})))
	   for k in range(4)},
	# Flag 2's term for Roar beside Tackle, by how long the player's battler has been in, at 200 HP against
	# the trainer's at 200, with two more members; and with the player's Attack at +3.
	**{f"roar-flag2{name}{flags:x}-{k}": Case(
		TRAINER, (0x3E000000 + 0x4D5E6F7 * k + flags * 0x10000 + i) & 0xFFFFFFFF, None, 8,
		{(1, 0x0C): u16(ROAR), (1, 0x0E): u16(33), (1, 0x2C): bytes([20]), (1, 0x2D): bytes([35]),
		 (1, HP): u16(200), (1, MAX_HP): u16(200), **extra},
		player_hp=(200, 200), mine=((387, (33,)), (390, (33,))), flags=flags)
	   for i, (name, extra) in enumerate((("", {}), ("-raised", {(0, 0x19): bytes([9])})))
	   for flags in (0x04, 0x07) for k in range(4)},
	# Vital Throw beside Tackle for the trainer's lead, forced or chosen by its AI under flags 0x01 and
	# 0x03, both sides at 200 HP: the refused moves by use (battle-moves.md).
	**{f"vital-{name}{k}": Case(TRAINER, (0x3F000000 + 0x4D5E6F7 * k + i * 0x1000000) & 0xFFFFFFFF, forced, 5,
	                            {(1, 0x0C): u16(VITAL_THROW), (1, 0x0E): u16(33), (1, 0x2C): bytes([10]),
	                             (1, 0x2D): bytes([35]), (1, HP): u16(200), (1, MAX_HP): u16(200)},
	                            player_hp=(200, 200), flags=flags)
	   for i, (name, forced, flags) in enumerate((("forced", 0, 0), ("ai1-", None, 0x01),
	                                              ("ai3-", None, 0x03)))
	   for k in range(4)},
	# The player's Baton Pass in its slot 0 to its second member, a Chimchar with Tackle, against the
	# trainer's lead at 200 HP: plain, with Attack +2 and Defence -2, and confused for 7 turns with Focus
	# Energy.
	**{f"baton-mine-{name}{k}": Case(TRAINER, (0x3D000000 + 0x4D5E6F7 * k + i * 0x1000000) & 0xFFFFFFFF,
	                                 None, 5,
	                                 {(0, 0x0C): u16(BATON_PASS), (0, 0x2C): bytes([20]), (1, HP): u16(200),
	                                  (1, MAX_HP): u16(200), **extra},
	                                 switch="baton", player_hp=(200, 200), mine=((390, (33,)),), flags=0)
	   for i, (name, extra) in enumerate((("plain", {}),
	                                      ("stages", {(0, 0x19): bytes([8]), (0, 0x1A): bytes([4])}),
	                                      ("confused", {(0, 0x70): (7 | FOCUSED).to_bytes(4, "little")})))
	   for k in range(4)},
	# The wild Starly's Roar in its slot 0, forced, at the player: below the player's level it draws the level
	# test; at 60, not.
	**{f"roar-atplayer{k}": Case(WILD, (0x34000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, 0, 6,
	                             {**PLAYER_LONG, (1, 0x0C): u16(ROAR), (1, 0x2C): bytes([20])})
	   for k in range(6)},
	**{f"roar-atplayerhigh{k}": Case(TWO, (0x35000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, 0, 4,
	                                 {**PLAYER_LONG, (1, 0x0C): u16(ROAR), (1, 0x2C): bytes([20]),
	                                  (1, LEVEL): bytes([60])}) for k in range(4)},
	**{f"roar-low{k}": Case(TRAINER, (0x31000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	                        {**PLAYER_LONG, **player_move(ROAR, 20), (0, LEVEL): bytes([2])}, switch="enemy",
	                        reserves=PHAZED) for k in range(6)},
})

# Flag 2's Baton Pass (battle-moves.md, Baton Pass): the trainer's lead with Baton Pass and Tackle under flags 0x07,
# two reserves behind it, its Attack at +3, +2 or none and its HP 100%, 65% or 50%, slower or faster than the player.
CASES.update({f"pass2-{stage}-{hp}-{speed}-{k}": Case(
	TRAINER, (0xC1000000 + 0x1D2E3F5 * k + stage * 0x10000 + hp * 0x100 + speed) & 0xFFFFFFFF, None, 3,
	{(1, 0x0C): u16(BATON_PASS) + u16(33), (1, 0x2C): bytes([20, 35]), (1, 0x19): bytes([stage]),
	 (1, HP): u16(hp * 2), (1, MAX_HP): u16(200), (1, 0x06): u16(speed), (0, 0x0C): u16(WITHDRAW)},
	switch="enemy", reserves=PHAZED, player_hp=(200, 200), flags=0x07)
	for stage in (9, 8, 6) for hp in (100, 65, 50) for speed in (5, 300) for k in range(2)})

# Dive (291, effect 255; battle-moves-2.md, Dive): the player's against the wild Starly's Tackle and against its Surf;
# the wild Starly's beside Tackle against the player's Tackle; the trainer's beside Tackle under flags 0x01 and 0x03.
DIVE, SURF = 291, 57
CASES.update({
	**{f"dive-{name}{k}": Case(WILD, (0xF0000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 8,
	                           {**LONG, **extra})
	   for i, (name, extra) in enumerate((
	       ("player", {**player_move(DIVE, 10), (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0])}),
	       ("surf", {**player_move(DIVE, 10), (1, 0x0C): u16(SURF) + u16(0), (1, 0x2C): bytes([15, 0])}),
	       ("wild", {(1, 0x0C): u16(DIVE) + u16(33), (1, 0x2C): bytes([10, 35])})))
	   for k in range(6)},
	**{f"dive-ai{flags}-{k}": Case(TRAINER, (0xF0800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                               None, 8, {**LONG, (1, 0x0C): u16(33) + u16(DIVE), (1, 0x2C): bytes([30, 10])},
	                               flags=flags)
	   for flags in (0x01, 0x03) for k in range(6)},
})

# What else meets a hidden battler (battle-moves-2.md, What misses a hidden battler): the player's Fly, going up first,
# against the wild Starly's one move of another kind, and the player confused as it goes up and strikes.
AT_HIDDEN = {"thunderwave": 86, "toxic": 92, "leechseed": 73, "confuseray": 109, "sing": 47, "swagger": 207,
             "doubleslap": 3, "roar": 46, "taunt": 269, "meanlook": 212, "gigadrain": 202,
             "nightshade": 101, "willowisp": 261, "swift": 129, "attract": 213, "disable": 50, "encore": 227,
             "yawn": 281, "superfang": 162, "guillotine": 12, "counter": 68}
CASES.update({f"hidden-{name}-{k}": Case(
	WILD, (0xC8000000 + 0x4D5E6F7 * k + i * 0x10000) & 0xFFFFFFFF, None, 3,
	{**LONG, **player_move(FLY, 10), **AS_WATER, **PLAYER_FASTER, (1, 0x0C): u16(move) + u16(0), (1, 0x2C): bytes([10, 0])})
	for i, (name, move) in enumerate(AT_HIDDEN.items()) for k in range(3)})
CASES.update({f"hidden-user-{name}-confused-{k}": Case(
	WILD, (0xC8800000 + 0x4D5E6F7 * k + move * 0x100) & 0xFFFFFFFF, None, 6,
	{**LONG, **player_move(move, 10), **AS_WATER, (0, 0x70): struct.pack("<I", 7), (1, 0x0C): u16(33) + u16(0),
	 (1, 0x2C): bytes([35, 0])}) for name, move in (("fly", FLY), ("shadow", SHADOW_FORCE)) for k in range(6)})

# Dream Eater (138, effect 8; battle-moves-2.md, Dream Eater): the player's at 100 of 200 HP against the wild Starly's
# Tackle, the Starly asleep or awake; the trainer's beside Tackle under flags 0x01, 0x05 and 0x07, the player asleep
# or awake, the trainer's battler burned or well.
DREAM_EATER = 138
CASES.update({
	**{f"dream-{name}{k}": Case(WILD, (0xF3000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 5,
	                            {**LONG, **player_move(DREAM_EATER, 15), (0, HP): u16(100),
	                             (1, 0x0C): u16(33) + u16(0), (1, 0x2C): bytes([35, 0]), **extra})
	   for i, (name, extra) in enumerate((("asleep", {(1, 0x6C): struct.pack("<I", 7)}), ("awake", {})))
	   for k in range(6)},
	**{f"dream-ai{flags}-{name}{k}": Case(TRAINER, (0xF3800000 + 0x4D5E6F7 * k + flags * 0x100000 + i * 0x10000)
	                                      & 0xFFFFFFFF, None, 4,
	                                      {**LONG, (1, 0x0C): u16(33) + u16(DREAM_EATER), (1, 0x2C): bytes([35, 15]),
	                                       **player_move(33), **extra}, flags=flags)
	   for flags in (0x01, 0x05, 0x07)
	   for i, (name, extra) in enumerate((("asleep", {(0, 0x6C): struct.pack("<I", 7)}),
	                                      ("burned", {(0, 0x6C): struct.pack("<I", 7), (1, 0x6C): struct.pack("<I", 0x10)}),
	                                      ("awake", {})))
	   for k in range(4)},
})

# A run, a ball, a potion or a switch while a battler has a status or is confused (battle.md, An action
# that is not a move): the action draws as without it, the foe's move and the turn's end as ever.
AILING = {"sleep": (STATUS, 3), "poison": (STATUS, 0x08), "burn": (STATUS, 0x10), "freeze": (STATUS, 0x20),
          "paralysis": (STATUS, 0x40), "toxic": (STATUS, 0x80), "confusion": (CONDITION, 4)}
ACTIONS = {"run": Case(WILD, 0, None, 5, SLOW, True), "ball": Case(BALLS, 0, None, 4, TOUGH, ball=4),
           "heal": Case(HEALS, 0, 0, 4, HARD, heal=17, player_hp=(10, 250)),
           "switch": Case(TWO, 0, None, 4, LONG, switch="turn1")}
CASES.update({f"ailing-{act}-{name}{who}-{k}": case._replace(
	seed=(0xB7000000 + 0x3D4C5B7 * k + 0x51F2B3 * n + 0x10203 * i + who * 0x777) & 0xFFFFFFFF,
	edits={**case.edits, (who, at): value.to_bytes(4, "little")})
	for n, (act, case) in enumerate(ACTIONS.items()) for i, (name, (at, value)) in enumerate(AILING.items())
	for who in (0, 1) for k in range(2)})

# The same with a foe whose one move asks whether it is the last to act (battle-moves.md, Protect and Detect;
# battle-moves-2.md, Magic Coat): Protect, Detect, Endure and Magic Coat after the player's action.
ASKING = {"protect": 182, "detect": 197, "endure": 203, "coat": 277}
CASES.update({f"lastact-{act}-{name}-{k}": case._replace(
	seed=(0xBE000000 + 0x3D4C5B7 * k + 0x51F2B3 * n + 0x10203 * move) & 0xFFFFFFFF,
	edits={**case.edits, (1, 0x0C): u16(move) + u16(0) * 3, (1, 0x2C): bytes([10, 0, 0, 0])})
	for n, (act, case) in enumerate(ACTIONS.items()) for name, move in ASKING.items() for k in range(2)})
# And the player's, as the trainer's X item takes the foe's turn; Magic Coat for that turn alone, as its bounce of the
# trainer's Growl after it is not measured.
CASES.update({f"lastact-item-{name}-{k}": Case(
	TRAINER, (0xBE800000 + 0x3D4C5B7 * k + 0x10203 * move) & 0xFFFFFFFF, None, 1 if name == "coat" else 3,
	{**LONG, **player_move(move, 10)}, items=(58,))
	for name, move in ASKING.items() for k in range(2)})

# The same beside a condition with no counter: cursed, infatuated with the other, focused, identified, raging, bound by
# Destiny Bond (battle-moves.md).
BOUND = {"curse": (0x10000000,) * 2, "love": (0x20000, 0x10000), "focus": (0x100000,) * 2,
         "identified": (0x20000000,) * 2, "rage": (0x800000,) * 2, "bond": (DESTINY_BOUND,) * 2}
CASES.update({f"bound-{act}-{name}{who}-{k}": case._replace(
	seed=(0xB8000000 + 0x3D4C5B7 * k + 0x51F2B3 * n + 0x10203 * i + who * 0x777) & 0xFFFFFFFF, turns=3,
	edits={**case.edits, (who, CONDITION): value[who].to_bytes(4, "little")})
	for n, (act, case) in enumerate(ACTIONS.items()) for i, (name, value) in enumerate(BOUND.items())
	for who in (0, 1) for k in range(1)})

# The actions at equal speeds and with speed stages (battle.md, An action that is not a move): the speeds and the stages
# of the player and the foe; in "tied" the stages make unequal speeds equal, in "raw" a run's test would turn on them.
SPEED_STAGE = 0x18 + 3
SPEEDS = {"equal": (100, 100, 6, 6), "tied": (50, 100, 8, 6), "raw": (50, 100, 12, 6), "low": (150, 100, 0, 6),
          "foe": (90, 100, 6, 0)}
CASES.update({f"speeds-{act}-{name}-{k}": case._replace(
	seed=(0xB9000000 + 0x3D4C5B7 * k + 0x51F2B3 * n + 0x10203 * i) & 0xFFFFFFFF,
	edits={**case.edits, (0, 0x06): u16(mine), (1, 0x06): u16(foe), (0, SPEED_STAGE): bytes([up]),
	       (1, SPEED_STAGE): bytes([down])})
	for n, (act, case) in enumerate(ACTIONS.items()) for i, (name, (mine, foe, up, down)) in enumerate(SPEEDS.items())
	for k in range(4)})
CASES.update({f"vanish-{act}-{name}-{k}": case._replace(
	seed=(0xBC000000 + 0x3D4C5B7 * k + 0x51F2B3 * n + 0x10203 * move) & 0xFFFFFFFF, turns=1, hidden=True,
	player_hp=(100, 250) if act == "heal" else (),
	edits={**case.edits, (1, 0x0C): u16(move) + u16(0) + u16(0) + u16(0), (1, 0x2C): bytes([10, 0, 0, 0])})
	for n, (act, case) in enumerate(ACTIONS.items()) if act != "ball"
	for name, move in (("fly", FLY), ("shadow", SHADOW_FORCE), ("dig", 91)) for k in range(4)})

# Future Sight landing on a wild foe that may be away (battle-moves-2.md, What misses a hidden battler).
CASES.update({f"away-future-{name}-{order}-{k}": Case(
	WILD, (0xBD000000 + 0x3D4C5B7 * k + 0x10203 * move + 0x51F2B3 * i) & 0xFFFFFFFF, None, 8,
	{**LONG, **player_move(FUTURE_SIGHT, 15), (1, 0x0C): u16(move) + u16(0) * 3, (1, 0x2C): bytes([10, 0, 0, 0]),
	 **AS_WATER, **speeds})
	for name, move in (("fly", FLY), ("shadow", SHADOW_FORCE), ("dig", 91))
	for i, (order, speeds) in enumerate((("first", PLAYER_FASTER), ("last", PLAYER_SLOWER))) for k in range(2)})

# The player's switch in a trainer battle (battle.md, Switching), on the first turn.
CASES.update({f"tswitch-{name}-{k}": Case(PAIR, (0xBA000000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, 5,
	{**FOUR, **LONG}, switch="turn1", flags=flags)
	for i, (name, flags) in enumerate({"none": 0, "basic": 1, "seven": 7}.items()) for k in range(4)})

# A faint at the turn's end by poison, a burn, a curse or Leech Seed (battle.md, A faint at the turn's end): the fighter
# with a member to send in, in a wild and in a trainer battle, or the wild foe, or the trainer's with a member left.
LOSSES = {"poison": (STATUS, 0x08), "burn": (STATUS, 0x10), "curse": (CONDITION, 0x10000000), "seed": (0x80, None)}
FALLS = {"mine-wild": (0, Case(TWO, 0, None, 4, LONG, switch="faint", send_after=1000)),
         "mine-trainer": (0, Case(PAIR, 0, None, 4, {**FOUR, **LONG}, switch="faint", send_after=1000, flags=1)),
         "foe-wild": (1, Case(WILD, 0, None, 4, LONG, closing=True)),
         "foe-trainer": (1, Case(TRAINER, 0, None, 4, {**FOUR, **LONG}, switch="enemy", flags=1, player_hp=(200, 200)))}
CASES.update({f"endfaint-{who}-{name}-{k}": case._replace(
	seed=(0xBB000000 + 0x3D4C5B7 * k + 0x51F2B3 * n + 0x10203 * i) & 0xFFFFFFFF,
	edits={**case.edits, (side, HP): u16(25), (side, at): (value or 0x04 | 1 - side).to_bytes(4, "little")})
	for n, (who, (side, case)) in enumerate(FALLS.items()) for i, (name, (at, value)) in enumerate(LOSSES.items())
	for k in range(3) if who != "foe-trainer" or name in ("poison", "burn")})
CASES.update({f"recoilfaint-{name}-{k}": case._replace(
	seed=(0xBC800000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, edits={**case.edits, **extra})
	for i, (name, (case, extra)) in enumerate({
		"mine-wild": (FALLS["mine-wild"][1], {**player_move(38, 20), (0, HP): u16(1)}),
		"mine-trainer": (FALLS["mine-trainer"][1], {**player_move(38, 20), (0, HP): u16(1)}),
		"foe-wild": (FALLS["foe-wild"][1], {(1, 0x0C): u16(38) + u16(0), (1, HP): u16(1), (1, SPEED): u16(200)}),
	}.items()) for k in range(4)})

# A Ghost's Curse whose cost, half of 200 HP, knocks its user out (battle-moves.md, Curse): all of its HP, or more than
# is left, by either side, moving first or last, with a member behind or none.
CURSE, GHOST = 174, 7
CURSERS = {**FALLS, "foe-last": (1, Case(TRAINER, 0, None, 4, {**FOUR, **LONG, (1, LEVEL): bytes([2])}, flags=1, closing=True)),
           "mine-last": (0, Case(WILD, 0, None, 4, LONG))}
CASES.update({f"cursefaint-{who}-{order}-{hp}-{k}": case._replace(
	seed=(0xC2000000 + 0x3D4C5B7 * k + 0x51F2B3 * n + 0x10203 * i + hp) & 0xFFFFFFFF,
	edits={**case.edits, **speeds, (side, HP): u16(hp), (side, TYPES): bytes([GHOST, GHOST]),
	       **(player_move(CURSE, 10) if side == 0 else
	          {(1, 0x0C): u16(CURSE) + u16(0) * 3, (1, 0x2C): bytes([10, 0, 0, 0])})})
	for n, (who, (side, case)) in enumerate(CURSERS.items())
	for i, (order, speeds) in enumerate((("fast", PLAYER_FASTER), ("slow", PLAYER_SLOWER)))
	for hp in (100, 1) for k in range(2)})

# Aftermath (106; battle.md, Aftermath): its holder at 5 HP (the player's at 1) knocked out by a move that touches or
# does not, beside Damp or Magic Guard, by a strike of Fury Attack (31) or by Seismic Toss (69), or by poison; and a toucher at 1 HP, which
# falls after it, with a member behind on either side or none.
AFTERMATH, DAMP, MAGIC_GUARD = 106, 6, 98
HOLDER = {**LONG, (1, ABILITY): bytes([AFTERMATH]), (1, HP): u16(5), **player_move(33, 35), **PLAYER_FASTER}
MINE = {**LONG, (0, ABILITY): bytes([AFTERMATH]), (0, HP): u16(1), (1, 0x0C): u16(33) * 4, **PLAYER_SLOWER}
WEAK = {(0, HP): u16(1)}
TOUCHED = Case(WILD, 0, None, 3, HOLDER, closing=True)
AFTERMATHS = {
	"touch": TOUCHED, "gust": TOUCHED._replace(edits={**HOLDER, **player_move(16, 35)}),
	"damp": TOUCHED._replace(edits={**HOLDER, (0, ABILITY): bytes([DAMP])}),
	"guard": TOUCHED._replace(edits={**HOLDER, (0, ABILITY): bytes([MAGIC_GUARD])}),
	"fury": TOUCHED._replace(edits={**HOLDER, **player_move(31, 20)}),
	"toss": TOUCHED._replace(edits={**HOLDER, **player_move(69, 20)}),
	"poison": TOUCHED._replace(edits={**HOLDER, **player_move(45, 35), (1, STATUS): bytes([8])}),
	"both-wild": Case(WILD, 0, None, 3, {**HOLDER, **WEAK}, closing=True),
	"both-trainer": Case(TRAINER, 0, None, 3, {**HOLDER, **WEAK, **FOUR}, closing=True, flags=1),
	"both-mine-next": Case(PAIR, 0, None, 3, {**HOLDER, **WEAK, **FOUR}, closing=True, flags=1),
	"both-foe-next": Case(TRAINER, 0, None, 3, {**HOLDER, **WEAK, **FOUR}, closing=True, flags=1,
	                      reserves=((390, (10, 43)),)),
	"touch-foe-next": Case(TRAINER, 0, None, 2, {**HOLDER, **FOUR, (1, LEVEL): bytes([2])}, switch="enemy", flags=1),
	"mine": Case(WILD, 0, None, 3, MINE, settle=1500),
	"mine-next": Case(TWO, 0, None, 3, MINE, switch="faint", send_after=1000),
	"mine-both": Case(WILD, 0, None, 3, {**MINE, (1, HP): u16(1)}, closing=True),
	"mine-both-next": Case(TWO, 0, None, 3, {**MINE, (1, HP): u16(1)}, closing=True),
}
CASES.update({f"aftermath-{name}-{k}": case._replace(
	seed=(0xC3000000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF)
	for i, (name, case) in enumerate(AFTERMATHS.items()) for k in range(3)})

# Counter, Metal Burst (368), Bide, U-turn (369), Seismic Toss (69), Super Fang (162) and Endeavor (283) by the player at a foe
# whose ability answers a touch: Aftermath as they knock it out, and Rough Skin (24) or Static (9) at one that stands (battle.md,
# The touch at moves with their own damage). `next`: a member behind on both sides. `mine`: the trainer's U-turn at the player's.
METAL_BURST, U_TURN = 368, 369
ANSWERS = {"after": (AFTERMATH, 1), "rough": (24, 200), "static": (9, 200)}
FOE_TOUCHES = {(1, 0x0C): u16(33) * 4, (1, 0x2C): bytes([30] * 4)}
TOUCHERS = {"counter": (COUNTER, 2), "metal": (METAL_BURST, 2), "bide": (BIDE, 4), "uturn": (U_TURN, 2), "toss": (69, 3), "fang": (162, 3), "endeavor": (283, 2)}
CASES.update({f"answer-{move}-{name}-{k}": Case(
	WILD, (0xC5000000 + 0x3D4C5B7 * k + 0x51F2B3 * i + 0x10203 * j) & 0xFFFFFFFF, None, turns,
	{**LONG, **player_move(number, 20), **FOE_TOUCHES, **PLAYER_SLOWER, (1, ABILITY): bytes([ability]), (1, HP): u16(hp)},
	closing=name == "after")
	for i, (move, (number, turns)) in enumerate(TOUCHERS.items()) for j, (name, (ability, hp)) in enumerate(ANSWERS.items())
	if (move, name) != ("endeavor", "after") for k in range(3)})
# The mover with too little HP to stand: both fall to Aftermath, and the mover alone to Rough Skin after an ordinary hit too.
# The foe that falls is of level 2, as in OUTLASTS.
CASES.update({f"answer-{move}-{name}-low-{k}": Case(
	TWO if name == "rough" else PAIR, (0xC5800000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, turns,
	{**LONG, **player_move(number, 20), **FOE_TOUCHES, **PLAYER_SLOWER, (1, ABILITY): bytes([ability]), (1, HP): u16(hp),
	 (0, HP): u16(24), **({(1, LEVEL): bytes([2])} if name == "after" else {})},
	closing=name == "after", flags=1, switch="faint" if name == "rough" else "", send_after=2400)
	for i, (move, (number, turns)) in enumerate({**TOUCHERS, "tackle": (33, 2)}.items())
	for name, (ability, hp) in ANSWERS.items() if name != "static" and (move, name) != ("endeavor", "after") for k in range(2)})
# The mover first and down to Rough Skin: the foe's move goes at nothing.
CASES.update({f"answer-{move}-first-low-{k}": Case(
	TWO, (0xC8000000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, 2,
	{**LONG, **player_move(number, 20), **FOE_TOUCHES, **PLAYER_FASTER, (1, ABILITY): bytes([24]), (1, HP): u16(200), (0, HP): u16(20)},
	flags=1, switch="faint", send_after=2400)
	for i, (move, number) in enumerate({"tackle": 33, "uturn": U_TURN}.items()) for k in range(2)})
CASES.update({f"answer-uturn-{name}-next{low}-{k}": Case(
	TRAINER, (0xC6000000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, 2,
	{**LONG, **player_move(U_TURN, 20), (1, ABILITY): bytes([ability]), (1, HP): u16(hp), **({(0, HP): u16(20)} if low else {})},
	switch="baton", player_hp=(20 if low else 200, 200), flags=1, mine=((390, (33,)),), reserves=((19, (33,)),))
	for i, (name, (ability, hp)) in enumerate(ANSWERS.items()) for low in ("", "-low") for k in range(2)})
CASES.update({f"answer-uturn-{name}-mine-{k}": Case(
	PAIR, (0xC7000000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, 2,
	{**LONG, (0, ABILITY): bytes([ability]), (0, HP): u16(hp), (1, 0x0C): u16(U_TURN) + u16(0) * 3, (1, 0x2C): bytes([20])},
	switch="faint", send_after=2400, flags=1, reserves=((19, (33,)), (390, (52, 33))))
	for i, (name, (ability, hp)) in enumerate(ANSWERS.items()) for k in range(2)})

# The turn's end after a knock-out that leaves the fallen side a member (battle.md, Fainting): the one left standing
# with poison, a burn, a curse, the fallen one's Leech Seed, or sand (201) the fallen one called first; the player
# after the trainer's falls, a wild foe or a trainer's after the player's falls. And a player with no member left,
# at 5 HP, which poison takes after the trainer's has fallen.
# The trainer's that falls is of level 2, so that the player gains no level: that would work from its entry's HP. The
# trainer's that stands has Run Away in place of Shed Skin.
OUTLASTS = {"foe-trainer": (0, Case(TRAINER, 0, None, 2, {**FOUR, **LONG, (1, LEVEL): bytes([2])}, switch="enemy", flags=1)),
            "mine-wild": (1, FALLS["mine-wild"][1]._replace(send_after=2000)),
            "mine-trainer": (1, FALLS["mine-trainer"][1]._replace(
	            send_after=2000, edits={**FOUR, **LONG, (1, ABILITY): bytes([RUN_AWAY])}))}
SANDED = {0: {(1, 0x0C): u16(201) + u16(0) * 3, (1, 0x2C): bytes([10, 0, 0, 0]), (1, SPEED): u16(200), (0, SPEED): u16(100)},
          1: {**player_move(201, 10), **PLAYER_FASTER}}
CASES.update({f"outlast-{who}-{name}-{k}": case._replace(
	seed=(0xC4000000 + 0x3D4C5B7 * k + 0x51F2B3 * n + 0x10203 * i) & 0xFFFFFFFF,
	edits={**case.edits, (1 - side, HP): u16(1), (side, SPEED): u16(200), **({(1, 0x0C): u16(33) * 4} if side == 1 else {}),
	       **(SANDED[side] if name == "sand" else
	          {(side, LOSSES[name][0]): (LOSSES[name][1] or 0x04 | 1 - side).to_bytes(4, "little")})})
	for n, (who, (side, case)) in enumerate(OUTLASTS.items()) for i, name in enumerate((*LOSSES, "sand"))
	for k in range(2)})
CASES.update({f"outlast-last-{k}": Case(
	TRAINER, (0xC4800000 + 0x3D4C5B7 * k) & 0xFFFFFFFF, None, 3,
	{**LONG, **FOUR, **PLAYER_FASTER, (0, HP): u16(5), (0, STATUS): bytes([8]), (1, HP): u16(1), (1, LEVEL): bytes([2])},
	closing=True, flags=1,
	reserves=((390, (10, 43)),)) for k in range(3)})

# The same end (battle.md, Fainting) with a bad poison or Speed Boost (3) on the one left
# standing; with Speed Boost on the trainer's next one; and with a survivor at 5 HP that its poison takes after the
# player's Pokémon has fallen: a wild foe, a trainer's last and a trainer's with one behind.
SPEED_BOOST = 3
KEPT_UP = {"toxic": {STATUS: bytes([0x80])}, "boost": {ABILITY: bytes([SPEED_BOOST])}}
CASES.update({f"atend-{who}-{name}-{k}": case._replace(
	seed=(0xC5000000 + 0x3D4C5B7 * k + 0x51F2B3 * n + 0x10203 * i) & 0xFFFFFFFF,
	edits={**case.edits, (1 - side, HP): u16(1), (side, SPEED): u16(200), **({(1, 0x0C): u16(33) * 4} if side == 1 else {}),
	       **{(side, at): value for at, value in extra.items()}})
	for n, (who, (side, case)) in enumerate(OUTLASTS.items()) for i, (name, extra) in enumerate(KEPT_UP.items())
	for k in range(2)})
CASES.update({f"atend-next-boost-{k}": FALLS["foe-trainer"][1]._replace(
	seed=(0xC5800000 + 0x3D4C5B7 * k) & 0xFFFFFFFF, reserves=((390, (10, 43), SPEED_BOOST),),
	edits={**FALLS["foe-trainer"][1].edits, (1, HP): u16(1), (0, SPEED): u16(200)}) for k in range(2)})
DYING = {(0, HP): u16(1), (1, HP): u16(5), (1, STATUS): bytes([8]), (1, ABILITY): bytes([RUN_AWAY]), (1, SPEED): u16(200), (1, 0x0C): u16(33) * 4}
CASES.update({f"atend-dies-{name}-{k}": case._replace(
	seed=(0xC5C00000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, edits={**case.edits, **DYING})
	for i, (name, case) in enumerate({
		"wild": Case(TWO, 0, None, 3, LONG, switch="faint", send_after=3000, closing=True),
		"trainer": Case(PAIR, 0, None, 3, {**FOUR, **LONG}, switch="faint", send_after=3000, closing=True, flags=1),
		"behind": Case(PAIR, 0, None, 3, {**FOUR, **LONG}, switch="faint", send_after=3000, flags=1,
		               reserves=((390, (10, 43)),)),
	}.items()) for k in range(2)})

# The counts that run at the turn's end, over a knock-out: the wild foe at 999 HP uses the move once and else Tackle,
# the player's first falls at 4 HP and its second uses Tackle, or Ember at Light Screen.
COUNTED = {"reflect": 115, "lightscreen": 113, "safeguard": 219, "taunt": 269, "encore": 227, "disable": 50, "wish": 273,
           "sand": 201, "hail": 258, "rain": 240, "sun": 241, "future": 248, "yawn": 281, "perish": 195}
CASES.update({f"counts-{name}-{k}": Case(
	TWO, (0xC6000000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, 9,
	{(1, HP): u16(700), (1, MAX_HP): u16(999), (0, HP): u16(4), (1, SPEED): u16(200), (1, 0x0C): u16(move) + u16(33),
	 (1, 0x2C): bytes([1, 35]), **(player_move(52, 25) if name == "lightscreen" else {})},
	switch="faint", send_after=1600) for i, (name, move) in enumerate(COUNTED.items()) for k in range(4)})

# The trainer's switch out at equal speeds (battle.md, The switch out): the levitate cases' lead and Rattata, the player
# as fast as the lead, or as the Rattata at level 2 (speeds 5 to 12).
CASES.update({f"tieswitch-{name}-{k}": Case(TRAINER, (0xBD800000 + 0x4D5E6F7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, 6,
	{**LONG, **player_move(MUD_SLAP, 10), (1, 0x0C): u16(33), (1, LEVEL): bytes([2]), (0, SPEED): u16(speed),
	 (1, SPEED): u16(lead)}, switch="enemy", reserves=((19, (52,), LEVITATE),))
	for i, (name, speed, lead) in enumerate((("lead", 100, 100), *((f"next{v}", v, 100) for v in range(5, 13))))
	for k in range(6 if name == "lead" else 2)})

# The same switch to a Starly with Speed Boost (3) and Ember, which Mud-Slap does not touch (battle.md, Rough Skin and Speed Boost).
CASES.update({f"boost-trainer-{k}": Case(TRAINER, (0xBDC00000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	{**LONG, **player_move(MUD_SLAP, 10), (1, 0x0C): u16(33), (1, LEVEL): bytes([2]), (0, SPEED): u16(100),
	 (1, SPEED): u16(100)}, switch="enemy", reserves=((396, (52,), 3),)) for k in range(4)})

# A faint at the turn's end by sand (201) or hail (258), which the other side calls (battle.md, A faint at the turn's
# end); the player calling it is Steel and Ice, which neither hurts.
SKIES = (("sand", 201), ("hail", 258))
SPARED = {(0, TYPES): bytes([8, 15]), (1, 0x0C): u16(45) + u16(0) * 3}
CASES.update({f"skyfaint-{who}-{name}-{k}": case._replace(
	send_after=1600,
	seed=(0xBF000000 + 0x3D4C5B7 * k + 0x51F2B3 * n + 0x10203 * i) & 0xFFFFFFFF,
	edits={**case.edits, (side, HP): u16(20),
	       **({**player_move(move, 10), **SPARED} if side == 1
	          else {(1, 0x0C): u16(move) + u16(0) * 3, (1, 0x2C): bytes([10])})})
	for n, (who, (side, case)) in enumerate(FALLS.items()) for i, (name, move) in enumerate(SKIES)
	for k in range(3)})

# Future Sight's end (battle-moves.md, Future Sight): the trainer's at a Dark, a Fighting and a Psychic player; a
# landing that knocks out; and one on a slot, or from a user, that poison emptied at the same turn's end.
CASES.update({f"foreseen-type{t}-{k}": Case(TRAINER, (0xC0000000 + 0x3D4C5B7 * k + 0x51F2B3 * t) & 0xFFFFFFFF, None, 4,
	{**LONG, (0, TYPES): bytes([t, t]), (1, 0x0C): u16(FUTURE_SIGHT) + u16(0) * 3, (1, 0x2C): bytes([20])}, flags=0)
	for t in (17, 1, 14) for k in range(3)})
CASES.update({f"foreseen-{end}-{who}-{k}": case._replace(
	seed=(0xC0800000 + 0x3D4C5B7 * k + 0x51F2B3 * n + 0x10203 * i) & 0xFFFFFFFF, turns=5,
	edits={**case.edits, **extra(side), **(player_move(FUTURE_SIGHT, 20) if (side == 1) == (end != "user") else
	       {(1, 0x0C): u16(FUTURE_SIGHT) + u16(0) * 3, (1, 0x2C): bytes([20])})})
	for n, (who, (side, case)) in enumerate(FALLS.items()) for i, (end, extra) in enumerate({
		"ko": lambda s: {(s, HP): u16(1)},
		"slot": lambda s: {(s, HP): u16(75), (s, STATUS): bytes([0x08])},
		"user": lambda s: {(s, HP): u16(75), (s, STATUS): bytes([0x08])}}.items()) for k in range(2)})

# U-turn (369) that knocks its target out with a member to send (battle-moves.md, U-turn): the player's at a wild foe,
# and the trainer's, with one reserve or two, at the player's lead with a second member.
CASES.update({f"uturnko-wild{hp}-{k}": Case(WILD, (0xC1000000 + 0x3D4C5B7 * k + hp) & 0xFFFFFFFF, None, 2,
	{**LONG, **player_move(369, 20), (1, HP): u16(hp)}, switch="baton", closing=True, player_hp=(200, 200),
	mine=((390, (33,)),)) for hp in (1, 200) for k in range(3)})
CASES.update({f"uturnko-next-{k}": Case(TRAINER, (0xC1400000 + 0x3D4C5B7 * k) & 0xFFFFFFFF, None, 3,
	{**LONG, **player_move(369, 20), (1, HP): u16(1)}, switch="baton", player_hp=(200, 200), flags=1,
	mine=((390, (33,)),), reserves=((19, (33,)),)) for k in range(4)})
CASES.update({f"uturnko-foe{len(reserves)}-{k}": Case(PAIR, (0xC1800000 + 0x3D4C5B7 * k + 0x51F2B3 * len(reserves))
	& 0xFFFFFFFF, None, 4, {**LONG, (0, HP): u16(1), (1, 0x0C): u16(369) + u16(0) * 3, (1, 0x2C): bytes([20])},
	switch="faint", send_after=2400, flags=1, reserves=reserves)
	for reserves in (((19, (33,)),), ((19, (33,)), (390, (52, 33)))) for k in range(4)})
