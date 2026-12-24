#!/usr/bin/env python3
"""Whole turns of the game's battles, recorded for the engine to replay (docs/re/battle.md, "The engine's turn").

	battle_turns.py record ROM [--out FILE] [--cases PREFIX]   play every case below (or those named PREFIX...) in the game; write the start and each turn's end
	battle_turns.py compare ROM               record, then run the engine's battle_turn_test on the record (built first by
	                                          tools/check.py), which plays each turn from the same start and seed

	battle_turns.py ball ROM                  a ball at a foe away with a two-turn move is refused (through run.sh)

Run record and compare with the host's Python: each case runs in its own process through tools/harness/run.sh.

Each case starts from ai-wild-interp.dst or ai-trainer-interp.dst (battle_ai.py states), or the `state` command's
two-wild-interp.dst and balls-wild-interp.dst, 5 frames before the enemy's choice. It writes the case's battler
fields, pins the battle generator, and presses A every second: the player uses slot 0 every turn, or in a run case
touches Run every second, or in a ball case throws its ball once the choice is made; a forced case writes the enemy's
slot on every frame (battle_force.force_enemy). A turn ends when the next turn's choice makes its first draw, or 300
frames (the case's tail) after a battler's HP reaches 0, or 900 frames after the last draw in a run or ball case (the player got away,
first 2, or held by Mean Look, -1, or caught it, first 3). Recorded per turn: the
generator before that draw, both battlers, and who used a move first. Interpreter (exec and write hooks); about a
minute a case, several at once. Prints numbers and ids only."""
import argparse
import multiprocessing
import os
import struct
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE, ENEMY, STATES, force_enemy  # noqa: E402
from nds import ROOT, Nds, lcg_draws, jobs  # noqa: E402
from battle_doubles import COUNTERS, IVS, MOVE_EFFECTS, MOVES, PERSONALITY, PP, growth, party_match  # noqa: E402

WORK = ROOT / ".harness" / "work"
HERE = Path(__file__).resolve().parent
# The draws that open a choice: a wild one's, a trainer's, and the trainer's switch-out test before it (battle.md).
CHOICE_LRS = {0x02260E1B, 0x0221FC97, 0x0221FE13, 0x02223CA7, 0x02223BC1, 0x02223DD3, 0x02224023}
CRIT_LR = 0x0225AF91
OPENING_LR = 0x0224C6D5               # the turn's four opening draws return here (battle.md, A whole turn)
# The speeds the last compare stored, a word per battler (battle-moves.md, Gyro Ball).
COMPARED = BATTLERS - 0x2D40 + 0x21F0
TRAINER_ITEMS = 0x39C   # in the AI's work area: the trainer's four bag items (u16), the first trainer's
TRAINER_SIZE = 0x3CD    # and its party's size as the battle began, which opens the later slots
FLAGS_STORED = 0x0221FCDA             # the instruction after the trainer choice stores its flags word
AI_FLAGS_AT = (BATTLE_RNG - 0x2448 + 0x30, 0x360)   # pointer to the AI's work area, and the flags word in it
TYPES, ABILITY, LEVEL, HP, MAX_HP = 0x24, 0x27, 0x34, 0x4C, 0x50
RUN_BUTTON = (128, 178)   # the bottom screen's Run, as touched
TRAINER, WILD = "ai-trainer-interp.dst", "ai-wild-interp.dst"
TWO = "two-wild-interp.dst"   # made by `battle_turns.py state ROM`: a wild battle with two party members
PAIR = "pair-trainer-interp.dst"   # made by it too: a trainer's battle with two party members and the whole menu
BALLS = "balls-wild-interp.dst"   # the same with 30 each of Poké, Great, Ultra and Master Balls in the bag
BAG_BALLS = 0x0227E7E0 + 0x6BC    # the bag's ball pocket in RAM (saves.md); the battle copies the bag as it begins
# The bottom screen's Bag, its ball pocket, each ball's place by item (Master 1 to Poké 4) and Use, as touched.
BAG_BUTTON, BALL_POCKET, USE_BUTTON = (40, 175), (190, 50), (110, 172)
BALL_AT = {4: (64, 30), 3: (190, 30), 2: (64, 80), 1: (190, 80)}
HEALS = "heals-wild-interp.dst"   # balls-wild-interp.dst's start with 30 each of five healing items as well
BAG_MEDICINE = 0x0227E7E0 + 0x51C
# The HP/PP pocket, each healing item's place (Potion, Super, Hyper and Max Potion, Full Restore) and the first member.
HEAL_POCKET, FIRST_MEMBER = (64, 50), (64, 40)
FIGHT_BUTTON, FIRST_MOVE = (128, 90), (64, 40)
HEAL_AT = {17: (64, 30), 26: (190, 30), 25: (64, 80), 24: (190, 80), 23: (64, 125)}
SHAKE_LR = 0x0224A939
PARTY = 0x0227E250            # party entry 0 in RAM, in the save's layout; the count is the word before it
POKEMON_BUTTON, SECOND_MEMBER, SHIFT_BUTTON, NEXT_BUTTON = (215, 175), (190, 40), (128, 90), (128, 60)
KEEP_BUTTON = (128, 140)   # "Keep battling", under the question to switch before the trainer's next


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
	                    # screen
	reserves: tuple = ()  # with "enemy": the trainer's members after the first, each a copy with (species, moves)
	                      # and, as a third item, its ability
	ball: int = 0         # throw this ball's item every turn in place of A
	heal: int = 0         # use this item on the first member on every turn that begins with it hurt, else A
	player_hp: tuple = ()  # the first member's HP and maximum HP in every copy of its entry, before anything else
	flags: int | None = None  # the trainer AI's flags word, written over the trainer's at every choice
	mine: tuple = ()  # the player's members after the first, each a copy of it with (species, moves)
	items: tuple = ()  # the trainer's bag items, up to four, written over its own (the AI's work area + 0x39C)
	compared: bool = False  # record the speeds the last compare stored (Gyro Ball, battle-moves.md)
	tail: int = 300   # frames run after a battler's HP reaches 0 when the fallen holds a Destiny Bond, until both
	                  # sides' HP are 0 (a fall with no bond waits `settle`)
	terrain: int | None = None  # the battle's terrain word (battle +0x2400), written over the battle's
	settle: int = 300   # frames run after a faint with no bond before the record, the experience given by then
	send_after: int = 450  # with "faint": frames from the last draw to the touches that send the member in
	closing: bool = False  # a wild foe's faint is recorded as the battle's memory is freed (CLOSING_WAIT)
	hidden: bool = False   # the record begins at the menu after the wild foe has gone away with its two-turn move


def u16(v: int) -> bytes:
	return v.to_bytes(2, "little")


STRONG = {(0, LEVEL): bytes([30]), (0, 0x02): u16(60), (1, HP): u16(120), (1, MAX_HP): u16(120)}
LONG = {(i, f): u16(200) for i in (0, 1) for f in (HP, MAX_HP)}   # many turns before anyone faints
HUGE = {(i, f): u16(999) for i in (0, 1) for f in (HP, MAX_HP)}   # more still, under a growing hurt
SLOW = {**LONG, (0, 0x06): u16(50), (1, 0x06): u16(100)}   # the player slower: a run draws
RUN_AWAY = 0x32
FOUR = {(1, 0x0C): u16(10) + u16(43) + u16(33) + u16(45), (1, 0x2C): bytes([30, 30, 30, 30])}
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

# Stat-stage moves (battle.md, Stat stages): the player uses one in slot 0 every turn, raising its own stage or
# lowering the wild Starly's, eight turns, past the limit for most; or the Starly, or the trainer's Pokémon, has stat
# moves beside Tackle, so its choice and the stages change the damage, the order and the hits.
def player_move(move: int, pp: int = 40) -> dict:
	return {(0, 0x0C): u16(move), (0, 0x2C): bytes([pp])}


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
YAWN = 281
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
# Yawn's place at the turn's end: the player's Yawn at the wild Starly with Future Sight and Tackle, so that a
# landing and a sleep meet at one end.
CASES.update({f"yawn-future{k}": Case(WILD, (0x73C00000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 10,
                                      {**LONG, **player_move(YAWN, 20), (1, 0x0C): u16(248) + u16(33),
                                       (1, 0x2C): bytes([20, 35])})
              for k in range(12)})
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
# Levitate in the switch-out test's flags: a reserve with Ember and Levitate (written into its entry), behind
# a lead with Tackle, against the player's Mud-Slap: a Rattata, which Ground touches but Levitate lifts, so
# test h draws for it; a Gastly too; and the same Rattata with its own Run Away, where nothing draws.
MUD_SLAP, LEVITATE, RUN_AWAY = 189, 26, 50
CASES.update({f"levitate-{name}{k}": Case(TRAINER, (0x78000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF,
                                          None, 6, {**LONG, **player_move(MUD_SLAP, 10), (1, 0x0C): u16(33),
                                                    (1, LEVEL): bytes([2])},
                                          switch="enemy", reserves=((species, (52,), ability),))
              for i, (name, species, ability) in enumerate((("rattata", 19, LEVITATE),
                                                            ("gastly", 92, LEVITATE),
                                                            ("plain", 19, RUN_AWAY)))
              for k in range(6)})
# Petal Dance (80, effect 27): the player's at the wild Starly's Tackle; the Starly's beside Tackle at the
# player's Tackle; the trainer's beside Tackle under flags 0x01, 0x03 and 0x07; and the player's with Own
# Tempo.
PETAL_DANCE, OWN_TEMPO = 80, 20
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
# Whirlpool (250, effect 261) and Leaf Storm (437, effect 204): the player's at the wild Starly's Tackle; the
# Starly's beside Tackle; the trainer's beside Tackle under flags 0x01, 0x03 and 0x07.
WHIRLPOOL, LEAF_STORM = 250, 437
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
# Memento (262, effect 168): the trainer's beside Tackle, a copy behind sent in after the faint, under flags
# 0x01, 0x03 and 0x07.
MEMENTO = 262
CASES.update({
	f"memento-ai{flags}-{k}": Case(TRAINER, (0x7A800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
	                               None, 6, {(1, 0x0C): u16(33) + u16(MEMENTO), (1, 0x2C): bytes([30, 10])},
	                               switch="enemy", flags=flags)
	for flags in (0x01, 0x03, 0x07) for k in range(6)
})
# The trainer's Memento and Leaf Storm against a faster player (speed 60), under flag 0x07: flag 2's
# turn-order test. Wring Out (378, effect 237): the player's at the wild Starly at full and lowered HP; the
# Starly's beside Tackle; the trainer's beside Tackle under flags 0x01, 0x03 and 0x07, at full HP and at half.
WRING_OUT = 378
BATTLER_SPEED = 0x06  # the battler's speed, as SPEED for the Quick Attack cases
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
# SolarBeam (76, effect 151), Last Resort (387, effect 246) and Role Play (272, effect 178): the player's at
# the wild Starly's Tackle; the Starly's beside Tackle; the trainer's beside Tackle under flags 0x01, 0x03 and
# 0x07.
SOLARBEAM, LAST_RESORT, ROLE_PLAY = 76, 387, 272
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
STATIC, LIMBER, BURNED, GUST = 9, 7, 0x10, 16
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
CUTE_CHARM, GENDER = 56, 0x7E
MALE = {(0, GENDER): bytes([0]), (0, PERSONALITY): bytes([0xF0])}
FEMALE_FOE = {(1, GENDER): bytes([1]), (1, PERSONALITY): bytes([0x10])}
MALE_FOE = {(1, GENDER): bytes([0]), (1, PERSONALITY): bytes([0xF0])}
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
# Soundproof (43): the wild Starly holds it and the player uses a sound move every turn: Growl (45), Sing
# (47), Supersonic (48), Screech (103) and Hyper Voice (304), and Growl from a player with Mold Breaker
# (104); and a trainer's Pokémon with Tackle and Growl, or Tackle and Hyper Voice, chooses under flag 0x01
# at a player made a Whismur (293, which has Soundproof alone), and with Growl at the Turtwig given
# Soundproof (the AI reads the species' ability: it chooses Growl).
SOUNDPROOF, MOLD_BREAKER, HYPER_VOICE = 43, 104, 304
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
# Water Spout (323, effect 190): the player's every turn at a wild Pokemon, at 200, 120 or 3 of 200 HP.
WATER_SPOUT = 323
CASES.update({f"spout-{hp}-{k}": Case(WILD, (0x8F700000 + 0x4D5E6F7 * k + hp * 0x100) & 0xFFFFFFFF, None, 4,
                                      {**HUGE, (0, HP): u16(hp), (0, MAX_HP): u16(200),
                                       **player_move(WATER_SPOUT, 5)})
              for hp in (200, 120, 3) for k in range(3)})
# Wish (273, effect 179): the player's every turn at a wild Pokemon, from 60 or 200 of 200 HP; and a trainer's
# Pokemon with Wish and Tackle at 60 of 200 HP under flags 0x01 and 0x07.
WISH = 273
CAMOUFLAGE = 293
TERRAIN = BATTLE_RNG - 0x2448 + 0x2400   # the battle's terrain word (battle-moves.md, Camouflage)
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
# Aqua Ring (392) and Jump Kick (26) beside Tackle under flags 0x07: the trainer's Pokemon at 200, 70 or 50 of 200
# HP (flag 2's Aqua Ring line is 30%).
CASES.update({f"r221-{name}-{hp}-{k}": Case(
	TRAINER, (0x8FB00000 + 0x4D5E6F7 * k + move * 0x1000 + hp) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, HP): u16(hp), (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([20, 35]), **player_move(33)},
	flags=0x07)
	for name, move in (("aquaring", 392), ("jumpkick", 26)) for hp in (200, 70, 50) for k in range(3)})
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
HEATPROOF, NO_GUARD, MOLD_BREAKER, MEGA_KICK, GROWL = 85, 99, 104, 25, 45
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
# Destiny Bond (194): the wild Starly knows it beside Tackle, against a strong player: at 30 HP and faster (its bond
# comes before the player's knock-out); at 80 HP and faster (a bond from an earlier turn ends as it acts again); at 80
# HP and slower (a bond made after the player's hit lasts into the next turn). The player's fall comes after the
# Starly's message and drain: 900 frames are run after the first faint. Then a trainer's Pokémon with the two moves
# under flags 0x01 and 0x03.
DESTINY_BOND = 194
BONDING = {**STRONG, (0, HP): u16(200), (0, MAX_HP): u16(200), (1, 0x0C): u16(DESTINY_BOND) + u16(33),
           (1, 0x2C): bytes([5, 35])}
CASES.update({f"dbond-{name}{k}": Case(WILD, (0x99000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
                                       {**BONDING, (1, 0x06): u16(speed), (1, HP): u16(hp), (1, MAX_HP): u16(hp)},
                                       tail=900)
              for i, (name, speed, hp) in enumerate((("fast", 200, 30), ("longfast", 200, 80), ("longslow", 5, 80)))
              for k in range(8)})
CASES.update({f"dbond-ai{flags}-{k}": Case(TRAINER, (0x99800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
                                           None, 4, {**BONDING, (1, HP): u16(80), (1, MAX_HP): u16(80)}, flags=flags,
                                           tail=900)
              for flags in (0x01, 0x03) for k in range(4)})
# Soft-Boiled (135, effect 32) under flag 2 (0x07): the trainer's Pokémon with it and Tackle, at full HP, at 85% and
# at 50% of 100, faster than the player (speed 200) or slower (5).
SOFT_BOILED = 135
HEALER = {(0, HP): u16(200), (0, MAX_HP): u16(200), (1, 0x0C): u16(SOFT_BOILED) + u16(33), (1, 0x2C): bytes([10, 35]),
          (1, MAX_HP): u16(100)}
CASES.update({f"heal-ai-{name}{k}": Case(TRAINER, (0x9C000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 4,
                                         {**HEALER, (1, HP): u16(hp), (1, 0x06): u16(speed)}, flags=0x07)
              for i, (name, hp, speed) in enumerate((("full", 100, 200), ("high", 85, 200), ("low", 50, 200),
                                                     ("slow", 50, 5)))
              for k in range(5)})
CASES.update({f"heal-ai2-{hp}-{k}": Case(TRAINER, (0x9C800000 + 0x2F4051F * k + hp * 0x10000) & 0xFFFFFFFF, None, 4,
                                         {**HEALER, (1, HP): u16(hp), (1, 0x06): u16(5)}, flags=0x07)
              for hp in (65, 75, 95) for k in range(6)})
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
TAKE_DOWN = 36
CASES.update({f"recoil-ai{flags}-{k}": Case(TRAINER, (0x9E800000 + 0x4D5E6F7 * k + flags * 0x100000) & 0xFFFFFFFF,
                                           None, 4, {(0, HP): u16(200), (0, MAX_HP): u16(200),
                                                     (1, 0x0C): u16(TAKE_DOWN) + u16(33), (1, 0x2C): bytes([20, 35]),
                                                     (1, HP): u16(100), (1, MAX_HP): u16(100)}, flags=flags)
              for flags in (0x01, 0x03, 0x07, 0x87) for k in range(6)})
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
CONFUSE_RAY, SWAGGER, SLOWPOKE, OBLIVIOUS = 109, 207, 79, 12
CASES.update({f"{name}-{hp}-{k}": Case(TRAINER, (0xA3000000 + 0x1A2B3C5 * k + hp * 0x10000 + move) & 0xFFFFFFFF,
                                       None, 3, {(0, HP): u16(hp), (0, MAX_HP): u16(200),
                                                 (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35])},
                                       flags=0x07)
              for name, move in (("confuse", CONFUSE_RAY), ("swagger", SWAGGER))
              for hp in (200, 120, 80, 40) for k in range(5)})
CASES.update({f"tempo-{ability}-{flags}-{k}": Case(TRAINER, (0xA4000000 + 0x1A2B3C5 * k + ability * 0x100 + flags)
                                                   & 0xFFFFFFFF, None, 3,
                                                   {(0, 0x00): u16(SLOWPOKE), (0, TYPES): bytes([11, 14]),
                                                    (0, ABILITY): bytes([ability]),
                                                    (1, 0x0C): u16(CONFUSE_RAY) + u16(33),
                                                    (1, 0x2C): bytes([10, 35])}, flags=flags)
              for ability in (OBLIVIOUS, OWN_TEMPO) for flags in (0x01, 0x07) for k in range(5)})
# Close Combat (370, effect 229) and Pursuit (228, effect 128) beside Tackle under flags 0x07: Close Combat at the trainer's Pokémon's HP 200, 140 and 100 of 200, slower (5), as fast (100) and faster (300)
# than the player (100); Pursuit at the player as a Grass, Ghost (7) and Psychic (14) type.
CLOSE_COMBAT, PURSUIT = 370, 228
CASES.update({f"combat-{hp}-{speed}-{k}": Case(TRAINER, (0xA6000000 + 0x1B2C3D5 * k + hp * 0x10000 + speed)
                                               & 0xFFFFFFFF, None, 3,
                                               {(0, 0x06): u16(100), (1, 0x06): u16(speed),
                                                (1, 0x0C): u16(CLOSE_COMBAT) + u16(33), (1, 0x2C): bytes([5, 35]),
                                                (1, HP): u16(hp), (1, MAX_HP): u16(200)}, flags=0x07)
              for hp in (200, 140, 100) for speed in (5, 100, 300) for k in range(4)})
CASES.update({f"pursuit-{kind}-{k}": Case(TRAINER, (0xA7000000 + 0x1B2C3D5 * k + kind * 0x100000) & 0xFFFFFFFF,
                                          None, 3, {(0, TYPES): bytes([kind, kind]),
                                                    (1, 0x0C): u16(PURSUIT) + u16(33), (1, 0x2C): bytes([20, 35])},
                                          flags=0x07)
              for kind in (12, 7, 14) for k in range(6)})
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
# Flag 2's raises (battle-moves.md, Flag 2's raises): Meditate (96, Attack) and Growth (74, Special Attack) beside
# Tackle under flags 0x07, the trainer's Pokémon's stage 6 or 9 and its HP 100%, 60% or 30%.
RAISES = {"meditate": (96, 0x19), "growth": (74, 0x1C)}
CASES.update({f"raise-{name}-{stage}-{hp}-{k}": Case(
	TRAINER, (0xAB000000 + 0x1D2E3F5 * k + move * 0x10000 + stage * 0x100 + hp) & 0xFFFFFFFF, None, 3,
	{(1, HP): u16(hp * 2), (1, MAX_HP): u16(200), (1, at): bytes([stage]),
	 (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=0x07)
	for name, (move, at) in RAISES.items() for stage in (6, 9) for hp in (100, 60, 30) for k in range(4)})
# Flag 2's drops at the class of the target's last move (battle.md, Flags 2, 3 and 10 with stat moves): Growl (45) or
# Tail Whip (39) beside Tackle under flags 0x07, the player using Ember (52), Bubble (145), Tackle (33) or Growl
# every turn, so its last move is special, physical or status from turn 2 on.
LAST_CLASS = {"ember": 52, "bubble": 145, "tackle": 33, "growl": 45}
CASES.update({f"lastclass-{foe}-{name}-{k}": Case(
	TRAINER, (0xAC000000 + 0x1D2E3F5 * k + drop * 0x10000 + used) & 0xFFFFFFFF, None, 4,
	{**LONG, **player_move(used), (1, 0x0C): u16(drop) + u16(33), (1, 0x2C): bytes([30, 35])}, flags=0x07)
	for foe, drop in (("growl", 45), ("tailwhip", 39)) for name, used in LAST_CLASS.items() for k in range(5)})
# Flag 2's Defence raises, Agility and Reflect (battle-moves.md, Flag 2's raises), beside Tackle under flags 0x07:
# Harden (106) and Barrier (112) at the trainer's Pokémon's HP 100%, 80%, 50% or 30%, Reflect (115) at 100%, 70%
# or 40%, the player using Ember, Tackle or Growl; Agility (97) with the trainer's Pokémon slower, faster or as fast.
GUARD_USED = {"ember": 52, "tackle": 33, "growl": 45}
def guard_case(move: int, hp: int, used: int, k: int, base: int) -> Case:
	return Case(TRAINER, (base + 0x1D2E3F5 * k + move * 0x10000 + hp * 0x100 + used) & 0xFFFFFFFF, None, 3,
	            {**LONG, (1, HP): u16(hp * 2), **player_move(used), (1, 0x0C): u16(move) + u16(33),
	             (1, 0x2C): bytes([30, 35])}, flags=0x07)
CASES.update({f"guard-{name}-{hp}-{u}-{k}": guard_case(move, hp, used, k, 0xAD000000)
              for name, move in (("harden", 106), ("barrier", 112)) for hp in (100, 80, 50, 30)
              for u, used in GUARD_USED.items() for k in range(2)})
# Calm Mind (347) the same way, under flag 2's Sp. Def raise (battle-moves.md, Flag 2's raises).
CASES.update({f"guard-calm-{hp}-{u}-{k}": guard_case(347, hp, used, k, 0xAC000000)
              for hp in (100, 80, 50, 30) for u, used in GUARD_USED.items() for k in range(2)})
# Amnesia (133) the same way, under flag 2's Sp. Def raise (battle-moves.md, Flag 2's raises).
CASES.update({f"guard-amnesia-{hp}-{u}-{k}": guard_case(133, hp, used, k, 0xAB000000)
              for hp in (100, 80, 50, 30) for u, used in GUARD_USED.items() for k in range(2)})
CASES.update({f"guard-reflect-{hp}-{u}-{k}": guard_case(115, hp, used, k, 0xAE000000)
              for hp in (100, 70, 40) for u, used in GUARD_USED.items() for k in range(3)})
# Light Screen (113) the same way (battle-moves.md, Flag 2's raises).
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
GEODUDE, ROCK, GROUND_TYPE, ROCK_HEAD = 74, 5, 4, 69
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
PSYWAVE, DARK_TYPE = 149, 17
CASES.update({f"psywave-ai{flags}-{name}-{k}": Case(
	TRAINER, (0xA3000000 + 0x1D2E3F5 * k + flags * 0x10000 + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(PSYWAVE) + u16(33), (1, 0x2C): bytes([15, 35]), **edit}, flags=flags)
	for flags in (0x01, 0x05) for i, (name, edit) in enumerate((
		("plain", {}), ("dark", {(0, TYPES): bytes([DARK_TYPE, DARK_TYPE])}),
		("pair", {(0, 0x00): u16(GEODUDE), (0, TYPES): bytes([ROCK, GROUND_TYPE]), (0, ABILITY): bytes([ROCK_HEAD])})))
	for k in range(4)})
# Beside Double-Edge (38), Heal Bell (215) and Safeguard (219), as trainer 235's Chimecho has it, plain and at Geodude.
CASES.update({f"psywave-four-{name}-{k}": Case(
	TRAINER, (0xA2000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(PSYWAVE) + u16(38) + u16(215) + u16(219),
	 (1, 0x2C): bytes([15, 15, 5, 25]), **edit}, flags=0x05)
	for i, (name, edit) in enumerate((
		("plain", {}),
		("pair", {(0, 0x00): u16(GEODUDE), (0, TYPES): bytes([ROCK, GROUND_TYPE]), (0, ABILITY): bytes([ROCK_HEAD])})))
	for k in range(5)})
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
REVENGE_SETUPS = {"plain": {}, "asleep": {(0, 0x6C): bytes([3])}, "confused": {(0, 0x70): bytes([4])}}
CASES.update({f"revenge-{name}-{k}": Case(
	TRAINER, (0xB1000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(279) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07)
	for i, (name, extra) in enumerate(REVENGE_SETUPS.items()) for k in range(8)})
# Flag 2's Dig and Bounce (battle-moves.md, Dig) and Payback (battle-moves.md, Payback): Dig (91), Bounce (340) or
# Payback (371) beside Tackle under flags 0x07; the trainer's Pokémon slower, faster or as fast; Dig and Bounce also
# at a player using Protect, of a type that resists them, or badly poisoned; Payback also at 20% of its HP.
ORDER = {"slower": {(0, 0x06): u16(100), (1, 0x06): u16(50)}, "faster": {(0, 0x06): u16(50), (1, 0x06): u16(100)},
         "tie": {(0, 0x06): u16(80), (1, 0x06): u16(80)}}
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
# Flag 2's Brave Bird and Future Sight (battle-moves.md): Brave Bird (413) or Future Sight (248) beside Tackle under
# flags 0x07, at a plain player or one of a type that resists it (Rock, Dark).
CASES.update({f"f2hit-{name}-{setup}-{k}": Case(
	TRAINER, (0xB7000000 + 0x1D2E3F5 * k + move * 0x100 + i) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07)
	for name, move, resist in (("bbird", 413, 5), ("future", 248, 17))
	for i, (setup, extra) in enumerate({"plain": {}, "resisted": {(0, TYPES): bytes([resist, resist])}}.items())
	for k in range(4)})
# Flag 2's recoil block (battle-moves.md, Flare Blitz and Head Smash): Flare Blitz (394), Head Smash (457) or Take Down
# (36) beside Tackle under flags 0x07, at a plain player or one of a type that resists it (Water, Fighting, Rock), or
# with the trainer's Pokémon's ability Rock Head, which flag 2 favours and which keeps the recoil off.
CASES.update({f"recoil2-{name}-{setup}-{k}": Case(
	TRAINER, (0xB7400000 + 0x1D2E3F5 * k + move * 0x100 + i) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07)
	for name, move, resist in (("flare", 394, 11), ("smash", 457, 1), ("takedown", 36, 5))
	for i, (setup, extra) in enumerate({"plain": {}, "resisted": {(0, TYPES): bytes([resist, resist])},
	                                     "rockhead": {(1, ABILITY): bytes([ROCK_HEAD])}}.items())
	for k in range(12 if name == "smash" else 4)})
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
# Flag 2's U-turn (battle-moves.md, U-turn): U-turn (369) beside Tackle under flags 0x07, alone, with a reserve
# weaker than the lead (Tackle only), and with a stronger one (Flamethrower, a Chimchar like the lead), the player at full HP
# and at a quarter.
UTURN_BENCH = {"alone": (), "weak": ((390, (33,)),), "strong": ((390, (53,)),)}
CASES.update({f"uturn2-{bench}-{hp}-{k}": Case(
	TRAINER, (0xB7C00000 + 0x1D2E3F5 * k + i * 0x1000 + hp) & 0xFFFFFFFF, None, 3,
	{**LONG, (0, HP): u16(hp), (1, 0x0C): u16(369) + u16(33), (1, 0x2C): bytes([20, 35])},
	switch="enemy", reserves=r, flags=0x07)
	for i, (bench, r) in enumerate(UTURN_BENCH.items()) for hp in (200, 50) for k in range(6)})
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
# Flag 2's Swords Dance (14, effect 50; battle-moves.md, Flag 2's raises): beside Tackle under flags 0x07 at full HP,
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
# Blizzard (59, effect 260; battle-moves.md, Thunder and Blizzard): the wild Starly's beside Tackle, the player
# using Hail (258) or Tackle; the trainer's under flags 0x07 the same; and the player's at the Starly, which uses
# Hail beside Tackle or Tackle alone. A knock-out by Blizzard is recorded 500 frames after it: its animation is long.
BLIZZARD, HAIL = 59, 258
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
# Thief (168) and Covet (343), effect 105 (battle-moves.md, Thief and Covet): the wild Starly's Covet beside Tackle and
# the trainer's Thief beside Tackle under flag 0x01, the player holding Soothe Bell (218, at +0x78) or nothing; and the
# player's Thief while holding Soothe Bell, which takes nothing.
HELD_ITEM, SOOTHE_BELL = 0x78, 218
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
# Flag 2's Cosmic Power (battle-moves.md, Cosmic Power): Cosmic Power (322) beside Tackle under flags 0x07, at full HP,
# at 60% and at 30%, with its Sp. Def at +0 or +2.
CASES.update({f"cosmic2-{hp}-{sd}-{k}": Case(
	TRAINER, (0xB8C00000 + 0x1D2E3F5 * k + hp * 0x100 + sd) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, HP): u16(hp), (1, 0x1D): bytes([6 + sd]), (1, 0x0C): u16(322) + u16(33),
	 (1, 0x2C): bytes([20, 35])}, flags=0x07)
	for hp in (200, 120, 60) for sd in (0, 2) for k in range(4)})
# Flag 2's Feint (battle-moves.md, Feint): Feint (364) beside Tackle under flags 0x07, at a player using Tackle or
# Protect, or with the trainer's Pokémon badly poisoned.
FEINT_SETUPS = {"plain": {}, "protect": {(0, 0x0C): u16(182) + u16(33), (0, 0x2C): bytes([10, 35])},
                "toxic": {(1, 0x6C): bytes([0x80, 0x01])}}
CASES.update({f"feint-{name}-{k}": Case(
	TRAINER, (0xB8000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(364) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07)
	for i, (name, extra) in enumerate(FEINT_SETUPS.items()) for k in range(6)})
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
# Filter (111; battle.md, Abilities): the wild Starly with it against the player's ThunderShock (84), super
# effective, and Tackle; and Charge Beam (451, effect 276; battle-moves.md, Stat raises by chance): the wild Starly's
# beside Tackle.
CASES.update({f"filter-{name}-{k}": Case(WILD, (0xC7000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, ABILITY): bytes([111]), **player_move(move)})
	for i, (name, move) in enumerate((("shock", 84), ("tackle", 33))) for k in range(4)})
CASES.update({f"chargebeam-{k}": Case(WILD, (0xC8000000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(451) + u16(33), (1, 0x2C): bytes([10, 35]), **player_move(33)}) for k in range(8)})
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
# Gyro Ball under flag 2 (battle-moves.md, Gyro Ball): Gyro Ball (360) beside Tackle under flags 0x07, by the order.
CASES.update({f"gyro2-{order}-{k}": Case(
	TRAINER, (0xBD000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(360) + u16(33), (1, 0x2C): bytes([5, 35]), **extra}, flags=0x07, compared=True)
	for i, (order, extra) in enumerate(ORDER.items()) for k in range(4)})
# Flag 2's speed-drop chances (battle-moves.md, Stat drops by chance): Icy Wind (196), Rock Tomb (317), Mud Shot
# (341) or Bubble (145, not read by flag 2) beside Tackle under flags 0x07, by the order.
CASES.update({f"slow2-{move}-{order}-{k}": Case(
	TRAINER, (0xBE000000 + 0x1D2E3F5 * k + i * 0x100 + move) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([10, 35]), **extra}, flags=0x07, compared=True)
	for move in (196, 317, 341, 145) for i, (order, extra) in enumerate(ORDER.items()) for k in range(3)})
# Rapid Spin (battle-moves.md, Rapid Spin): the player's Rapid Spin (229) every turn against the Starly using
# Tackle, Wrap (35) or Leech Seed (73, at a Normal player), six turns.
SPIN_FOES = {"tackle": (33, {}), "wrap": (35, {}), "seed": (73, {(0, TYPES): bytes([0, 0])})}
CASES.update({f"spin-{name}-{k}": Case(WILD, (0xBF000000 + 0x4D5E6F7 * k + i * 0x100000) & 0xFFFFFFFF, None, 6,
                                       {**LONG, **player_move(229, 40), (1, 0x0C): u16(move), (1, 0x2C): bytes([20]),
                                        **extra})
              for i, (name, (move, extra)) in enumerate(SPIN_FOES.items()) for k in range(4)})
# Simple (battle.md, Abilities): the trainer's Pokémon with Simple and Defense Curl (111) or Growl (45) beside Tackle
# under flags 0x07, its defence stage at +0, +2, +3 or +6.
CASES.update({f"simple-{move}-{stage}-{k}": Case(
	TRAINER, (0xC0000000 + 0x1D2E3F5 * k + move * 0x100 + stage) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, ABILITY): bytes([86]), (1, 0x0C): u16(move) + u16(33), (1, 0x2C): bytes([30, 35]),
	 (1, 0x18 + 2): bytes([stage])}, flags=0x07)
	for move in (111, 45) for stage in (6, 8, 9, 12) for k in range(3)})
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
# Scrappy (113) and Anger Point (83; battle.md, Abilities): the wild Starly holds one and uses Tackle against the
# player's Slash (163) with Focus Energy's mark (0x70 bit 0x00100000), so critical hits come often.
CASES.update({f"r210ab-{name}-{k}": Case(WILD, (0xCF800000 + 0x1D2E3F5 * k + ability) & 0xFFFFFFFF, None, 5,
	{**LONG, (1, ABILITY): bytes([ability]), (1, 0x0C): u16(33), (1, 0x2C): bytes([35]), **player_move(163),
	 (0, 0x70): struct.pack("<I", 0x00100000)})
	for name, ability in (("scrappy", 113), ("anger", 83)) for k in range(8)})
# Flag 2's Assurance (372) beside Tackle under flags 0x07, by the order, at a plain player or a Fighting one (it
# resists Dark), and with the trainer's Pokémon holding Rough Skin.
CASES.update({f"assure2-{order}-{name}-{k}": Case(
	TRAINER, (0xD0000000 + 0x1D2E3F5 * k + i * 0x10000 + j * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(372) + u16(33), (1, 0x2C): bytes([10, 35]), **extra, **setup}, flags=0x07)
	for i, (order, extra) in enumerate(ORDER.items())
	for j, (name, setup) in enumerate({"plain": {}, "resisted": {(0, TYPES): bytes([1, 1])},
	                                   "rough": {(1, ABILITY): bytes([24])}}.items()) for k in range(4)})
# Snore (173, effect 92; battle-moves.md, Snore): the wild Starly's, asleep for 3 or 5 turns, against the player's
# Tackle; and a trainer's beside Tackle under flags 0x01 and 0x07, asleep or awake.
CASES.update({f"snore-wild-{sleep}-{k}": Case(WILD, (0xD1000000 + 0x1D2E3F5 * k + sleep) & 0xFFFFFFFF, None, 5,
	{**LONG, (1, 0x6C): bytes([sleep]), (1, 0x0C): u16(173), (1, 0x2C): bytes([15]), **player_move(33)})
	for sleep in (3, 5) for k in range(5)})
CASES.update({f"snore-ai{flags:x}-{sleep}-{k}": Case(
	TRAINER, (0xD1800000 + 0x1D2E3F5 * k + flags * 0x100 + sleep) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x6C): bytes([sleep]), (1, 0x0C): u16(173) + u16(33), (1, 0x2C): bytes([15, 35])}, flags=flags)
	for flags in (0x01, 0x07) for sleep in (0, 4) for k in range(4)})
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
CASES.update({f"spite2-{k}": Case(
	TRAINER, (0xCE800000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(180) + u16(33), (1, 0x2C): bytes([10, 35])}, flags=0x07) for k in range(8)})
# Focus Energy (116) beside Tackle under flags 0x07 (battle-moves-2.md, Focus Energy, Poison Gas and Fake Out): flag 2
# has no block for it; three turns, so it is used and then refused as already set.
CASES.update({f"focus2-{k}": Case(
	TRAINER, (0xB7800000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(116) + u16(33), (1, 0x2C): bytes([30, 35])}, flags=0x07) for k in range(10)})
# Cross Poison (440, effect 209; battle-moves.md, Cross Poison): the player's against the wild Starly using Tackle,
# four turns; and the trainer's beside Tackle under flags 0x07 at a player of type Grass, Normal or Rock.
CASES.update({f"cross-wild-{k}": Case(WILD, (0xB8000000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
	{**LONG, (0, 0x0C): u16(440), (0, 0x2C): bytes([20])}) for k in range(8)})
CASES.update({f"cross-ai-{name}-{k}": Case(
	TRAINER, (0xB8800000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(440) + u16(33), (1, 0x2C): bytes([20, 35]), (0, TYPES): bytes(types)}, flags=0x07)
	for i, (name, types) in enumerate((("grass", [12, 12]), ("normal", [0, 0]), ("rock", [5, 5])))
	for k in range(8)})
# Tri Attack (161, effect 36; battle-moves.md, Tri Attack): the player's against the wild Starly using Tackle, five
# turns; and the trainer's beside Tackle under flags 0x07.
CASES.update({f"tri-wild-{k}": Case(WILD, (0xB9000000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 5,
	{**LONG, (0, 0x0C): u16(161), (0, 0x2C): bytes([20])}) for k in range(16)})
CASES.update({f"tri-ai-{k}": Case(
	TRAINER, (0xB9800000 + 0x1D2E3F5 * k) & 0xFFFFFFFF, None, 4,
	{**LONG, (1, 0x0C): u16(161) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=0x07) for k in range(10)})
# Cosmic Power (322, effect 206; battle-moves.md, Cosmic Power): the player's against the wild Starly using Tackle,
# with its defences at +0 or +6; and the trainer's beside Tackle under flag 0, its Defence and Sp. Def stages set.
CASES.update({f"cosmic-wild-{name}-{k}": Case(WILD, (0xBA000000 + 0x1D2E3F5 * k + i * 0x100) & 0xFFFFFFFF, None, 4,
	{**LONG, (0, 0x0C): u16(322), (0, 0x2C): bytes([20]), (0, 0x18 + 2): bytes(stages)})
	for i, (name, stages) in enumerate((("plain", [6, 6, 6, 6]), ("top", [12, 6, 6, 12]))) for k in range(4)})
CASES.update({f"cosmic-ai-{d}-{sd}-{k}": Case(
	TRAINER, (0xBA800000 + 0x1D2E3F5 * k + d * 0x100 + sd) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, 0x0C): u16(322) + u16(33), (1, 0x2C): bytes([20, 35]), (1, 0x18 + 2): bytes([d]),
	 (1, 0x18 + 5): bytes([sd])}, flags=0x01)
	for d, sd in ((6, 6), (9, 6), (6, 9), (12, 6), (6, 12), (12, 12)) for k in range(3)})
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
# Flag 2's Dragon Dance (battle-moves.md, Dragon Dance): Dragon Dance (349) beside Tackle under flags 0x07, by the
# order, at 100% or 40% of its HP.
CASES.update({f"dance2-{order}-{own}-{k}": Case(
	TRAINER, (0xBC000000 + 0x1D2E3F5 * k + i * 0x10000 + own) & 0xFFFFFFFF, None, 3,
	{**LONG, (1, HP): u16(own * 2), (1, 0x0C): u16(349) + u16(33), (1, 0x2C): bytes([20, 35]), **extra},
	flags=0x07, compared=True)
	for i, (order, extra) in enumerate(ORDER.items()) for own in (100, 40) for k in range(5)})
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
	# Reflect. Both sides at 200 HP, six turns (battle-moves.md, Brick Break).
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
	# Reflect: flag 2's term for a screen up (battle-moves.md, Brick Break).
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
# Quick Attack (98, effect 103, priority +1; battle.md, Turn order): the slower player's in slot 0, the slower Starly's
# or the trainer's Pokémon's beside Tackle, and both at one speed, where the priorities differ on a tie.
QUICK, SPEED = 98, 0x06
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
GHOST_TYPES = bytes([7, 7])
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
SOLID = {(i, f): u16(300) for i in (0, 1) for f in (HP, MAX_HP)}
FOE_TACKLE = {(1, 0x0C): u16(33) + u16(33)}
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

# Stat drops by chance, effects 68-73: Rock Tomb (317, speed, chance 100), Acid (51, special defence, 10) and Iron Tail
# (231, defence, 30) for the player against the wild Starly with Tackle in both slots; Mud-Slap (189, accuracy, 100)
# for the Starly beside Tackle, down to stage 0; Mud-Slap and Rock Tomb for the trainer's Pokémon beside Tackle. 300 HP.
ROCK_TOMB, ACID, IRON_TAIL, MUD_SLAP = 317, 51, 231, 189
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
MIRROR_MOVE = 119
CASES.update({
	**{f"mirror-player{k}": Case(WILD, (0x2C000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                             {**LONG, **player_move(MIRROR_MOVE, 20)}) for k in range(6)},
	**{f"mirror-wild{k}": Case(WILD, (0x2D000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                           {**LONG, (1, 0x0C): u16(33) + u16(MIRROR_MOVE), (1, 0x2C): bytes([35, 20])})
	   for k in range(6)},
	**{f"mirror-trainer{k}": Case(TRAINER, (0x2E000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 8,
	                              {**FOUR, **LONG, **player_move(MIRROR_MOVE, 20)}) for k in range(4)},
})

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
CASES.update({f"help-wild-{k}": Case(
	WILD, (0x2F800000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 6,
	{**LONG, **player_move(270, 20), (1, 0x0C): u16(270) + u16(33), (1, 0x2C): bytes([20, 35])})
	for k in range(4)})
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

# The trainer's party in RAM (two copies; the count is the word before each), in battle-jit.dst.
TRAINER_PARTIES = (0x022A94D4, 0x022C9FF8)
ENTRY = 236
RAM_START, RAM_SIZE = 0x02000000, 0x400000   # main RAM


ORDERS = ["ABCD", "ABDC", "ACBD", "ACDB", "ADBC", "ADCB", "BACD", "BADC", "BCAD", "BCDA", "BDAC", "BDCA",
          "CABD", "CADB", "CBAD", "CBDA", "CDAB", "CDBA", "DABC", "DACB", "DBAC", "DBCA", "DCAB", "DCBA"]


def crypt(halves: list[int], seed: int) -> list[int]:
	"""saves.md, Party entry: each u16 XORed with the high half of the LCG's next value."""
	out = []
	for h in halves:
		seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
		out.append(h ^ (seed >> 16))
	return out


ABILITY_WORD = 6   # section A's word holding the ability in its high byte


def edited(entry: bytes, species: int, moves: tuple, ability: int | None = None) -> bytes:
	"""A party entry with section A's species (and ability, if given) and section B's moves replaced (unused
	slots 0), its checksum redone."""
	pid, flags, check = struct.unpack_from("<IHH", entry)
	sections = crypt(list(struct.unpack_from("<64H", entry, 8)), check)
	order = ORDERS[(pid >> 13 & 31) % 24]
	a, b = 16 * order.index("A"), 16 * order.index("B")
	sections[a] = species
	if ability is not None:   # section A's byte 13
		sections[a + ABILITY_WORD] = sections[a + ABILITY_WORD] & 0xFF | ability << 8
	for k in range(4):
		sections[b + k] = moves[k] if k < len(moves) else 0
	check = sum(sections) & 0xFFFF
	return struct.pack("<IHH", pid, flags, check) + struct.pack("<64H", *crypt(sections, check)) + entry[0x88:]




def trainer_parties(n: Nds) -> list[int]:
	"""Where the trainer's first party entry is: TRAINER_PARTIES in TRAINER's battle, found by its personality value and
	a checksum that holds in any other (saves.md, Party entry)."""
	pid, ram, found = n.u32(BATTLERS + BATTLER_SIZE + PERSONALITY), n.read(RAM_START, RAM_SIZE), []
	head = struct.pack("<I", pid)
	k = ram.find(head)
	while 0 <= k <= RAM_SIZE - ENTRY:
		check = struct.unpack_from("<H", ram, k + 6)[0]
		if check and sum(crypt(list(struct.unpack_from("<64H", ram, k + 8)), check)) & 0xFFFF == check:
			found.append(RAM_START + k)
		k = ram.find(head, k + 1)
	return found


def party_copies(n: Nds) -> list[int]:
	"""Every copy of party entry 0 in RAM: the save's and those the battle keeps, which move from one battle
	to another (found by the entry's first 16 bytes; the count is the word before each)."""
	head, ram, found = n.read(PARTY, 16), n.read(RAM_START, RAM_SIZE), []
	k = ram.find(head)
	while k >= 0:
		found.append(RAM_START + k)
		k = ram.find(head, k + 1)
	return found


def set_hp(n: Nds, hp: int, max_hp: int) -> None:
	"""Party member 0's HP and maximum HP, in its battler and in every copy of its entry (the bag reads a copy)."""
	n.write(BATTLERS + HP, u16(hp))
	n.write(BATTLERS + MAX_HP, u16(max_hp))
	for at in party_copies(n):
		pid = n.u32(at)
		values = crypt(list(struct.unpack_from("<50H", n.read(at + 0x88, 100))), pid)
		values[3], values[4] = hp, max_hp   # +6 and +8 of the battle values (saves.md, Party entry)
		n.write(at + 0x88, struct.pack("<50H", *crypt(values, pid)))


def set_trainer_hp(n: Nds) -> None:
	"""The trainer's first entry takes its battler's HP and maximum HP: an item's heal reads the entry."""
	hp, max_hp = n.u16(BATTLERS + BATTLER_SIZE + HP), n.u16(BATTLERS + BATTLER_SIZE + MAX_HP)
	for at in TRAINER_PARTIES:
		pid = n.u32(at)
		values = crypt(list(struct.unpack_from("<50H", n.read(at + 0x88, 100))), pid)
		values[3], values[4] = hp, max_hp
		n.write(at + 0x88, struct.pack("<50H", *crypt(values, pid)))


def battler_line(n: Nds, i: int) -> str:
	b = n.read(BATTLERS + BATTLER_SIZE * i, BATTLER_SIZE)
	w = lambda o: b[o] | b[o + 1] << 8
	fields = [w(0), b[TYPES], b[TYPES + 1], b[LEVEL], *(w(0x02 + 2 * k) for k in range(5)), w(HP), w(MAX_HP),
	          *(w(0x0C + 2 * k) for k in range(4)), *b[0x2C:0x30], *b[0x18:0x20], b[ABILITY]]
	return " ".join(str(v) for v in fields)


STATUS = 0x6C   # the battler's status word: 0x40 paralysed (battle.md, Paralysis)
CLOSING_WAIT = 3000   # frames a `closing` case waits at most for the battle's memory to be freed
CONDITION = 0x70   # the condition word: bits 0-2 the confusion counter (battle.md, Confusion)
DESTINY_BOUND = 0x02000000   # its Destiny Bond bit (battle-moves.md, Destiny Bond)
HELD = 0x04000000  # in the condition word: held by Mean Look (battle-moves.md, Mean Look)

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


def fighter(n: Nds, i: int) -> str:
	"""battler_line, the status and condition words, the personality and IVs, the party entry's experience,
	effort values and original trainer's id (zeros for the foe; battle_doubles.growth), the move-effect
	word and the counter word, as the records carry them."""
	at = BATTLERS + BATTLER_SIZE * i
	extra = (n.u32(at + STATUS), n.u32(at + CONDITION), n.u32(at + PERSONALITY), n.u32(at + IVS),
	         *growth(n, i), n.u32(at + MOVE_EFFECTS), n.u32(at + COUNTERS))
	return f"{battler_line(n, i)} " + " ".join(str(v) for v in extra)


# The record's first line; battle_turn_test refuses a file without it. Raise the number whenever a line gains or
# loses a field: version 4 has 42 fields for each battler (3 had 41, without the counter word; 2 had 30).
FORMAT = "format battle_turns 4"


# Flag 2's Baton Pass (battle-moves.md, Baton Pass): the trainer's lead with Baton Pass and Tackle under flags 0x07,
# two reserves behind it, its Attack at +3, +2 or none and its HP 100%, 65% or 50%, slower or faster than the player.
CASES.update({f"pass2-{stage}-{hp}-{speed}-{k}": Case(
	TRAINER, (0xC1000000 + 0x1D2E3F5 * k + stage * 0x10000 + hp * 0x100 + speed) & 0xFFFFFFFF, None, 3,
	{(1, 0x0C): u16(BATON_PASS) + u16(33), (1, 0x2C): bytes([20, 35]), (1, 0x19): bytes([stage]),
	 (1, HP): u16(hp * 2), (1, MAX_HP): u16(200), (1, 0x06): u16(speed), (0, 0x0C): u16(WITHDRAW)},
	switch="enemy", reserves=PHAZED, player_hp=(200, 200), flags=0x07)
	for stage in (9, 8, 6) for hp in (100, 65, 50) for speed in (5, 300) for k in range(2)})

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

# Helping Hand (270, effect 176; battle-moves.md, Helping Hand) beside Tackle for the trainer's Pokémon under flags
# 0x21: in a single battle it fails, and flag 5 makes its draw for it.
CASES.update({f"hhand21-{k}": Case(TRAINER, (0xDF000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
                                   {**LONG, (1, 0x0C): u16(270) + u16(33), (1, 0x2C): bytes([20, 35])}, flags=0x21)
              for k in range(8)})
# Fake Out (252, effect 158; battle-moves-2.md, Fake Out) beside Tackle for the trainer's Pokémon under flags 0x21.
CASES.update({f"fakeout21-{k}": Case(TRAINER, (0xE0000000 + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, 5,
                                     {**LONG, (1, 0x0C): u16(252) + u16(33), (1, 0x2C): bytes([10, 35])}, flags=0x21)
              for k in range(8)})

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
# Foresight (193, effect 113; battle-moves-2.md, Foresight) beside Tackle for the trainer's Pokémon under flags 0x05
# and 0x07: as it is, made a Ghost (7) itself, at a Ghost-type player, or at the player with its evasion at +3.
GHOST = 7
SIGHT_AT = {"plain": {}, "ghost": {(1, TYPES): bytes([GHOST, GHOST])}, "atghost": {(0, TYPES): bytes([GHOST, GHOST])},
            "evasive": {(0, 0x1F): bytes([9])}}
CASES.update({f"sight{flags:x}-{at}-{k}": Case(TRAINER, (0xE7000000 + 0x4D5E6F7 * k + i * 0x10000 + flags) & 0xFFFFFFFF,
                                               None, 5, {**LONG, (1, 0x0C): u16(33) + u16(193),
                                                         (1, 0x2C): bytes([30, 40]), **edit}, flags=flags)
              for flags in (0x05, 0x07) for i, (at, edit) in enumerate(SIGHT_AT.items()) for k in range(4)})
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
# Metal Burst (368, effect 227; battle-moves-2.md, Metal Burst) for the player every turn against the wild Starly's
# Tackle and Growl (45): slower than it (speed 1), so hit first, or faster (speed 200), so it fails.
BURST_PACE = {"slow": u16(1), "fast": u16(200)}
CASES.update({f"burst-{pace}-{k}": Case(WILD, (0xED000000 + 0x4D5E6F7 * k + i * 0x10000) & 0xFFFFFFFF, None, 5,
                                        {**LONG, **player_move(368, 40), (0, SPEED): speed,
                                         (1, 0x0C): u16(33) + u16(45), (1, 0x2C): bytes([35, 40])})
              for i, (pace, speed) in enumerate(BURST_PACE.items()) for k in range(8)})
# The trainer's Metal Burst beside Tackle under flags 0x07: faster, slower (speed 1), slower at 50 and 20 of its 200
# HP, and slower at a sleeping player.
BURST_AI = {"fast": {}, "slow": {(1, SPEED): u16(1)}, "half": {(1, SPEED): u16(1), (1, HP): u16(50)},
            "low": {(1, SPEED): u16(1), (1, HP): u16(20)}, "asleep": {(1, SPEED): u16(1), (0, STATUS): bytes([3])}}
CASES.update({f"burst7-{at}-{k}": Case(TRAINER, (0xEE000000 + 0x4D5E6F7 * k + i * 0x10000) & 0xFFFFFFFF, None, 4,
                                       {**LONG, (1, 0x0C): u16(33) + u16(368), (1, 0x2C): bytes([35, 10]), **edit},
                                       flags=0x07)
              for i, (at, edit) in enumerate(BURST_AI.items()) for k in range(5)})
# Present (217, effect 122; battle-moves-2.md, Present): the player's against the wild Starly at 200 HP, and at 120
# of 200 so a heal shows.
PRESENT = 217
CASES.update({f"present-{at}-{k}": Case(WILD, (0xEF800000 + 0x4D5E6F7 * k + i * 0x10000) & 0xFFFFFFFF, None, 5,
                                        {**LONG, **player_move(PRESENT, 15), **edit})
              for i, (at, edit) in enumerate({"full": {}, "hurt": {(1, HP): u16(120)}}.items()) for k in range(8)})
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
# Fly (19, effect 155) and Shadow Force (467, effect 272; battle-moves-2.md, Fly; Shadow Force): the player's, faster and
# slower than the wild Starly, against its Tackle, a move that reaches some hidden battlers (Gust, Earthquake, Surf), its
# Growl, and its Protect beside Tackle; the player paralysed; the wild Starly's beside Tackle, and beside Giratina's
# other moves; the trainer's beside Tackle under flags 0x01, 0x03 and 0x07 (the charge setups of Dig and Bounce).
FLY, SHADOW_FORCE = 19, 467
PLAYER_FASTER, PLAYER_SLOWER = ORDER["slower"], ORDER["faster"]   # ORDER names the trainer's side
HIDING_FOES = {"tackle": (33, 0), "gust": (16, 0), "quake": (89, 0), "surf": (57, 0), "growl": (45, 0),
               "protect": (182, 33)}
AS_WATER = {(1, TYPES): bytes([11, 11])}   # a type both moves touch evenly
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

def run_case(rom: str, name: str, out: Path) -> None:
	case = CASES[name]
	n = Nds(rom, jit=False)
	n.load(STATES / case.state)
	member = fighter(n, 1 if case.switch == "enemy" else 0)   # member 1 is a copy of member 0 as the battle began
	# What the trainer's reserves are copies of, where `member` is the player's.
	other = fighter(n, 1) if case.reserves and case.switch != "enemy" else ""
	if case.switch == "enemy" or case.reserves:
		parties = trainer_parties(n) if case.state == PAIR else TRAINER_PARTIES
		first = n.read(parties[0], ENTRY)
		extra = [edited(first, *r) for r in case.reserves] or [first]
		for a in parties:
			for k, e in enumerate(extra, 1):
				n.write(a + ENTRY * k, e)
			n.w32(a - 4, 1 + len(extra))
	if case.player_hp:
		set_hp(n, *case.player_hp)
	if case.mine:
		member = fighter(n, 0)
		first = n.read(PARTY, ENTRY)
		for a in party_copies(n):
			for k, (species, moves) in enumerate(case.mine, 1):
				n.write(a + ENTRY * k, edited(first, species, moves))
			n.write(a - 4, bytes([1 + len(case.mine)]))
	for (who, offset), data in case.edits.items():
		n.write(BATTLERS + BATTLER_SIZE * who + offset, data)
	# The player's moves and PP into its party entry too: a level-up rebuilds the battler from the entry.
	if any(who == 0 and offset in (MOVES, PP) for who, offset in case.edits):
		party_match(n, 0)
	if case.items:
		set_trainer_hp(n)
		bag = n.u32(AI_FLAGS_AT[0]) + TRAINER_ITEMS
		for k, item in enumerate((*case.items, 0, 0, 0, 0)[:4]):
			n.w16(bag + 2 * k, item)
		size_at = n.u32(AI_FLAGS_AT[0]) + TRAINER_SIZE
		n.write(size_at, bytes([1 + len(case.reserves)]))
	if case.terrain is not None:
		n.w32(TERRAIN, case.terrain)
	n.w32(BATTLE_RNG, case.seed)
	if case.hidden:
		give_up = n.frame + 6000
		while not n.u32(BATTLERS + BATTLER_SIZE + MOVE_EFFECTS) & AWAY and n.frame < give_up:
			n.hold("a")
			n.run(6)
			n.hold()
			n.run(54)
		n.run(1400)   # a slower player still moves, the messages end and the menu waits; no key is pressed
		if n.frame >= give_up:
			raise SystemExit(f"{name}: the foe did not go away")
		n.w32(BATTLE_RNG, case.seed)
	lines = [f"battler {i} {fighter(n, i)}" for i in (0, 1)]
	lines.append(f"terrain {n.u32(TERRAIN)}")
	if case.compared:
		lines.append("compared " + " ".join(str(n.u32(COMPARED + 4 * i)) for i in (0, 1)))
	if any(offset == HELD_ITEM for _, offset in case.edits):
		lines.append("held " + " ".join(str(n.u16(BATTLERS + BATTLER_SIZE * i + HELD_ITEM)) for i in (0, 1)))
	if case.items:
		lines.append("items " + " ".join(str(n.u16(bag + 2 * k)) for k in range(4)) + f" {n.read(size_at, 1)[0]}")
	if case.switch:
		lines.append(f"member {member}")
	if other:
		lines.append(f"other {other}")
	pid = n.u32(parties[0]) if case.reserves else 0
	for species, moves, *ability in case.reserves:   # species, four moves, the personality value (the copied
		# entry's), and the ability when the case gives one
		fields = (species, *moves, *[0] * (4 - len(moves)), pid, *ability)
		lines.append("reserve " + " ".join(str(v) for v in fields))
	if case.mine:
		if not case.switch:
			lines.append(f"member {member}")   # the first as the battle began: each of the player's is a copy
		mine = n.u32(PARTY)
		for species, moves in case.mine:
			lines.append("mine " + " ".join(str(v) for v in (species, *moves, *[0] * (4 - len(moves)), mine)))
	turns: list[str] = []
	flags: list[int] = []
	crits = [0]
	# A hidden foe is not asked: no draw opens its next choice, so the case starts inside it.
	state = {"rng": case.seed, "in_choice": case.hidden, "first": None, "drawn": n.frame, "lines": ""}

	def on_draw(a, s):
		lr = n.register("r14")
		if lr in CHOICE_LRS and not state["in_choice"]:
			state["in_choice"] = True
			if state["first"] is None and state.get("began") and (case.run or case.switch == "turn1"):
				state["first"] = -1   # a turn in which no side spent PP: the foe slept through the run or switch
			state["began"] = False
			if state["first"] is not None:   # the turn before this choice is over
				turns.append(f"turn {state['rng']:08x} {state['first']} {fighter(n, 0)} {fighter(n, 1)}")
				state["first"] = None
				state["moved"] = False
				state["opened"] = True   # a slower side's lock in the turn before is not this turn's first move
			state["hp_open"] = (hp(0), hp(1))
		elif lr == OPENING_LR and state["first"] is not None and state.get("moved"):
			# A turn with no choice draw before it (a wild Pokémon in Bide's turns): it starts at its opening draws.
			turns.append(f"turn {state['rng']:08x} {state['first']} {fighter(n, 0)} {fighter(n, 1)}")
			state["first"] = None
			state["moved"] = False
			state["in_choice"] = False
			state["opened"] = True
			state["hp_open"] = (hp(0), hp(1))
		elif lr not in CHOICE_LRS:
			state["in_choice"] = False
			state["began"] = state.get("began") or lr == OPENING_LR
		if lr == CRIT_LR:
			crits[0] += 1
		state["rng"] = n.u32(BATTLE_RNG)
		state["drawn"] = n.frame
		state["lines"] = f"{fighter(n, 0)} {fighter(n, 1)}"

	n.hook("write", BATTLE_RNG, on_draw, size=4)
	# The flags word, read just after the choice stores it (battle_ai.py).
	def flags_stored(a, s):
		at = n.u32(AI_FLAGS_AT[0]) + AI_FLAGS_AT[1]
		if case.flags is not None:
			n.w32(at, case.flags)
		if not flags:
			flags.append(n.u32(at))

	n.hook("exec", FLAGS_STORED, flags_stored)
	# A battler's PP and its Bide bits (+0x70 & 0x1300, which change only as its own move begins:
	# battle-moves.md, Bide), or None while the trainer's battler is not the one the turn began with (a switch
	# out).
	species = [0]
	pp = lambda i: (n.read(BATTLERS + BATTLER_SIZE * i + 0x2C, 4), n.u32(BATTLERS + BATTLER_SIZE * i + 0x70) & 0x1300) \
		if i == 0 or n.u16(BATTLERS + BATTLER_SIZE) == species[0] else None
	hp = lambda i: n.u16(BATTLERS + BATTLER_SIZE * i + HP)
	state["hp_open"] = (hp(0), hp(1))   # the first turn opens with the case's HP
	ended, bonded = None, False
	last = ""   # a `closing` case's record of the frame before
	switched = False
	coming = [False]
	lead = n.u16(BATTLERS)
	baton_pp = n.read(BATTLERS + 0x2C, 1)[0]
	# No party screen comes after a U-turn that ends a wild battle (battle-moves.md, U-turn).
	passed = lambda: case.switch == "baton" and n.read(BATTLERS + 0x2C, 1)[0] != baton_pp \
		and (hp(1) > 0 or bool(case.reserves))   # noqa: E731

	watched = [None]   # the PP both sides had as a heal case's move began: the first to change moved first

	def frames(count):   # forcing the enemy's slot on every frame when the case forces it
		for _ in range(count):
			if case.forced is not None:
				force_enemy(n, move=case.forced)
			n.run(1)
			if watched[0] is not None and state["first"] is None and (pp(0), pp(1)) != watched[0]:
				state["first"] = 0 if pp(0) != watched[0][0] else 1
				state["moved"] = True
				watched[0] = None

	def touches(*points):
		for x, y in points:
			n.touch(x, y)
			frames(8)
			n.touch(None)
			frames(60)

	give_up = n.frame + 40000   # about 11 emulated minutes: a case stuck in a menu fails instead of hanging
	while len(turns) < case.turns and n.frame < give_up:
		if case.ball and state["in_choice"] and n.frame - state["drawn"] >= 60:
			touches(BAG_BUTTON, BALL_POCKET, BALL_AT[case.ball], USE_BUTTON)
			state["first"] = 1   # when the ball fails, only the wild Pokémon moves
			state["in_choice"] = False
			while not state["in_choice"] and n.frame - state["drawn"] < 900:   # the next choice, or a catch
				frames(10)
			if state["in_choice"]:
				continue
			turns.append(f"turn {state['rng']:08x} 3 {state['lines']}")   # caught: nothing draws again
			break
		if case.ball:
			frames(1)
			continue
		if case.heal:
			if not (state["in_choice"] and n.frame - state["drawn"] >= 240):
				frames(1)   # the choice first, and the menu up
				continue
			# Touches, not A: the menu keeps the last command, which is the Bag after an item.
			hurt = hp(0) < n.u16(BATTLERS + MAX_HP)
			species[0] = n.u16(BATTLERS + BATTLER_SIZE)
			watched[0] = (pp(0), pp(1))
			if hurt:
				watched[0] = None
				state["first"] = 1   # the item takes no draw; only the wild Pokémon moves
				touches(BAG_BUTTON, HEAL_POCKET, HEAL_AT[case.heal], USE_BUTTON, FIRST_MEMBER)
			else:
				touches(FIGHT_BUTTON, FIRST_MOVE)
			state["in_choice"] = False
			while not state["in_choice"] and n.frame - state["drawn"] < 900 and hp(0) > 0:
				frames(1)
			watched[0] = None
			if hp(0) == 0:   # a faint ends the case
				frames(300)
				turns.append(f"turn {n.u32(BATTLE_RNG):08x} {state['first']} {fighter(n, 0)} {fighter(n, 1)}")
				break
			continue
		menu = 240 if case.state == PAIR else 60   # frames from the choice's draw until the menu takes a touch
		if case.switch == "turn1" and not switched and state["in_choice"] and n.frame - state["drawn"] >= menu:
			before = (pp(0), pp(1))
			touches(POKEMON_BUTTON, SECOND_MEMBER, SHIFT_BUTTON)
			switched = True
			if case.hidden:
				state["first"] = 1   # only the foe moves, and the members' PP differ after the turn before
		waited = n.frame - state["drawn"] >= case.send_after
		if case.switch == "faint" and not switched and ended is not None and hp(0) == 0 and waited:
			touches(NEXT_BUTTON, SECOND_MEMBER, SHIFT_BUTTON)
			switched, ended = True, None
			continue
		switched = switched or passed() and n.u16(BATTLERS) != lead
		if passed() and not switched and not state["in_choice"] and n.frame - state["drawn"] >= 240:
			touches(SECOND_MEMBER, SHIFT_BUTTON)   # the party screen waits, with no draw
			switched = n.u16(BATTLERS) != lead
			continue
		species[0] = n.u16(BATTLERS + BATTLER_SIZE)
		before = (pp(0), pp(1))
		# Struggle spends no PP: with a side that has none, the first HP to change after the turn opened is the
		# first mover's target's.
		struggling = any(p is not None and not any(p[0]) for p in before)
		for k in range(60):
			if case.forced is not None:
				force_enemy(n, move=case.forced)
			if case.run:
				n.touch(*RUN_BUTTON) if k < 6 else n.touch(None)
			else:
				waits = (case.switch == "turn1" or (case.switch == "faint" and hp(0) == 0) or passed()) \
					and not switched
				# At a trainer's faint with a member of the player's behind, the question to switch is answered no.
				# The next one's battler is loaded before the question.
				state["felled"] = hp(1) == 0 or state.get("felled", False) and not state["in_choice"]
				asked = case.switch == "baton" and case.reserves and state["felled"]
				n.hold(*(("a",) if k < 6 and not waits and not asked else ()))
				n.touch(*KEEP_BUTTON) if asked and k < 6 and not waits else n.touch(None)
			n.run(1)
			now = (pp(0), pp(1))
			if state.pop("opened", False):
				before = now   # a turn with no choice began: its first mover is the next to change
			if state["first"] is None and (now[0] != before[0] or (now[1] is not None and now[1] != before[1])):
				state["first"] = 0 if now[0] != before[0] else 1
				state["moved"] = True
			elif state["first"] is None and struggling and (hp(0), hp(1)) != state.get("hp_open", (hp(0), hp(1))):
				state["first"] = 1 if hp(0) != state["hp_open"][0] else 0
				state["moved"] = True
			if case.switch == "enemy" and not switched:
				if hp(1) == 0:
					coming[0] = True   # the trainer's second comes in by itself; the case goes on
				elif coming[0]:
					switched = True
				continue
			if case.switch == "baton" and case.reserves and hp(0) > 0:
				continue   # the trainer's next comes in by itself
			if ended is None and (hp(0) == 0 or hp(1) == 0):
				ended = n.frame
				bonded = any(hp(i) == 0 and n.u32(BATTLERS + BATTLER_SIZE * i + CONDITION) & DESTINY_BOUND
				             for i in (0, 1))
			if case.switch == "turn1" and not switched and state["in_choice"]:
				break
		quiet = 1800 if case.switch != "enemy" and case.send_after <= 1000 and not case.reserves else 4000
		if (not case.run and state["first"] is not None and hp(0) > 0 and hp(1) > 0
		        and n.frame - state["drawn"] >= quiet):
			# A move ended the battle with no faint (Roar at a wild Pokemon): nothing draws again; it is
			# recorded as a run's end (battle-moves.md, Roar and Whirlwind).
			turns.append(f"turn {state['rng']:08x} 2 {state['lines']}")
			break
		# A battle left clears a hidden foe's lock, which is no move of its own.
		if case.run and (state["first"] is None or case.hidden) and n.frame - state["drawn"] >= 900:   # nothing draws again
			# Away (2), or held by Mean Look (-1): the game says it cannot escape and asks again, the enemy's choice
			# already drawn and no turn played (battle-moves.md, Mean Look).
			held = n.u32(BATTLERS + CONDITION) & HELD
			turns.append(f"turn {state['rng']:08x} {-1 if held else 2} {state['lines']}")
			break
		waited = n.frame - ended if ended is not None else 0
		if case.closing and ended is not None and hp(0) > 0:
			# The wild foe fell: the record is the last frame before the battle's memory is freed, the experience
			# and the closing draws made by then, however long the messages before them (a touch's status).
			if hp(1) == 0 and waited < case.tail + CLOSING_WAIT:
				last = f"turn {n.u32(BATTLE_RNG):08x} {state['first']} {fighter(n, 0)} {fighter(n, 1)}"
				continue
			turns.append(last)
			break
		if ended is not None and (waited >= case.settle if not bonded else (hp(0) == 0 and hp(1) == 0 and waited >= 300)
		                          or waited >= case.tail) and not (case.switch == "faint" and not switched and hp(0) == 0):
			turns.append(f"turn {n.u32(BATTLE_RNG):08x} {state['first']} {fighter(n, 0)} {fighter(n, 1)}")
			break
	n.hold()
	n.touch(None)
	kind = "trainer" if case.state in (TRAINER, PAIR) else "wild"
	head = (f"case {name} {kind} {flags[0] if flags else 0:x} {1 if crits[0] else 0} {case.seed:08x} "
	        f"{'-' if case.forced is None else case.forced} "
	        f"{'run' if case.run else f'ball{case.ball}' if case.ball else f'heal{case.heal}' if case.heal else case.switch or 'move'}")
	out.write_text("\n".join([FORMAT, head, *lines, *turns]) + "\n")
	n.close()


def make_two(rom: str, name: str = TWO, balls: bool = False, heals: bool = False) -> None:
	"""two-wild-interp.dst: grass-jit.dst with party entry 0 copied to entry 1 (the count set to 2), then the wild
	battle of save_party.py's pins, 5 frames before its first choice. With `balls`, 30 of each ball in the bag; with
	`heals`, 30 of each item of HEAL_AT as well."""
	def start(n: Nds) -> None:
		n.load(STATES / "grass-jit.dst")
		if balls:
			n.write(BAG_BALLS, b"".join(u16(item) + u16(30) for item in (4, 3, 2, 1)))
		if heals:
			n.write(BAG_MEDICINE, b"".join(u16(item) + u16(30) for item in HEAL_AT))
		n.write(PARTY + 236, n.read(PARTY, 236))
		n.write(PARTY - 4, bytes([2]))
		n.write(0x0229F9F0, bytes([5]))
		n.pin_rng(0x12345678)
		n.hold("right")
		for _ in range(30):
			n.run(1)
			if lcg_draws(0x12345678, n.u32(0x021BFB14), 10) == 3:
				break
		n.pin_rng(0xD7210DFF)
		n.run(60)
		n.hold()

	n = Nds(rom, jit=False)
	start(n)
	seen = []
	n.hook("write", BATTLE_RNG, lambda a, s: seen.append(n.frame) if n.register("r14") == 0x02260E1B else None, size=4)
	while not seen and n.frame < 10**9:
		n.run(1)
	n.hook("write", BATTLE_RNG, None, size=4)
	choice = seen[0]
	start(n)
	n.run(choice - 5 - n.frame)
	n.save(STATES / name)
	n.close()
	print(f"wrote {STATES / name}")

PAIR_TRAINER = 2   # a trainer with a single battle, started by command 229 (battle_trainer.py)


def lead_entry(rom: str) -> bytes:
	n = Nds(rom, jit=False)
	n.load(STATES / "grass-jit.dst")
	return n.read(PARTY, ENTRY)


def make_pair(rom: str) -> None:
	"""pair-trainer-interp.dst: grass-jit.dst's party entry 0, twice, in script_commands.py's house state, then
	PAIR_TRAINER's battle, 5 frames before its first choice."""
	from script_commands import patched, words  # noqa: E402
	# In a process of its own: the house state does not load after another save's in one process.
	with multiprocessing.get_context("fork").Pool(1) as pool:
		entry = pool.apply(lead_entry, (rom,))
	n = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")

	def party(m: Nds) -> None:
		m.write(PARTY, entry * 2)
		m.write(PARTY - 4, bytes([2]))

	def start() -> None:
		patched(n, words(229, PAIR_TRAINER, 0, 2), before=party)
		n.w32(BATTLE_RNG, 0x12345678)

	start()
	seen: list[int] = []
	n.hook("write", BATTLE_RNG, lambda a, s: seen.append(n.frame) if n.register("r14") in CHOICE_LRS else None, size=4)
	first = n.frame
	while not seen and n.frame < first + 5000:
		n.run(1)
	n.hook("write", BATTLE_RNG, None, size=4)
	if not seen:
		raise SystemExit("the trainer's battle made no choice")
	taken = seen[0] - first
	start()
	n.run(taken - 5)
	n.save(STATES / PAIR)
	n.close()
	print(f"wrote {STATES / PAIR}")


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

# The same while the foe is hidden (battle-moves-2.md, What misses a hidden battler), but for the ball, which the bag
# refuses (refused_ball).
AWAY = 0x20000000 | 0x40 | 0x80 | 0x40000   # the marks of Shadow Force, Fly and Bounce, Dig and Dive
CASES.update({f"vanish-{act}-{name}-{k}": case._replace(
	seed=(0xBC000000 + 0x3D4C5B7 * k + 0x51F2B3 * n + 0x10203 * move) & 0xFFFFFFFF, turns=1, hidden=True,
	player_hp=(100, 250) if act == "heal" else (),
	edits={**case.edits, (1, 0x0C): u16(move) + u16(0) + u16(0) + u16(0), (1, 0x2C): bytes([10, 0, 0, 0])})
	for n, (act, case) in enumerate(ACTIONS.items()) if act != "ball"
	for name, move in (("fly", FLY), ("shadow", SHADOW_FORCE), ("dig", 91)) for k in range(4)})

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

# Recoil (battle-moves.md, Recoil): Take Down (36), Double-Edge (38), Flare Blitz (394) and Head Smash (457) by a player with
# Reckless (120) or Overgrow, and by one of 5 HP, which the recoil fells: a wild foe, or a trainer's; and the foe's.
CASES.update({f"reckless-{ability}-{move}-{k}": Case(WILD, (0xBC000000 + 0x3D4C5B7 * k + 0x51F2B3 * move + ability)
	& 0xFFFFFFFF, None, 3, {**LONG, **player_move(move, 20), (0, ABILITY): bytes([ability])})
	for ability in (65, 120) for move in (36, 38, 394, 457) for k in range(3)})
CASES.update({f"recoilfaint-{name}-{k}": case._replace(
	seed=(0xBC800000 + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, edits={**case.edits, **extra})
	for i, (name, (case, extra)) in enumerate({
		"mine-wild": (FALLS["mine-wild"][1], {**player_move(38, 20), (0, HP): u16(1)}),
		"mine-trainer": (FALLS["mine-trainer"][1], {**player_move(38, 20), (0, HP): u16(1)}),
		"foe-wild": (FALLS["foe-wild"][1], {(1, 0x0C): u16(38) + u16(0), (1, HP): u16(1), (1, SPEED): u16(200)}),
	}.items()) for k in range(4)})
# Thick Fat (47) and Heatproof (85) against a player with Blaze (66) at a third of its HP or above it (battle.md,
# Abilities): Ember (52), Fire Punch (7) and Flamethrower (53), so the order of the halving and the boost shows.
CASES.update({f"pinchfat-{ability}-{move}-{hp}-{k}": Case(WILD, (0xBD000000 + 0x3D4C5B7 * k + 0x51F2B3 * move + ability
	+ hp) & 0xFFFFFFFF, None, 2, {**LONG, **player_move(move, 20), (0, ABILITY): bytes([66]), (0, HP): u16(hp),
	                          (0, 0x08): u16(300), (0, 0x02): u16(300), (1, ABILITY): bytes([ability]),
	                          **{(1, f): u16(900) for f in (HP, MAX_HP)}})
	for ability in (47, 85) for move in (52, 7, 53) for hp in (60, 200) for k in range(2)})
# The trainer's switch out at equal speeds (battle.md, The switch out): the levitate cases' lead and Rattata, the player
# as fast as the lead, or as the Rattata at level 2 (speeds 5 to 12).
CASES.update({f"tieswitch-{name}-{k}": Case(TRAINER, (0xBD800000 + 0x4D5E6F7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, 6,
	{**LONG, **player_move(MUD_SLAP, 10), (1, 0x0C): u16(33), (1, LEVEL): bytes([2]), (0, SPEED): u16(speed),
	 (1, SPEED): u16(lead)}, switch="enemy", reserves=((19, (52,), LEVITATE),))
	for i, (name, speed, lead) in enumerate((("lead", 100, 100), *((f"next{v}", v, 100) for v in range(5, 13))))
	for k in range(6 if name == "lead" else 2)})
# The switch-out test at a player with Levitate (26) (battle.md): a lead with Earthquake (89) and Scratch, or with
# Earthquake and Mud-Slap alone, at a Fire type, and a reserve with Water Gun (55) or Mud Shot (341).
CASES.update({f"hover-{name}-{ability}-{k}": Case(TRAINER, (0xBE000000 + 0x4D5E6F7 * k + 0x51F2B3 * i + ability)
	& 0xFFFFFFFF, None, 4, {**LONG, **player_move(33, 35), (0, ABILITY): bytes([ability]), (0, TYPES): bytes([10, 10]),
	                    (1, 0x0C): u16(89) + u16(second), (1, 0x2C): bytes([10, 20])},
	switch="enemy", reserves=((92, (reserve,), 26),), player_hp=(200, 200), flags=1)
	for i, (name, second, reserve) in enumerate((("scratch", 10, 33), ("ground", MUD_SLAP, 55), ("mud", 10, 341)))
	for ability in (26, 65) for k in range(4)})
# Metal Burst beside Taunt (269) and Tackle under flags 0x07, the trainer slower (battle-moves-2.md, Metal Burst).
CASES.update({f"bursttaunt-{name}-{k}": Case(TRAINER, (0xBE800000 + 0x4D5E6F7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, 6,
	{**LONG, **player_move(move, 35), (1, 0x0C): u16(269) + u16(368) + u16(33), (1, 0x2C): bytes([20, 10, 35]),
	 (1, SPEED): u16(speed)}, flags=0x07)
	for i, (name, move, speed) in enumerate((("tackle", 33, 1), ("fast", 33, 200))) for k in range(6)})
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


def record(rom: str, out: Path) -> int:
	WORK.mkdir(parents=True, exist_ok=True)
	parts = {name: WORK / f"battle_turns-{name}.txt" for name in CASES}
	running: dict[str, subprocess.Popen] = {}
	failed = []
	queue = list(CASES)
	for p in parts.values():
		p.unlink(missing_ok=True)
	while queue or running:
		while queue and len(running) < jobs():
			name = queue.pop(0)
			running[name] = subprocess.Popen([str(HERE / "run.sh"), __file__, "case", rom, name, "--out", str(parts[name])],
			                                 stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
		name = next(iter(running))
		_, err = running[name].communicate()
		if running.pop(name).returncode != 0 or not parts[name].exists():
			failed.append(name)
			print(f"{name}: the run failed\n{err[-1500:]}")
	text = "".join(parts[name].read_text().removeprefix(FORMAT + "\n") for name in CASES if parts[name].exists())
	out.write_text(FORMAT + "\n" + text)
	turns = text.count("\nturn ")
	print(f"recorded {len(CASES) - len(failed)} cases, {turns} turns, in {out}")
	return 1 if failed else 0


def compare(rom: str, out: Path) -> int:
	if record(rom, out):
		return 1
	test = ROOT / "build" / "check-sdk" / "battle_turn_test"
	if not test.exists():
		print(f"{test} is missing: run tools/check.py first")
		return 1
	sys.path.insert(0, str(ROOT / "tools"))
	import check  # noqa: E402
	os.environ["PT_ROM"] = rom   # check.sdk() shows the ROM to the sandbox
	return subprocess.run([*check.sdk(), "env", f"PT_ROM={Path(rom).resolve()}", f"PT_BATTLE_TURNS={out}",
	                       str(test)]).returncode


# What the player throws at in `ball`: the wild foe's one move. With Splash it stays in sight, the control.
AIMED = {"Fly": FLY, "Shadow Force": SHADOW_FORCE, "Dig": 91, "Splash": 150}


def refused_ball(rom: str) -> int:
	"""A ball chosen for a foe that is away (battle-moves-2.md, What misses a hidden battler) must leave the generator
	and the foe as they were; the same touches throw it at a foe in sight."""
	splash, poke_ball = AIMED["Splash"], 4
	n = Nds(rom, jit=False)
	failed = 0
	for name, move in AIMED.items():
		n.load(STATES / BALLS)
		edits = {**LONG, **player_move(splash, 40), **PLAYER_FASTER,
		         (1, MOVES): struct.pack("<4H", move, 0, 0, 0), (1, PP): bytes([10, 0, 0, 0])}
		for (who, at), data in edits.items():
			n.write(BATTLERS + BATTLER_SIZE * who + at, data)
		party_match(n, 0)
		foe = BATTLERS + BATTLER_SIZE
		start = n.frame
		while n.u8(foe + PP) == 10 and n.frame - start < 6000:   # the first turn: the foe goes away
			n.press("a", frames=6, release=54)
		n.run(700)   # the messages end and the menu waits; no key is pressed
		before = (n.u32(BATTLE_RNG), n.read(foe, BATTLER_SIZE))
		away = n.u32(foe + MOVE_EFFECTS) & AWAY
		for x, y in (BAG_BUTTON, BALL_POCKET, BALL_AT[poke_ball], USE_BUTTON):
			n.touch(x, y)
			n.run(8)
			n.touch(None)
			n.run(60)
		n.run(1200)
		same = before == (n.u32(BATTLE_RNG), n.read(foe, BATTLER_SIZE))
		ok = not same and away == 0 if move == splash else same and away != 0
		failed += not ok
		print(f"{'ok' if ok else 'FAIL'}: the foe with {name}: marks {away:08x}, "
		      f"{'nothing changed' if same else 'a turn was played'}", flush=True)
	n.close()
	return failed != 0


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("command", choices=["record", "compare", "case", "state", "ball"])
	ap.add_argument("rom")
	ap.add_argument("name", nargs="?", choices=list(CASES))
	# In build/, which the build's sandbox sees (.harness may be a link it does not follow).
	ap.add_argument("--out", type=Path, default=ROOT / "build" / "battle_turns.txt")
	ap.add_argument("--cases", default="", help="record only the cases whose names start with this")
	a = ap.parse_args()
	if a.cases:
		for name in [n for n in CASES if not n.startswith(a.cases)]:
			del CASES[name]
	if a.command == "state":
		make_two(a.rom)
		make_two(a.rom, BALLS, balls=True)
		make_two(a.rom, HEALS, balls=True, heals=True)
		make_pair(a.rom)
		return 0
	if a.command == "ball":
		return refused_ball(a.rom)
	if a.command == "case":
		run_case(a.rom, a.name, a.out)
		return 0
	if a.command == "record":
		return record(a.rom, a.out)
	return compare(a.rom, a.out)


if __name__ == "__main__":
	sys.exit(main())
