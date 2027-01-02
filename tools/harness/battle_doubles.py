#!/usr/bin/env python3
"""Double battles' turns, recorded for the engine to replay (docs/re/battle-doubles.md, Double battles).

	battle_doubles.py state ROM                 make doubles-trainer-interp.dst, 5 frames before the first choice
	battle_doubles.py record ROM [--out FILE]   play every case below; write the start and each turn's draws and end

The start: the house state (script_commands.py) with two-wild-interp.dst's party of two copied into the save in RAM,
and command 229 written into the test-bed script to start trainer 368, a double battle of two level-6 Pokemon. Each
case writes its battler fields, pins the battle generator and presses A every second: each player battler uses its
first move on the target the menu offers, or, once Ralts is down, a touch picks Magnemite. A turn begins with an
enemy's foe pick (0x0225705B) that the AI's setup draws follow; the record ends after case.turns turns or IDLE frames
with no draw. Recorded per turn: the generator before its first draw, the slots and targets chosen, each draw's return
address with the attacker and target the battle context holds then (and call:ADDR where a pass is called), and the
four battlers after. Interpreter; each case runs in its own process. Prints numbers and ids only."""
import argparse
import os
import struct
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE, STATES  # noqa: E402
from nds import ROOT, Nds, jobs  # noqa: E402
from script_center import ORDERS, crypt  # noqa: E402

HERE = Path(__file__).resolve().parent
WORK = ROOT / ".harness" / "work"
STATE = "doubles-trainer-interp.dst"
STATE3 = "doubles-three-interp.dst"   # the same with a third Turtwig, a copy of the second, in the party
STATEW = "wild-pair-interp.dst"   # two wild Pokémon beside the companion, from field_wild_pair.py state
STATEM = "multi-trainer-interp.dst"   # a multi battle: the player and partner PARTNER against FOES (command 672)
STATEF = "multi-forest-interp.dst"    # Eterna Forest's pair 201 and 204 beside the companion (229, flag 0x961)
STATEP = "pair-forest-interp.dst"     # the same pair with no companion: two single trainers, three members in the party
STATEI = "pair-bag-interp.dst"        # STATEP with 30 Potions and 30 Poké Balls in the bag
STATEB = "multi-barry-interp.dst"     # the multi battle beside BARRY, a partner with more than one Pokémon
BARRY = 607                           # Spear Pillar's partner (the Turtwig variant), six Pokémon
PARTNER, FOES = 613, (414, 415)        # Jubilife's script 4 picks its partner from 613-618
COMPANION_FLAG, COMPANION_VAR, CHERYL = 0x961, 0x403F, 608   # Eterna Forest's companion (battle-doubles.md)
FOREST = (204, 205)                    # two forest trainers of one Pokémon each
FOREST_PAIR = (201, 204)               # a forest pair, 201 with three Pokémon
BLOCK0 = 0x0227E1B0
PARTY_SECTION, PARTY_BYTES = 0x98, 0x598
TRAINER = 368
CONTEXT = BATTLERS - 0x2D40       # the battle context: battlers at +0x2D40 (battle.md)
ATTACKER, TARGET = 0x64, 0x6C     # in the context, as each action plays
CHOSEN_TARGET = 0x21AC            # + 16 × battler: the target chosen for the turn
MOVE_SLOTS = 0x022C5AD0           # u16 by battler: the slot chosen
FIRST_CHOICE = 0x0225705B         # the foe pick: each enemy's choice opens with it
SETUP = 0x0221FC97                # the AI's four values per target
# The switch-out check's draws (battle-doubles.md, Multi battles: the switch-out check), before an AI battler's choice.
SWITCH_DRAWS = {0x02223CA7, 0x02223BC1, 0x02223C63, 0x02223DD3, 0x02224023}
AI_DRAWS = {FIRST_CHOICE, SETUP, 0x022201A9, 0x0221FF5D, 0x0221FFE9, 0x02220F49} | SWITCH_DRAWS  # 0x02220F49: guess
# A wild battler's choice: its slot, then its target (battle-doubles.md, Two wild Pokémon beside a companion).
WILD_CHOICE = 0x02260E1B
WILD_DRAWS = {WILD_CHOICE, 0x02253BC5}
PASS_CALLS = (0x0224FFA2, 0x02250618, 0x0224BAAE)   # where the 0x0225B88F passes are called (battle.md, A whole turn)
MAGNEMITE_BOX = (190, 45)         # the top-right box of the target menu, battler 1
FIGHT_BUTTON, FIRST_MOVE = (128, 90), (60, 45)   # the command menu's Fight, and the move menu's top-left box
POKEMON_BUTTON = (215, 175)   # the command menu's Pokémon
POTION, POKE_BALL, MASTER_BALL = 17, 4, 1
MEMBER_AT = ((64, 40), (190, 40), (64, 85))   # by a member's place, as an item asks whom it is for
THIRD_PANEL, SHIFT = (60, 75), (128, 100)   # the party screen's third member, then its Shift button
FOURTH_PANEL = (190, 85)
SECOND_ASKED = 700   # frames from the first pick until the members show for the second: 340 were seen
MULTI_PANEL = (190, 28)   # the party screen's second member, top right: a multi battle's reserve
WAIT = 600    # frames with no draw while a player battler is down: the game waits for the replacement
LEAD = 5
MENU_UP = 500   # frames from a choice's last draw until the menu surely takes a touch
TYPES, ABILITY, LEVEL, HP, MAX_HP, STATUS, CONDITION = 0x24, 0x27, 0x34, 0x4C, 0x50, 0x6C, 0x70
MOVES, PP, IVS, PERSONALITY = 0x0C, 0x2C, 0x14, 0x68
# the move-effect word: Imprison's marks, Magnet Rise's bit (battle-moves.md, Imprison)
MOVE_EFFECTS = 0x80
COUNTERS = 0x8C                 # the counter word: Magnet Rise's turns (battle-moves.md, Magnet Rise)
# u16: the held item (battle-moves.md, Held items: guess, from public notes; the heal shows it)
ITEM = 0x78
# the friendship Frustration and Return read (battle-moves.md, Frustration and Return)
FRIENDSHIP = 0x35
# low nibble: 0 male, 1 female, 2 none; an edit keeps the high nibble (battle-moves.md, Captivate)
GENDER = 0x7E
PARTY_SLOT = 0x219C               # + battler: its member's place in the party
PLAYER_PARTY = 0x022C9A48         # the battle's copy of the player's party, where experience is written as it is won
PARTY_STEP = 0x5B0   # from there to battler 1's party, then 2's and 3's (as their entries' personalities show)
VALUES_OPEN = 1   # in an entry's u16 at +4: its battle values are not encrypted
FETCH = 0x0200B1EC   # a text entry is read from a bank: r1 its number
PLAY_SOUND = 0x02005748   # a sequence starts: r0 its number
IDLE = 2400   # frames with no draw: the battle has ended or waits for something A does not give


class Case(NamedTuple):
	seed: int
	turns: int
	edits: dict   # (battler, offset) -> bytes
	three: bool = False   # from STATE3: a fainted player battler is replaced by the third member
	multi: bool = False   # from STATEM: battler 2 is the partner's, chosen by its AI
	reserve_down: bool = False   # the player's second member at 0 HP, so battler 0's faint has no replacement
	whole_hp: bool = False   # the player's party entries take the battlers' maximum HP too, not only their HP
	full_level: bool = False   # battler 0 at level 100, in its party entry too: no level-up takes the case's stats away
	forest: bool = False   # from STATEF: a multi battle whose foe 1 (trainer 201) has members to send in
	barry: bool = False    # from STATEB: a multi battle whose partner has members to send in
	pair: bool = False     # from STATEP: two single trainers with no partner; `three` goes with it
	fight: tuple | None = None   # from fight_state(): the partner and the two foes of a multi battle; goes with `multi`
	aim_first: bool = False   # both player battlers aim at battler 1 while it stands, by touches, not A
	idle: int = IDLE   # frames with no draw that end the record: more where faints and experience follow the last draw
	bags: tuple = ()   # each foe's trainer's bag items, up to four, written into the AI's work area (set_bags)
	wild: bool = False   # from STATEW: a multi battle against two wild Pokémon, the player's party one member
	led: tuple = ()   # from led_state(): (battler, ability) written at the battle's start, so its opening plays it
	swaps: tuple = ()   # these player battlers give their places to the third member, then the fourth, in the first turn; with `three`
	fourth: int = 0   # with `three`: a fourth member too, a copy of the third with this HP; both that fall at once get one
	settle: int = WAIT   # frames with no draw, with a player battler down, until its member is picked
	swap_turn: int = 0   # the turn of `swaps`, counted from 0
	third: int = 0   # with `three`: the third member's ability, written into its party entry
	third_hp: int = 0   # with `three`: the third member's HP
	passes: bool = False   # with `three`: the third member is picked as the first turn plays out, for a player's Baton Pass or U-turn
	items: tuple = ()   # from STATEI: these player battlers use a Potion in the first turn, as pairs (battler, member's place)
	ball: int = 0   # with `wild`: this ball is thrown in the second turn, once one of the two is down (battle_turns.py, BALL_AT)


def fight_state(fight: tuple) -> str:
	return "multi-" + "-".join(map(str, fight)) + "-interp.dst"


def led_state(led: tuple) -> str:
	return "doubles-led" + "".join(f"-{b}-{ability}" for b, ability in led) + "-interp.dst"


def u16(v: int) -> bytes:
	return v.to_bytes(2, "little")


def moves(battler: int, *ids: int) -> dict:
	"""The battler's moves, full PP (the engine plays plain damage and Attack or Defence drops only)."""
	ids = (*ids, 0, 0, 0, 0)[:4]
	return {(battler, MOVES): b"".join(u16(m) for m in ids), (battler, PP): bytes(35 if m else 0 for m in ids)}


LONG = {(i, f): u16(200) for i in range(4) for f in (HP, MAX_HP)}
# Tackle in the player's second slot too: a touch on the top-right box in the move menu picks it.
PLAYER = {**moves(0, 33, 33), **moves(2, 33, 33)}
PLAIN_FOES = {**moves(1, 33, 45), **moves(3, 33, 43)}   # Tackle and Growl, Tackle and Leer
PLAIN = {**PLAYER, **PLAIN_FOES}
CASES = {
	**{f"natural{k}": Case((0x6D000000 + 0x1F3A5C7 * k) & 0xFFFFFFFF, 6, PLAYER) for k in range(4)},
	**{f"plain{k}": Case((0x5C000000 + 0x3A5C7E1 * k) & 0xFFFFFFFF, 8, PLAIN) for k in range(8)},
	**{f"long{k}": Case((0x7D000000 + 0x2B4C6E1 * k) & 0xFFFFFFFF, 6, {**PLAIN, **LONG}) for k in range(4)},
}
# The battle's end and turns with two down (battle-doubles.md, Double battles: the end). Only the foes' fields
# and the player's HP are changed: a level-up rebuilds a player battler's stats from its party entry. The foes
# at 8 HP and defence 5, so both fall (a win); the foes' attack raised and the player's HP low, so both player
# battlers fall (a loss); one of each side at 1 HP and the other foe at 200, so turns begin with one of each
# side down.
ATTACK, DEFENCE = 0x02, 0x04
WEAK_FOES = {(1, HP): u16(8), (3, HP): u16(8), (1, DEFENCE): u16(5), (3, DEFENCE): u16(5)}
STRONG_FOES = {(1, ATTACK): u16(60), (3, ATTACK): u16(60), (0, HP): u16(12), (2, HP): u16(12)}
ONE_EACH = {(0, HP): u16(1), (3, HP): u16(1), (1, HP): u16(200), (1, MAX_HP): u16(200)}
CASES.update({
	**{f"win{k}": Case((0x4E000000 + 0x2C5A7E3 * k) & 0xFFFFFFFF, 6, {**PLAIN, **WEAK_FOES}) for k in range(4)},
	# The friendship a level-up adds (battle.md, Friendship): the win cases with both player battlers at each edge of
	# the bands.
	**{f"friend-{v}-{k}": Case((0x4F000000 + 0x2C5A7E3 * k + v * 0x10001) & 0xFFFFFFFF, 6,
	                           {**PLAIN, **WEAK_FOES, (0, FRIENDSHIP): bytes([v]), (2, FRIENDSHIP): bytes([v])})
	   for v in (0, 99, 100, 199, 200, 254, 255) for k in range(2)},
	**{f"loss{k}": Case((0x4F000000 + 0x3D6B8F1 * k) & 0xFFFFFFFF, 6, {**PLAIN, **STRONG_FOES}) for k in range(4)},
	**{f"one-each{k}": Case((0x50000000 + 0x1E2D3C4 * k) & 0xFFFFFFFF, 8, {**PLAIN, **ONE_EACH}) for k in range(6)},
})
# Trainer 368's Metal Sound (319, effect 62) beside Tackle, scored under the double battle's flag 7; long, so
# the special defence falls to its limit and flag 0 takes 10 off (battle-doubles.md, Double battles:
# stat-stage moves).
METAL = {**PLAYER, **moves(1, 33, 319), **moves(3, 33, 45), **LONG}
CASES.update({f"metal{k}": Case((0x51000000 + 0x2D4E6F1 * k) & 0xFFFFFFFF, 10, METAL) for k in range(6)})
# Flag 7 at a target that takes a quarter (battle-doubles.md, Flag 7 and resisted moves): the player's battlers Rock and
# Steel, both or the first alone, the foes' Tackle beside Growl and Leer.
CASES.update({f"quarter-{name}-{k}": Case((0x5D800000 + 0x2E6F7B1 * k + 0x51F2B3 * i) & 0xFFFFFFFF, 6,
                                          {**PLAIN, **LONG, **{(b, 0x24): bytes([5, 8]) for b in on}})
              for i, (name, on) in enumerate((("both", (0, 2)), ("first", (0,)))) for k in range(6)})
# Withdraw (110, the user's defence +1) alone for battler 2, and beside Ralts' Tackle, past the limit of 12.
GUARD = {**moves(0, 33, 33), **moves(2, 110), **moves(1, 33, 45), **moves(3, 33, 110), **LONG}
CASES.update({f"guard{k}": Case((0x52000000 + 0x3E5F7A1 * k) & 0xFFFFFFFF, 10, GUARD) for k in range(4)})
# Calm Mind (347, effect 211: the user's special attack and special defence +1) alone for battler 2, past the limit,
# and beside Tackle for both foes (Magnemite under flags 0 and 7, Ralts under flag 7).
CALM = {**moves(0, 33, 33), **moves(2, 347), **moves(1, 33, 347), **moves(3, 33, 347), **LONG}
CASES.update({f"calm{k}": Case((0x53000000 + 0x2E6F7B1 * k) & 0xFFFFFFFF, 10, CALM) for k in range(6)})
# Lucky Chant (381, effect 240: no critical hits on the user's side for 5 turns) alone for battler 2, and beside
# Tackle for both foes.
CHANT = {**moves(0, 33, 33), **moves(2, 381), **moves(1, 33, 381), **moves(3, 33, 381), **LONG}
CASES.update({f"chant{k}": Case((0x54000000 + 0x2E6F7B1 * k) & 0xFFFFFFFF, 10, CHANT) for k in range(6)})
# Lock-On (199, effect 94) beside Tackle for both foes, their accuracy stage at 0.
LOCK = {**moves(0, 33, 33), **moves(2, 33, 33), **moves(1, 33, 199), **moves(3, 33, 199), **LONG,
        (1, 0x1E): bytes([0]), (3, 0x1E): bytes([0])}  # accuracy stages
CASES.update({f"lock{k}": Case((0x55000000 + 0x2E6F7B1 * k) & 0xFFFFFFFF, 10, LOCK) for k in range(6)})
# SonicBoom (49, effect 130) for battler 2 and beside Tackle for Magnemite; Teleport (100, effect 153) beside Tackle
# for Ralts. Seven turns: by the eighth a foe can faint, and the level gained rebuilds HP from the party.
SONIC = {**moves(0, 33, 33), **moves(2, 49), **moves(1, 33, 49), **moves(3, 33, 100), **LONG}
CASES.update({f"sonic{k}": Case((0x56000000 + 0x2E6F7B1 * k) & 0xFFFFFFFF, 7, SONIC) for k in range(6)})
# Twister (239, effect 146: both foes, flinch chance 20%) for both player battlers; Ice Fang (423, effect 274) beside
# Tackle for both foes.
TWIST = {**moves(0, 239, 239), **moves(2, 239, 239), **PLAIN_FOES, **LONG}
FANG = {**PLAYER, **moves(1, 33, 423), **moves(3, 423, 33), **LONG}
CASES.update({
	**{f"twister{k}": Case((0x57000000 + 0x2E6F7B1 * k) & 0xFFFFFFFF, 6, TWIST) for k in range(6)},
	**{f"fang{k}": Case((0x58000000 + 0x2E6F7B1 * k) & 0xFFFFFFFF, 7, FANG) for k in range(6)},
})
# Take Down (36, effect 48: a quarter of the damage back) for both player battlers.
TAKE_DOWN = {**moves(0, 36, 36), **moves(2, 36, 36), **PLAIN_FOES, **LONG}
CASES.update({f"takedown{k}": Case((0x5C800000 + 0x2E6F7B1 * k) & 0xFFFFFFFF, 6, TAKE_DOWN) for k in range(6)})
# Trainer 237's moves: Brave Bird (413), Close Combat (370) and Double Hit (458) on both sides. Four turns: by the fifth
# a foe faints and a player battler gains a level, which adds the new maximum's gain to LONG's 200 HP, above the
# Pokémon's own maximum, where the engine keeps the HP at the maximum.
STRONG = {**moves(0, 413, 370), **moves(2, 458, 458), **moves(1, 33, 413), **moves(3, 370, 458), **LONG}
CASES.update({f"strong{k}": Case((0x59000000 + 0x2E6F7B1 * k) & 0xFFFFFFFF, 4, STRONG) for k in range(6)})
# Quick Attack (98, priority +1) for both player battlers: the turn's order puts priority first, at speeds 9,
# 10, 9 and 9 (battle-doubles.md, Double battles: sorting by speed). Flag 7 with Quick Attack in the AI is not
# measured (O90).
QUICK_DOUBLES = {**moves(0, 98, 98), **moves(2, 98, 98), **PLAIN_FOES, **LONG}
CASES.update({f"quick{k}": Case((0x54000000 + 0x2B3C4D7 * k) & 0xFFFFFFFF, 8, QUICK_DOUBLES) for k in range(6)})
# Ralts with Quick Attack beside Tackle, scored under flag 7 (O90).
QUICK_AI = {**PLAYER, **moves(1, 33, 45), **moves(3, 33, 98), **LONG}
CASES.update({f"quick-ai{k}": Case((0x55000000 + 0x3C4D5E9 * k) & 0xFFFFFFFF, 10, QUICK_AI) for k in range(10)})
# A replacement (battle-doubles.md, Double battles: a replacement): battler 0 or 2 at 1 HP, so it falls and
# the third member comes in after the turn.
CASES.update({f"replace{k}": Case((0x53000000 + 0x1A2B3C5 * k) & 0xFFFFFFFF, 6,
                                  {**PLAIN, (k % 2 * 2, HP): u16(1)}, three=True) for k in range(6)})

# Thunder Shock (84, a 10% chance to paralyse; battle.md, Paralysis) for both player battlers, so a paralysed foe's
# quartered speed changes the order; and for both foes beside Tackle, scored under flag 7.
SHOCK = 84
CASES.update({
	**{f"para-player{k}": Case((0x56000000 + 0x2C3D4E5 * k) & 0xFFFFFFFF, 10,
	                           {**moves(0, SHOCK, SHOCK), **moves(2, SHOCK, SHOCK), **PLAIN_FOES, **LONG}) for k in range(6)},
	# Both foes at 8 HP and defence 5, so Thunder Shock knocks them out: the chance's draw after a knock-out.
	**{f"para-ko{k}": Case((0x58000000 + 0x1F2E3D5 * k) & 0xFFFFFFFF, 6,
	                       {**moves(0, SHOCK, SHOCK), **moves(2, SHOCK, SHOCK), **PLAIN_FOES, **WEAK_FOES}) for k in range(6)},
	**{f"para-foes{k}": Case((0x57000000 + 0x3D4E5F7 * k) & 0xFFFFFFFF, 10,
	                         {**PLAYER, **moves(1, 33, SHOCK), **moves(3, SHOCK, 33), **LONG}) for k in range(6)},
})
# Confusion (93, a 10% chance to confuse; battle.md, Confusion) for both player battlers, and for both foes beside
# Tackle, so player battlers hurt themselves.
CONFUSION = 93
CASES.update({
	**{f"conf-player{k}": Case((0x59000000 + 0x2D3E4F7 * k) & 0xFFFFFFFF, 10,
	                           {**moves(0, CONFUSION, CONFUSION), **moves(2, CONFUSION, CONFUSION), **PLAIN_FOES, **LONG})
	   for k in range(6)},
	**{f"conf-foes{k}": Case((0x5A000000 + 0x3E4F509 * k) & 0xFFFFFFFF, 10,
	                         {**PLAYER, **moves(1, 33, CONFUSION), **moves(3, CONFUSION, 33), **LONG}) for k in range(6)},
})
# Absorb (71, effect 3: the user regains half the HP lost) for both player battlers at 60 of 200 HP, so Overgrow
# raises it too; and for both foes beside Tackle, at 90 HP.
ABSORB = 71
CASES.update({
	**{f"drain-player{k}": Case((0x5B000000 + 0x2E3F40B * k) & 0xFFFFFFFF, 8,
	                            {**moves(0, ABSORB, ABSORB), **moves(2, ABSORB, ABSORB), **PLAIN_FOES, **LONG,
	                             (0, HP): u16(60), (2, HP): u16(60)}) for k in range(6)},
	**{f"drain-foes{k}": Case((0x5C000000 + 0x3F4051D * k) & 0xFFFFFFFF, 8,
	                          {**PLAYER, **moves(1, 33, ABSORB), **moves(3, ABSORB, 33), **LONG, (1, HP): u16(90),
	                           (3, HP): u16(90)}) for k in range(6)},
})
# Bite (44, effect 31: a 30% chance to flinch) for both player battlers, and for both foes beside Tackle. The
# players' Bites for 5 turns: by the sixth they knock a foe out, and the level gained rebuilds HP from the party.
BITE = 44
CASES.update({
	**{f"flinch-player{k}": Case((0x5D000000 + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                             {**moves(0, BITE, BITE), **moves(2, BITE, BITE), **PLAIN_FOES, **LONG}) for k in range(6)},
	**{f"flinch-foes{k}": Case((0x5E000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                           {**PLAYER, **moves(1, 33, BITE), **moves(3, BITE, 33), **LONG}) for k in range(6)},
})
# Abilities at an added chance (battle.md, Abilities at an added chance): the Bites and Twister above at a Magnemite with
# Shield Dust (19) and a Ralts with Inner Focus (39), the foes' Bites at player battlers with them, and the player
# battlers' Bites with Serene Grace (32).
SHIELD_DUST, SERENE_GRACE, INNER_FOCUS = 19, 32, 39
KEPT_FOES = {(1, ABILITY): bytes([SHIELD_DUST]), (3, ABILITY): bytes([INNER_FOCUS])}
KEPT_PLAYERS = {(0, ABILITY): bytes([SHIELD_DUST]), (2, ABILITY): bytes([INNER_FOCUS])}
GRACED = {(i, ABILITY): bytes([SERENE_GRACE]) for i in (0, 2)}
BITES = {**moves(0, BITE, BITE), **moves(2, BITE, BITE), **PLAIN_FOES, **LONG}
CASES.update({f"chance-{name}{k}": Case((base + 0x2F4051F * k) & 0xFFFFFFFF, 5, fields)
              for name, base, fields in (
                  ("bite", 0xC7000000, {**BITES, **KEPT_FOES}), ("twister", 0xC8000000, {**TWIST, **KEPT_FOES}),
                  ("foes", 0xC9000000, {**PLAYER, **moves(1, 33, BITE), **moves(3, BITE, 33), **LONG, **KEPT_PLAYERS}),
                  ("grace", 0xCA000000, {**BITES, **GRACED}))
              for k in range(4)})
# Burn and poison chances, and Stomp's flinch: Ember (52), Poison Sting (40) or Stomp (23) for both player battlers
# against the foes with Tackle and Growl or Leer, and for the foes beside Tackle. 300 HP, so five turns of an eighth
# each and the hits leave everyone standing.
EMBER, POISON_STING, STOMP = 52, 40, 23
SOLID = {(i, f): u16(300) for i in range(4) for f in (HP, MAX_HP)}
CASES.update({
	**{f"{name}-player{k}": Case((base + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                             {**moves(0, move, move), **moves(2, move, move), **PLAIN_FOES, **SOLID})
	   for k in range(6) for name, move, base in (("burn", EMBER, 0x61000000), ("poison", POISON_STING, 0x62000000),
	                                              ("stomp", STOMP, 0x63000000))},
	**{f"{name}-foes{k}": Case((base + 0x30516A1 * k) & 0xFFFFFFFF, 5,
	                           {**PLAYER, **moves(1, 33, move), **moves(3, move, 33), **SOLID})
	   for k in range(6) for name, move, base in (("burn", EMBER, 0x64000000), ("poison", POISON_STING, 0x65000000),
	                                              ("stomp", STOMP, 0x66000000))},
})
# Wrap (35) and Bind (20), effect 42: Wrap for both player battlers against the foes with Tackle and Growl or Leer,
# and Bind and Wrap for the foes beside Tackle. 300 HP, five turns.
WRAP, BIND = 35, 20
CASES.update({
	**{f"wrap-player{k}": Case((0x6B000000 + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                           {**moves(0, WRAP, WRAP), **moves(2, WRAP, WRAP), **PLAIN_FOES, **SOLID}) for k in range(6)},
	**{f"wrap-foes{k}": Case((0x6C000000 + 0x30516A1 * k) & 0xFFFFFFFF, 5,
	                         {**PLAYER, **moves(1, 33, BIND), **moves(3, WRAP, 33), **SOLID}) for k in range(6)},
})
# Stat drops by chance, effects 68-73: Muddy Water (330, accuracy, chance 30, both foes) and Rock Tomb (317, speed,
# 100) for the player battlers against the foes with Tackle and Growl or Leer; Mud-Slap (189, accuracy, 100) and
# Bubble (145, speed, 10, both foes) for the foes beside Tackle. 300 HP, five turns.
MUDDY_WATER, ROCK_TOMB, MUD_SLAP, BUBBLE = 330, 317, 189, 145
CASES.update({
	**{f"drop-player{k}": Case((0x6E000000 + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                           {**moves(0, MUDDY_WATER, MUDDY_WATER), **moves(2, ROCK_TOMB, ROCK_TOMB), **PLAIN_FOES,
	                            **SOLID}) for k in range(6)},
	**{f"drop-foes{k}": Case((0x6F000000 + 0x30516A1 * k) & 0xFFFFFFFF, 5,
	                         {**PLAYER, **moves(1, 33, MUD_SLAP), **moves(3, BUBBLE, 33), **SOLID}) for k in range(6)},
})
# Bide (117, effect 26): for battler 0 beside a player battler with Tackle, against the foes with Tackle and Growl or
# Leer; and for Magnemite beside Tackle, Ralts with Tackle and Growl, so Ralts's choice still opens each turn. 300 HP,
# six turns.
BIDE = 117
CASES.update({
	**{f"bide-player{k}": Case((0x70000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                           {**moves(0, BIDE, BIDE), **moves(2, 33, 33), **PLAIN_FOES, **SOLID}) for k in range(6)},
	**{f"bide-foes{k}": Case((0x71000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                         {**PLAYER, **moves(1, 33, BIDE), **moves(3, 33, 45), **SOLID}) for k in range(6)},
})
# Moves a single battle plays, at one foe: Hypnosis (95, sleep), Fury Attack (31, multi-hit), Supersonic (48,
# confusion), Night Shade (101, the user's level) and Thunder Wave (86). For the player battlers (Hypnosis and Fury
# Attack, or Supersonic and Night Shade) against the foes with Tackle and Growl or Leer; for the foes (Magnemite with
# Tackle and Thunder Wave, Ralts with Hypnosis and Tackle; or Magnemite with Tackle and Supersonic, Ralts with Tackle
# and Leer). 300 HP, five turns.
HYPNOSIS, FURY_ATTACK, SUPERSONIC, NIGHT_SHADE, THUNDER_WAVE = 95, 31, 48, 101, 86
CASES.update({
	**{f"other-player{k}": Case((0x72000000 + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                            {**moves(0, HYPNOSIS, HYPNOSIS), **moves(2, FURY_ATTACK, FURY_ATTACK), **PLAIN_FOES,
	                             **SOLID}) for k in range(6)},
	**{f"other-player-b{k}": Case((0x73000000 + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                              {**moves(0, SUPERSONIC, SUPERSONIC), **moves(2, NIGHT_SHADE, NIGHT_SHADE),
	                               **PLAIN_FOES, **SOLID}) for k in range(6)},
	**{f"other-foes{k}": Case((0x74000000 + 0x30516A1 * k) & 0xFFFFFFFF, 5,
	                          {**PLAYER, **moves(1, 33, THUNDER_WAVE), **moves(3, HYPNOSIS, 33), **SOLID})
	   for k in range(6)},
	**{f"other-foes-b{k}": Case((0x75000000 + 0x30516A1 * k) & 0xFFFFFFFF, 5,
	                            {**PLAYER, **moves(1, 33, SUPERSONIC), **moves(3, 33, 43), **SOLID})
	   for k in range(6)},
})
# A move that reaches both foes: Swift (129) for both player battlers against the foes with Tackle and Growl or Leer,
# and for the foes beside Tackle. 300 HP, five turns.
SWIFT = 129
CASES.update({
	**{f"{name}-player{k}": Case((base + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                             {**moves(0, move, move), **moves(2, move, move), **PLAIN_FOES, **SOLID})
	   for k in range(6) for name, move, base in (("swift", SWIFT, 0x67000000),)},
	**{f"{name}-foes{k}": Case((base + 0x30516A1 * k) & 0xFFFFFFFF, 5,
	                           {**PLAYER, **moves(1, 33, move), **moves(3, move, 33), **SOLID})
	   for k in range(6) for name, move, base in (("swift", SWIFT, 0x69000000),)},
})
# Faint Attack (185, effect 17: never misses) for both player battlers while the foes use Double Team or Sand Attack
# beside Tackle (4 turns: by the fifth a foe can faint, and the level gained rebuilds HP from the party), and for the
# foes beside Tackle.
FAINT_ATTACK = 185
CASES.update({
	**{f"sure-player{k}": Case((0x5F000000 + 0x2F4051F * k) & 0xFFFFFFFF, 4,
	                           {**moves(0, FAINT_ATTACK, FAINT_ATTACK), **moves(2, FAINT_ATTACK, FAINT_ATTACK),
	                            **moves(1, 104, 33), **moves(3, 28, 33), **LONG}) for k in range(6)},
	**{f"sure-foes{k}": Case((0x60000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                         {**PLAYER, **moves(1, 33, FAINT_ATTACK), **moves(3, FAINT_ATTACK, 33), **LONG})
	   for k in range(6)},
})
# Discharge (435, effect 6 at every battler but the user: a 30% chance to paralyse; battle-doubles.md,
# Discharge) for both player battlers, which hits the ally too; for both foes beside Tackle, where flag 7
# weighs the partner's type (Ralts as it is, or made Water); and at foes of 8 HP, so a foe falls before the
# rest are hit. Ralts' ability is made Run Away: Synchronize on a target of a move that reaches more than one
# is not played.
DISCHARGE, RUN_AWAY, WATER = 435, 50, 11
CALM_RALTS = {(3, ABILITY): bytes([RUN_AWAY])}
DISCHARGE_FOES = {**PLAYER, **moves(1, 33, DISCHARGE), **moves(3, DISCHARGE, 33), **SOLID, **CALM_RALTS}
CASES.update({
	**{f"discharge-player{k}": Case((0x6A000000 + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                                {**moves(0, DISCHARGE, DISCHARGE), **moves(2, DISCHARGE, DISCHARGE), **PLAIN_FOES,
	                                 **SOLID, **CALM_RALTS}) for k in range(6)},
	**{f"discharge-foes{k}": Case((0x6B000000 + 0x30516A1 * k) & 0xFFFFFFFF, 5, DISCHARGE_FOES) for k in range(6)},
	**{f"discharge-water{k}": Case((0x6C000000 + 0x30516A1 * k) & 0xFFFFFFFF, 5,
	                               {**DISCHARGE_FOES, (3, TYPES): bytes([WATER, WATER])}) for k in range(6)},
	**{f"discharge-ko{k}": Case((0x6D000000 + 0x2F4051F * k) & 0xFFFFFFFF, 3,
	                            {**moves(0, DISCHARGE, DISCHARGE), **moves(2, DISCHARGE, DISCHARGE), **PLAIN_FOES,
	                             **WEAK_FOES, **CALM_RALTS}) for k in range(6)},
})
# Future Sight (248, effect 148) for both player battlers, so the second at the same slot fails while the first is
# due, against the foes with Tackle and Growl or Leer; and for Ralts beside Tackle, so flag 0's -12 reads both sides.
FUTURE_SIGHT = 248
CASES.update({
	**{f"future-player{k}": Case((0x6E000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**moves(0, FUTURE_SIGHT, FUTURE_SIGHT), **moves(2, FUTURE_SIGHT, FUTURE_SIGHT),
	                              **PLAIN_FOES, **SOLID}) for k in range(6)},
	**{f"future-foes{k}": Case((0x6F000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                           {**PLAYER, **moves(3, FUTURE_SIGHT, 33), **SOLID}) for k in range(6)},
})
# Imprison (286, effect 192). For the foes: Magnemite with Pound and Imprison, which fails (neither player battler knows
# Pound), then Ralts with Imprison, Growl and Pound, which works (the player battlers know Growl), so flag 0 reads the
# mark both left and Ralts' own; the player battlers use Tackle, never Growl. For the player battlers, at foes that
# know none of their moves, so it always fails.
IMPRISON, POUND, GROWL = 286, 1, 45
CASES.update({
	**{f"imprison-foes{k}": Case((0x76000000 + 0x30516A1 * k) & 0xFFFFFFFF, 5,
	                             {**moves(0, 33, GROWL), **moves(2, 33, GROWL), **moves(1, POUND, IMPRISON),
	                              **moves(3, IMPRISON, GROWL, POUND), **SOLID}) for k in range(6)},
	**{f"imprison-player{k}": Case((0x77000000 + 0x2F4051F * k) & 0xFFFFFFFF, 4,
	                               {**moves(0, IMPRISON, 33), **moves(2, IMPRISON, 33), **moves(1, POUND, GROWL),
	                                **moves(3, POUND, 43), **SOLID}) for k in range(6)},
})
# Magnet Rise (393, effect 252). For the foes: Magnemite with Magnet Rise and Tackle, beside Tackle and Leer, so flag 0's
# -10 while it is up and the five turns show. For the player battlers, used every turn (it fails while it is up), against
# Ralts with Mud-Slap and Tackle, whose flag 0 gives Mud-Slap -10 at a risen target. Seven turns.
MAGNET_RISE, MUD_SLAP = 393, 189
CASES.update({
	**{f"rise-foes{k}": Case((0x78000000 + 0x30516A1 * k) & 0xFFFFFFFF, 7,
	                         {**PLAYER, **moves(1, MAGNET_RISE, 33), **moves(3, 33, 43), **SOLID}) for k in range(6)},
	**{f"rise-player{k}": Case((0x79000000 + 0x2F4051F * k) & 0xFFFFFFFF, 7,
	                           {**moves(0, MAGNET_RISE, 33), **moves(2, MAGNET_RISE, 33), **moves(1, 33, 45),
	                            **moves(3, MUD_SLAP, 33), **SOLID}) for k in range(6)},
})
# Mud Sport (300, effect 201). For the player battlers, Mud Sport every turn (again while it is up) beside Tackle, against
# Magnemite's ThunderShock (84, Electric) and Tackle and Ralts' Tackle and Growl; for the foes, Magnemite with Mud
# Sport and ThunderShock beside Ralts with Tackle and Mud Sport. Six turns.
MUD_SPORT, THUNDERSHOCK = 300, 84
CASES.update({
	**{f"mud-player{k}": Case((0x7E000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                          {**moves(0, MUD_SPORT, 33), **moves(2, MUD_SPORT, 33), **moves(1, THUNDERSHOCK, 33),
	                           **moves(3, 33, 45), **SOLID}) for k in range(6)},
	**{f"mud-foes{k}": Case((0x7F000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                        {**PLAYER, **moves(1, MUD_SPORT, THUNDERSHOCK), **moves(3, 33, MUD_SPORT), **SOLID})
	   for k in range(6)},
})
# AncientPower (246) and Silver Wind (318), effect 140: a 10% chance after the hit to raise the user's five stats by 1.
# For the player battlers against Tackle and Growl or Leer; for Magnemite and Ralts beside Tackle. Eight turns.
# Aqua Ring (392, effect 251) beside Tackle, every battler at 150 of 300 HP, for the player battlers and for the foes.
ANCIENT_POWER, SILVER_WIND, AQUA_RING = 246, 318, 392
HALF = {(i, HP): u16(150) for i in range(4)}
CASES.update({
	**{f"ancient-player{k}": Case((0x40000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                              {**moves(0, ANCIENT_POWER, 33), **moves(2, SILVER_WIND, 33), **SOLID})
	   for k in range(6)},
	**{f"ancient-foes{k}": Case((0x41000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                            {**PLAYER, **moves(1, ANCIENT_POWER, 33), **moves(3, SILVER_WIND, 33), **SOLID})
	   for k in range(6)},
	**{f"aqua-player{k}": Case((0x42000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                           {**moves(0, AQUA_RING, 33), **moves(2, AQUA_RING, 33), **SOLID, **HALF}) for k in range(6)},
	**{f"aqua-foes{k}": Case((0x43000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                         {**PLAYER, **moves(1, AQUA_RING, 33), **moves(3, 33, AQUA_RING), **SOLID, **HALF})
	   for k in range(6)},
})
# Minimize (107, effect 108: evasion up one stage and a mark on the user) beside Tackle, eight turns, so the stage
# reaches 12 and the move fails there: for the player battlers against Tackle and Growl or Leer, and for the foes.
MINIMIZE = 107
CASES.update({
	**{f"minimize-player{k}": Case((0x44000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                               {**moves(0, MINIMIZE, 33), **moves(2, MINIMIZE, 33), **SOLID}) for k in range(6)},
	**{f"minimize-foes{k}": Case((0x45000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                             {**PLAYER, **moves(1, MINIMIZE, 33), **moves(3, 33, MINIMIZE), **SOLID})
	   for k in range(6)},
})
# Wake-Up Slap (358, effect 217: double power at a sleeping target, which it wakes) beside Tackle, with both foes asleep
# for three turns at the start; and for Magnemite and Ralts beside Tackle, both player battlers asleep. Six turns.
WAKE_UP_SLAP, ASLEEP = 358, (3).to_bytes(4, "little")
CASES.update({
	**{f"slap-player{k}": Case((0x46000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                           {**moves(0, WAKE_UP_SLAP, 33), **moves(2, WAKE_UP_SLAP, 33), **SOLID,
	                            (1, STATUS): ASLEEP, (3, STATUS): ASLEEP}) for k in range(6)},
	**{f"slap-foes{k}": Case((0x47000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                         {**PLAYER, **moves(1, WAKE_UP_SLAP, 33), **moves(3, 33, WAKE_UP_SLAP), **SOLID,
	                          (0, STATUS): ASLEEP, (2, STATUS): ASLEEP}) for k in range(6)},
})
# Follow Me (266, effect 172, priority 3: the other side's single-target moves go to its user this turn). For Magnemite
# beside Ralts with Tackle and Growl, Magnemite's and Ralts' HP set per case so flag 7's table comes up in its bands; and
# for both player battlers beside Tackle against Tackle and Growl or Leer. Six turns at 300 maximum HP.
FOLLOW_ME = 266
FOLLOW_HP = [(300, 300), (200, 300), (120, 300), (80, 300), (300, 120), (300, 60)]
CASES.update({
	**{f"follow-foes{k}": Case((0x48000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                           {**PLAYER, **moves(1, FOLLOW_ME, 33), **moves(3, 33, 45), **SOLID,
	                            (1, HP): u16(FOLLOW_HP[k][0]), (3, HP): u16(FOLLOW_HP[k][1])}) for k in range(6)},
	**{f"follow-player{k}": Case((0x49000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**moves(0, FOLLOW_ME, 33), **moves(2, FOLLOW_ME, 33), **SOLID}) for k in range(6)},
})
# Metronome (118, effect 83: a move picked by draws, played as if chosen) beside Tackle, for both player battlers against
# Tackle and Growl or Leer, and for Magnemite and Ralts beside Tackle. Eight turns at 300 HP.
METRONOME = 118
CASES.update({
	**{f"metronome-player{k}": Case((0x4A000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                                {**moves(0, METRONOME, 33), **moves(2, METRONOME, 33), **SOLID}) for k in range(6)},
	**{f"metronome-foes{k}": Case((0x4B000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                              {**PLAYER, **moves(1, METRONOME, 33), **moves(3, 33, METRONOME), **SOLID})
	   for k in range(6)},
})
# Low Kick (67) and Grass Knot (447), effect 196: power from the target's weight. Beside Tackle for the player battlers
# against Tackle and Growl or Leer, and for Magnemite and Ralts. Six turns at 300 HP.
LOW_KICK, GRASS_KNOT = 67, 447
CASES.update({
	**{f"weight-player{k}": Case((0x4C000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**moves(0, LOW_KICK, 33), **moves(2, GRASS_KNOT, 33), **SOLID}) for k in range(6)},
	**{f"weight-foes{k}": Case((0x4D000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                           {**PLAYER, **moves(1, LOW_KICK, 33), **moves(3, 33, GRASS_KNOT), **SOLID})
	   for k in range(6)},
})
# Metal Claw (232, chance 10) and Meteor Mash (309, chance 20), effect 139: a chance to raise the user's attack by one.
# Beside Tackle for the player battlers and for Magnemite and Ralts. Eight turns.
METAL_CLAW, METEOR_MASH = 232, 309
CASES.update({
	**{f"claw-player{k}": Case((0x4E000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                           {**moves(0, METAL_CLAW, 33), **moves(2, METEOR_MASH, 33), **SOLID}) for k in range(6)},
	**{f"claw-foes{k}": Case((0x4F000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                         {**PLAYER, **moves(1, METAL_CLAW, 33), **moves(3, 33, METEOR_MASH), **SOLID})
	   for k in range(6)},
})
# Reflect (115, effect 65) and Light Screen (113, effect 35): five turns of cut physical or special damage at the user's
# side. For the player battlers against Thunder Shock and Tackle; for Magnemite and Ralts against Tackle and Thunder
# Shock; ten turns at 300 HP. And with Ralts at 8 HP and Magnemite at 300, the player battlers at their own HP, so a
# lone Magnemite's screen halves: eight turns.
REFLECT, LIGHT_SCREEN = 115, 113
CASES.update({
	**{f"screen-player{k}": Case((0x50000000 + 0x2F4051F * k) & 0xFFFFFFFF, 10,
	                             {**moves(0, REFLECT, 33), **moves(2, LIGHT_SCREEN, 33), **moves(1, THUNDERSHOCK, 33),
	                              **moves(3, 33, 45), **SOLID}) for k in range(6)},
	**{f"screen-foes{k}": Case((0x51000000 + 0x30516A1 * k) & 0xFFFFFFFF, 10,
	                           {**moves(0, 33), **moves(2, THUNDERSHOCK, 33), **moves(1, REFLECT, 33),
	                            **moves(3, 33, LIGHT_SCREEN), **SOLID}) for k in range(6)},
	**{f"screen-alone{k}": Case((0x52000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                            {**moves(0, 33), **moves(2, THUNDERSHOCK, 33), **moves(1, LIGHT_SCREEN, REFLECT, 33),
	                             **moves(3, 33), (1, HP): u16(300), (1, MAX_HP): u16(300), (3, HP): u16(8)})
	   for k in range(4)},
})
# Morning Sun (234), Synthesis (235) and Moonlight (236), effect 132, with no weather: half the maximum HP back. Beside
# Tackle, every battler at 150 of 300 HP, for the player battlers and for Magnemite and Ralts. Eight turns.
MORNING_SUN, SYNTHESIS, MOONLIGHT = 234, 235, 236
CASES.update({
	**{f"sun-player{k}": Case((0x53000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                          {**moves(0, MORNING_SUN, 33), **moves(2, SYNTHESIS, 33), **SOLID, **HALF}) for k in range(6)},
	**{f"sun-foes{k}": Case((0x54000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                        {**PLAYER, **moves(1, MOONLIGHT, 33), **moves(3, 33, MORNING_SUN), **SOLID, **HALF})
	   for k in range(6)},
})
# Feint (364, effect 223, priority 2): damage only at a target that protected itself this turn, so here it fails. Beside
# Tackle for the player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts. Six turns at 300 HP.
FEINT = 364
CASES.update({
	**{f"feint-player{k}": Case((0x80000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                            {**moves(0, FEINT, 33), **moves(2, FEINT, 33), **SOLID}) for k in range(6)},
	**{f"feint-foes{k}": Case((0x81000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                          {**PLAYER, **moves(1, FEINT, 33), **moves(3, 33, FEINT), **SOLID}) for k in range(6)},
})
# Effect 43, a critical hit one stage likelier: Razor Leaf (75, both foes) and Slash (163) for the player battlers
# against Tackle and Growl or Leer, and Karate Chop (2) and Slash for Magnemite and Ralts. Eight turns at 300 HP.
RAZOR_LEAF, SLASH, KARATE_CHOP = 75, 163, 2
CASES.update({
	**{f"keen-player{k}": Case((0x82000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                           {**moves(0, RAZOR_LEAF, 33), **moves(2, SLASH, 33), **SOLID}) for k in range(6)},
	**{f"keen-foes{k}": Case((0x83000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                         {**PLAYER, **moves(1, KARATE_CHOP, 33), **moves(3, 33, SLASH), **SOLID}) for k in range(6)},
})
# Gravity (356, effect 215): five turns of accuracy x 10/6. Beside Tackle with Sand Attack (28) to lower accuracy, for the
# player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts. Ten turns at 300 HP.
# Mimic (102, effect 82): the target's last move in Mimic's place for the battle. Beside Tackle for the player
# battlers against Tackle and Growl or Leer, and for Magnemite and Ralts. Six turns at 300 HP.
GRAVITY, SAND_ATTACK, MIMIC, FLYING = 356, 28, 102, 2
CASES.update({
	**{f"gravity-player{k}": Case((0x84000000 + 0x2F4051F * k) & 0xFFFFFFFF, 10,
	                              {**moves(0, GRAVITY, 33), **moves(2, 33, SAND_ATTACK), **SOLID}) for k in range(6)},
	**{f"gravity-foes{k}": Case((0x85000000 + 0x30516A1 * k) & 0xFFFFFFFF, 10,
	                            {**PLAYER, **moves(1, GRAVITY, 33), **moves(3, 33, SAND_ATTACK), **SOLID})
	   for k in range(6)},
	# Flag 7's Gravity block with floating battlers: a Flying player battler (a draw for +3), both of them (two draws),
	# and Ralts made Flying (-5 for the AI's own side).
	**{f"gravity-air{k}": Case((0x88000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                           {**PLAYER, **moves(1, GRAVITY, 33), **moves(3, 33, SAND_ATTACK), **SOLID,
	                            **[{(0, TYPES): bytes([FLYING, FLYING])},
	                               {(0, TYPES): bytes([FLYING, FLYING]), (2, TYPES): bytes([FLYING, FLYING])},
	                               {(3, TYPES): bytes([FLYING, FLYING])}][k % 3]})
	   for k in range(6)},
	**{f"mimic-player{k}": Case((0x86000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                            {**moves(0, MIMIC, 33), **moves(2, 33, MIMIC), **SOLID}) for k in range(6)},
	**{f"mimic-foes{k}": Case((0x87000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                          {**PLAYER, **moves(1, MIMIC, 33), **moves(3, 33, MIMIC), **SOLID}) for k in range(6)},
})
# Earthquake (89, effect 147): every other battler, the user's partner too. Beside Tackle for the player battlers against
# Tackle and Growl or Leer, and for Magnemite and Ralts. Six turns at 300 HP.
EARTHQUAKE = 89
CASES.update({
	**{f"quake-player{k}": Case((0x89000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                            {**moves(0, EARTHQUAKE, 33), **moves(2, 33, EARTHQUAKE), **SOLID}) for k in range(6)},
	**{f"quake-foes{k}": Case((0x8A000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                          {**PLAYER, **moves(1, EARTHQUAKE, 33), **moves(3, 33, EARTHQUAKE), **SOLID})
	   for k in range(6)},
})
# Held items 158 (hold effect 13: a quarter of the maximum HP at half or less) and 155 (effect 1: 10 HP),
# checked after a move and at the turn's end (battle-moves.md, Held items). Magnemite and Ralts hold them
# against Tackle and Growl or Leer, at 160 of 300 HP (a hit brings them to half) or at 150 (the turn's end, if
# nothing hits first). Six turns.
SITRUS, ORAN = 158, 155
CASES.update({
	**{f"berry{k}": Case((0x8B000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                     {**PLAIN, **SOLID, (1, ITEM): u16((SITRUS, ORAN)[k % 2]), (3, ITEM): u16(SITRUS),
	                      (1, HP): u16((160, 150)[k // 2 % 2]), (3, HP): u16((150, 160)[k // 2 % 2])})
	   for k in range(8)},
	# The battle won in a turn, the player's battler 0 holding 158: at 152 HP a foe's Tackle brings it to half
	# and it is used up; at 300 it is kept. Then the field's party entry shows the item (battle-moves.md, Held
	# items).
	**{f"berry-won{k}": Case((0x8D000000 + 0x2F4051F * k) & 0xFFFFFFFF, 2,
	                         {**PLAIN, **SOLID, (0, ITEM): u16(SITRUS), (0, HP): u16((152, 300)[k % 2]),
	                          (1, HP): u16(1), (3, HP): u16(1)}) for k in range(4)},
	**{f"berry-player{k}": Case((0x8C000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                            {**PLAIN, **SOLID, (0, ITEM): u16(SITRUS), (0, HP): u16(152)}) for k in range(4)},
})
# Toxic (92, effect 33): badly poisoned, losing 1/16 of the maximum HP times a counter that rises each turn. For the
# player battlers against Magnemite made Electric only (Steel turns it away) and Ralts, five turns with the foes at 600
# HP so neither faints (a level-up from a battler whose HP the case set apart from its stats is not compared); and for
# Magnemite and Ralts, six turns at 300 HP.
TOXIC, ELECTRIC = 92, 13
FOES_600 = {(i, f): u16(600) for i in (1, 3) for f in (HP, MAX_HP)}
CASES.update({
	**{f"toxic-player{k}": Case((0x8E000000 + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                            {**moves(0, TOXIC, 33), **moves(2, 33, TOXIC), **PLAIN_FOES, **SOLID, **FOES_600,
	                             (1, TYPES): bytes([ELECTRIC, ELECTRIC])}) for k in range(6)},
	**{f"toxic-foes{k}": Case((0x8F000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                          {**PLAYER, **moves(1, TOXIC, 33), **moves(3, 33, TOXIC), **SOLID}) for k in range(6)},
})
# Revenge (279) and Avalanche (419), effect 185 at priority -4: double power after a hit from the target this turn.
# Beside Tackle for the player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts. Six turns at
# 300 HP.
REVENGE, AVALANCHE = 279, 419
CASES.update({
	**{f"revenge-player{k}": Case((0x90000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                              {**moves(0, REVENGE, 33), **moves(2, 33, AVALANCHE), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"revenge-foes{k}": Case((0x91000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                            {**PLAYER, **moves(1, REVENGE, 33), **moves(3, 33, AVALANCHE), **SOLID})
	   for k in range(6)},
})
# Sucker Punch (389, effect 248, priority +1): damage only if the target has chosen a damaging move and not moved yet.
# Swagger (207, effect 118): the target's attack two stages up, then confused. Beside Tackle for the player battlers
# against Tackle and Growl or Leer, and for Magnemite and Ralts. Six turns at 300 HP.
SUCKER_PUNCH, SWAGGER = 389, 207
CASES.update({
	**{f"sucker-player{k}": Case((0x92000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**moves(0, SUCKER_PUNCH, 33), **moves(2, 33, SUCKER_PUNCH), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"sucker-foes{k}": Case((0x93000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                           {**PLAYER, **moves(1, SUCKER_PUNCH, 33), **moves(3, 33, SUCKER_PUNCH), **SOLID})
	   for k in range(6)},
	**{f"swagger-player{k}": Case((0x94000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                              {**moves(0, SWAGGER, 33), **moves(2, 33, SWAGGER), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"swagger-foes{k}": Case((0x95000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                            {**PLAYER, **moves(1, SWAGGER, 33), **moves(3, 33, SWAGGER), **SOLID})
	   for k in range(6)},
})
# Hyper Beam (63, effect 80): damage, then a turn spent recharging. Beside Tackle for the player battlers against
# Tackle and Growl or Leer; and for Magnemite or Ralts, beside the other with Tackle and Growl or Leer, so one foe's
# choice opens every turn (a foe recharging makes no draw). Six turns at 300 HP.
HYPER_BEAM = 63
CASES.update({
	**{f"recharge-player{k}": Case((0x96000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                               {**moves(0, HYPER_BEAM, 33), **moves(2, 33, HYPER_BEAM), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"recharge-foes{k}": Case((0x97000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                             {**PLAYER, **PLAIN_FOES, **(moves(1, HYPER_BEAM, 33) if k % 2 == 0 else moves(3, 33, HYPER_BEAM)),
	                              **SOLID})
	   for k in range(6)},
})
# Powder Snow (181, at both foes) and Ice Beam (58), effect 5: damage, then a 10% freeze. Beside Tackle for the player
# battlers against Tackle and Growl or Leer, and for Magnemite and Ralts. Eight cases each, six turns at 300 HP.
POWDER_SNOW, ICE_BEAM = 181, 58
CASES.update({
	**{f"freeze-player{k}": Case((0x98000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**moves(0, POWDER_SNOW, 33), **moves(2, 33, ICE_BEAM), **PLAIN_FOES, **SOLID})
	   for k in range(8)},
	**{f"freeze-foes{k}": Case((0x99000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                           {**PLAYER, **moves(1, POWDER_SNOW, 33), **moves(3, 33, ICE_BEAM), **SOLID})
	   for k in range(8)},
})
# Will-O-Wisp (261, effect 167): a burn, accuracy 75. Beside Tackle for the player battlers against Tackle and Growl
# or Leer (Ralts has Synchronize), and for Magnemite and Ralts. Six turns at 300 HP.
WILL_O_WISP = 261
CASES.update({
	**{f"wisp-player{k}": Case((0x9A000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                           {**moves(0, WILL_O_WISP, 33), **moves(2, 33, WILL_O_WISP), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"wisp-foes{k}": Case((0x9B000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                         {**PLAYER, **moves(1, WILL_O_WISP, 33), **moves(3, 33, WILL_O_WISP), **SOLID})
	   for k in range(6)},
})
# Safeguard (219, effect 124): five turns on the user's side, blocking status and confusion from moves. For the player
# battlers (Safeguard beside Tackle, Tackle beside Safeguard) against Magnemite with Tackle and Supersonic and Ralts with
# Tackle and Confuse Ray; and for the foes (Safeguard beside Tackle, Tackle beside Safeguard) against Confuse Ray and
# Tackle. Eight turns at 300 HP, so it ends.
SAFEGUARD, SUPERSONIC_MOVE, CONFUSE_RAY_MOVE = 219, 48, 109
CASES.update({
	**{f"safeguard-player{k}": Case((0x9C000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                                {**moves(0, SAFEGUARD, 33), **moves(2, 33, SAFEGUARD), **moves(1, 33, SUPERSONIC_MOVE),
	                                 **moves(3, 33, CONFUSE_RAY_MOVE), **SOLID})
	   for k in range(6)},
	**{f"safeguard-foes{k}": Case((0x9D000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                              {**moves(0, CONFUSE_RAY_MOVE, 33), **moves(2, 33, 33), **moves(1, SAFEGUARD, 33),
	                               **moves(3, 33, SAFEGUARD), **SOLID})
	   for k in range(6)},
})
# Flail (175) and Reversal (179), effect 99: power from the user's HP left. For the player battlers (Flail beside Tackle,
# Tackle beside Reversal) against Tackle and Growl or Leer, and for Magnemite and Ralts; the user's HP from full down to
# low across the cases, so each power band comes up. The player battlers use Growl against the foes' Flail, so no foe
# faints (a level gained there reads the party's HP, which the case does not set).
FLAIL, REVERSAL = 175, 179
FLAIL_HP = (300, 200, 120, 60, 30, 12)
CASES.update({
	**{f"flail-player{k}": Case((0xA0000000 + 0x2F4051F * k) & 0xFFFFFFFF, 4,
	                            {**moves(0, FLAIL, 33), **moves(2, 33, REVERSAL), **PLAIN_FOES, **SOLID,
	                             (0, HP): u16(FLAIL_HP[k]), (2, HP): u16(FLAIL_HP[-1 - k])})
	   for k in range(6)},
	**{f"flail-foes{k}": Case((0xA1000000 + 0x30516A1 * k) & 0xFFFFFFFF, 4,
	                          {**moves(0, 45, 45), **moves(2, 45, 45), **moves(1, FLAIL, 33), **moves(3, 33, REVERSAL), **SOLID,
	                           (1, HP): u16(FLAIL_HP[k]), (3, HP): u16(FLAIL_HP[-1 - k])})
	   for k in range(6)},
})
# Protect (182) and Detect (197), effect 111: priority +3, one draw against a chance halved by each use in a row; it
# fails for the last battler to act. For the player battlers (Protect beside Tackle, Tackle beside Detect) against
# Tackle and Growl or Leer; for Magnemite and Ralts with the same; and Feint (364) beside Tackle for the player battlers
# against them, which lifts a protection. Eight turns at 300 HP; the player battlers use Growl against the foes'. And
# Protect or Detect alone for all four, six turns, so the last to act fails.
PROTECT, DETECT = 182, 197
CASES.update({
	**{f"protect-player{k}": Case((0xA2000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                              {**moves(0, PROTECT, 33), **moves(2, 33, DETECT), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"protect-foes{k}": Case((0xA3000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                            {**moves(0, 45, 45), **moves(2, 45, 45), **moves(1, PROTECT, 33), **moves(3, 33, DETECT),
	                             **SOLID})
	   for k in range(6)},
	**{f"protect-last{k}": Case((0xA5000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                            {**moves(0, PROTECT), **moves(2, DETECT), **moves(1, PROTECT), **moves(3, DETECT), **SOLID})
	   for k in range(4)},
	**{f"protect-feint{k}": Case((0xA4000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                             {**moves(0, FEINT, 45), **moves(2, 45, FEINT), **moves(1, PROTECT, 33), **moves(3, 33, DETECT),
	                              **SOLID})
	   for k in range(6)},
})
# Taunt (269, effect 175): after the accuracy draw, one draw sets the target's turns, 3 to 5, which bar its moves of
# power 0. For the player battlers (Taunt beside Tackle, Tackle beside Taunt) against Tackle and Growl or Leer; and for
# Magnemite and Ralts with the same against Tackle beside Growl (the player picks the first slot, which Taunt never
# bars here). Eight turns at 300 HP, so it wears off.
TAUNT = 269
CASES.update({
	**{f"taunt-player{k}": Case((0xA6000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                            {**moves(0, TAUNT, 33), **moves(2, 33, TAUNT), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"taunt-foes{k}": Case((0xA7000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                          {**moves(0, 33, 45), **moves(2, 33, 45), **moves(1, TAUNT, 33), **moves(3, 33, TAUNT),
	                           **SOLID})
	   for k in range(6)},
})
# Torment (259, effect 165; battle-moves.md, Torment): the player battlers' (Torment beside Tackle, Tackle beside
# Torment) against Tackle and Growl or Leer, so a tormented foe alternates; and the partner's in a multi battle (Torment
# beside Tackle). Not the foes': A keeps picking a tormented player battler's barred move. Eight turns at 300 HP.
TORMENT = 259
CASES.update({
	**{f"torment-player{k}": Case((0xBA000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                              {**moves(0, TORMENT, 33), **moves(2, 33, TORMENT), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"multi-torment{k}": Case((0xBC000000 + 0x2E6F7B1 * k) & 0xFFFFFFFF, 8,
	                             {**moves(0, 33, 33), **moves(2, TORMENT, 33), **PLAIN_FOES, **SOLID}, multi=True)
	   for k in range(6)},
})
# Lightning Rod (31; battle-doubles.md, Lightning Rod): Thunder Shock (84) beside Tackle for player battler 0 with the
# ability on Magnemite, on Ralts or on player battler 2 (its own partner); and for Magnemite with Thunder Shock beside
# Tackle, Ralts with Tackle and Growl, the ability on player battler 2 or on Ralts (Magnemite's partner). Six turns at
# 300 HP.
LIGHTNING_ROD, THUNDER_SHOCK = 31, 84
ROD_AT = {"magnemite": {(1, ABILITY): bytes([LIGHTNING_ROD])}, "ralts": {(3, ABILITY): bytes([LIGHTNING_ROD])},
          "ally": {(2, ABILITY): bytes([LIGHTNING_ROD])}}
CASES.update({
	**{f"rod-player-{at}{k}": Case((0xBD000000 + 0x2F4051F * k + i * 0x100000) & 0xFFFFFFFF, 6,
	                               {**moves(0, THUNDER_SHOCK, 33), **moves(2, 33, 33), **PLAIN_FOES, **SOLID, **edit})
	   for i, (at, edit) in enumerate(ROD_AT.items()) for k in range(4)},
	**{f"rod-foes-{at}{k}": Case((0xBE000000 + 0x30516A1 * k + i * 0x100000) & 0xFFFFFFFF, 6,
	                             {**PLAYER, **moves(1, THUNDER_SHOCK, 33), **moves(3, 33, 45), **SOLID, **edit})
	   for i, (at, edit) in enumerate(ROD_AT.items()) if at != "magnemite" for k in range(4)},
})
# Toxic Spikes (390, effect 249; battle-moves.md, Toxic Spikes) in a double battle: for player battler 0 beside
# Tackle, so the third use fails. Six turns at 300 HP.
TOXIC_SPIKES = 390
CASES.update({f"tspikes-player{k}": Case((0xBF400000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
                                         {**moves(0, TOXIC_SPIKES, 33), **moves(2, 33, 33), **PLAIN_FOES, **SOLID})
              for k in range(6)})
# Blizzard (59, effect 260; battle-moves.md, Thunder and Blizzard) at both foes: for player battler 0 beside Tackle,
# with player battler 2's Hail or Tackle; and for Magnemite beside Tackle with Ralts' Tackle and Growl. Six turns at
# 300 HP.
BLIZZARD, HAIL = 59, 258
CASES.update({
	**{f"blizz-player{k}": Case((0xC1000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                            {**moves(0, BLIZZARD, 33), **moves(2, HAIL if k % 2 else 33, 33), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"blizz-foes{k}": Case((0xC1100000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                          {**PLAYER, **moves(1, BLIZZARD, 33), **moves(3, 33, 45), **SOLID})
	   for k in range(4)},
})
# Counter (68, effect 89) and Mirror Coat (243, effect 144; battle-doubles.md, Counter and Mirror Coat): for Ralts
# beside Tackle, with Magnemite's Tackle and Growl, against the player battlers' Ember and Confusion or Tackle; and
# for player battler 0 beside Tackle against Magnemite's Thunder Shock and Ralts' Confusion beside Tackle. Six turns
# at 300 HP.
COUNTER, MIRROR_COAT = 68, 243
CASES.update({
	**{f"mcoat-foes{k}": Case((0xC2300000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                          {**moves(0, EMBER, 33), **moves(2, CONFUSION, 33), **moves(1, 33, 45),
	                           **moves(3, MIRROR_COAT, 33), **SOLID})
	   for k in range(6)},
	**{f"counter-foes{k}": Case((0xC2400000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                            {**PLAYER, **moves(1, 33, 45), **moves(3, COUNTER, 33), **SOLID})
	   for k in range(4)},
	**{f"mcoat-player{k}": Case((0xC2500000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                            {**moves(0, MIRROR_COAT if k % 2 else COUNTER, 33), **moves(2, 33, 33),
	                             **moves(1, SHOCK, 33), **moves(3, CONFUSION, 33), **SOLID})
	   for k in range(6)},
})
# Horn Drill (32, effect 38; battle-doubles.md, Horn Drill): for player battler 0 beside Tackle against Tackle and
# Growl or Leer, the foes at level 10, so it fails (a knock-out would give the player a level, its HP from its
# stats); and for Magnemite beside Tackle with Ralts' Tackle and Growl, or Ralts' Horn Drill too. Six turns at 300 HP.
HORN_DRILL = 32
CASES.update({
	**{f"drill-player{k}": Case((0xC2600000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                            {**moves(0, HORN_DRILL, 33), **moves(2, 33, 33), **PLAIN_FOES, **SOLID,
	                             (1, LEVEL): bytes([10]), (3, LEVEL): bytes([10])})
	   for k in range(6)},
	**{f"drill-foes{k}": Case((0xC2700000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                          {**PLAYER, **moves(1, HORN_DRILL, 33), **moves(3, HORN_DRILL if k >= 6 else 33, 45),
	                           **SOLID})
	   for k in range(14)},
})
# Dream Eater (138, effect 8; battle-moves-2.md, Dream Eater): for Magnemite beside Tackle with player battler 0
# asleep, Ralts with Tackle and Growl; and for player battler 0 at 200 of 300 HP beside Tackle, with Ralts asleep, or
# Magnemite asleep and Ralts awake. Six turns at 300 HP.
DREAM_EATER, SLEEPING = 138, bytes([7, 0, 0, 0])
CASES.update({
	**{f"dream-foes{k}": Case((0xC2800000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                          {**PLAYER, **moves(1, DREAM_EATER, 33), **moves(3, 33, 45), **SOLID,
	                           (0, STATUS): SLEEPING})
	   for k in range(6)},
	**{f"dream-player{k}": Case((0xC2900000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                            {**moves(0, DREAM_EATER, 33), **moves(2, 33, 33), **PLAIN_FOES, **SOLID,
	                             (0, HP): u16(200), ((1 if k % 2 else 3), STATUS): SLEEPING})
	   for k in range(6)},
})
# Power Swap (384, effect 243) and Guard Swap (385, effect 244; battle-moves.md, Power Swap and Guard Swap): for player
# battler 0 beside Tackle against the foes' Growl and Leer; and for Magnemite, with the player battlers' Growl and Leer
# beside Tackle, Ralts with Tackle and Growl. Six turns at 300 HP.
POWER_SWAP, GUARD_SWAP = 384, 385
CASES.update({
	**{f"swap-player{k}": Case((0xC2000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                           {**moves(0, GUARD_SWAP if k % 2 else POWER_SWAP, 33), **moves(2, 33, 33), **PLAIN_FOES,
	                            **SOLID})
	   for k in range(6)},
	**{f"swap-foes{k}": Case((0xC2100000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                         {**moves(0, 45, 33), **moves(2, 43, 33), **moves(1, POWER_SWAP, GUARD_SWAP),
	                          **moves(3, 33, 45), **SOLID})
	   for k in range(6)},
})
# Storm Drain (114; battle-doubles.md, Lightning Rod): Water Gun (55) beside Tackle for player battler 0 with the
# ability on Magnemite, on Ralts or on player battler 2. Six turns at 300 HP.
STORM_DRAIN, WATER_GUN = 114, 55
DRAIN_AT = {at: {key: bytes([STORM_DRAIN]) for key in edit} for at, edit in ROD_AT.items()}
CASES.update({f"drain-player-{at}{k}": Case((0xBF800000 + 0x2F4051F * k + i * 0x100000) & 0xFFFFFFFF, 6,
                                            {**moves(0, WATER_GUN, 33), **moves(2, 33, 33), **PLAIN_FOES, **SOLID,
                                             **edit})
              for i, (at, edit) in enumerate(DRAIN_AT.items()) for k in range(4)})
# Dig (91, effect 256) and Bounce (340, effect 263; battle-moves.md, Bounce; Dig) in a double battle: for player
# battler 0 beside Tackle, and for Magnemite beside Tackle with Ralts' Tackle and Growl. Six turns at 300 HP.
DIG, BOUNCE = 91, 340
CASES.update({
	**{f"hide-player-{name}{k}": Case((0xC0000000 + 0x2F4051F * k + i * 0x100000) & 0xFFFFFFFF, 6,
	                                  {**moves(0, move, 33), **moves(2, 33, 33), **PLAIN_FOES, **SOLID})
	   for i, (name, move) in enumerate((("dig", DIG), ("bounce", BOUNCE))) for k in range(5)},
	**{f"hide-foes-{name}{k}": Case((0xC1000000 + 0x30516A1 * k + i * 0x100000) & 0xFFFFFFFF, 6,
	                                {**PLAYER, **moves(1, move, 33), **moves(3, 33, 45), **SOLID})
	   for i, (name, move) in enumerate((("dig", DIG), ("bounce", BOUNCE))) for k in range(5)},
})
# Curse (174, effect 109): a Ghost user pays half its maximum HP to curse a foe, which then loses a quarter of its
# maximum HP at each turn's end; any other user's Speed falls and its Attack and Defence rise. For the player battlers
# (Curse beside Tackle; and a Ghost, by its type bytes, at 999 HP with Curse beside Tackle) against Growl and Leer
# (Tackle cannot touch the Ghost); and for Magnemite made a Ghost at 999 HP and Ralts, each with Curse beside Tackle, against Growl. Three turns,
# so no curse knocks a battler out.
CURSE, GHOST = 174, 7
GHOSTLY = lambda b: {(b, TYPES): bytes((GHOST, GHOST)), (b, HP): u16(999), (b, MAX_HP): u16(999)}
CASES.update({
	**{f"curse-player{k}": Case((0xA8000000 + 0x2F4051F * k) & 0xFFFFFFFF, 3,
	                            {**moves(0, CURSE, 33), **moves(2, CURSE, 33), **moves(1, 45, 43), **moves(3, 43, 45),
	                             **SOLID, **GHOSTLY(2)})
	   for k in range(8)},
	**{f"curse-foes{k}": Case((0xA9000000 + 0x30516A1 * k) & 0xFFFFFFFF, 3,
	                          {**moves(0, 45, 45), **moves(2, 45, 45), **moves(1, CURSE, 33), **moves(3, CURSE, 33),
	                           **SOLID, **GHOSTLY(1)})
	   for k in range(8)},
})
# A Ghost's Curse whose cost, half of 300 HP, knocks its user out: just all of its HP, or more than the 1 left. By each
# battler beside a partner, the others with Gust, which a Ghost can take, and by battler 0 with a third member to come
# in. Three turns.
HALF_GHOST = lambda b, hp: {(b, TYPES): bytes((GHOST, GHOST)), (b, HP): u16(hp)}
GUSTS = {**moves(0, 16, 16), **moves(1, 16, 16), **moves(2, 16, 16), **moves(3, 16, 16), **SOLID}
CASES.update({
	**{f"cursefaint-{b}-{hp}-{k}": Case((0xAA000000 + 0x2F4051F * k + b * 0x100000 + hp) & 0xFFFFFFFF, 3,
	                                    {**GUSTS, **HALF_GHOST(b, hp), **moves(b, CURSE, 16)},
	                                    whole_hp=True, full_level=b % 2 == 1)
	   for b in range(4) for hp in (150, 1) for k in range(2)},
	**{f"cursefaint-next-{hp}-{k}": Case((0xAA800000 + 0x2F4051F * k + hp) & 0xFFFFFFFF, 3,
	                                     {**GUSTS, **HALF_GHOST(0, hp), **moves(0, CURSE, 16)},
	                                     three=True)
	   for hp in (150, 1) for k in range(2)},
})
# Aftermath (106; battle.md, Aftermath) in a double battle: on both foes or both player battlers at 5 HP, against Tackle:
# the touchers at 300 HP, at 1 HP, and at 300 HP with Damp on the holder's partner or on the toucher's.
AFTERMATH, DAMP = 106, 6
FRAIL = lambda a, b, hp: {(a, HP): u16(hp), (b, HP): u16(hp)}
AFTERMATHS = ("plain", "weak", "damp-holder", "damp-toucher")
CASES.update({f"aftermath-{side}-{name}-{k}": Case(
	(0xAB000000 + 0x2F4051F * k + (a * 4 + i) * 0x100000) & 0xFFFFFFFF, 3,
	{**PLAIN, **SOLID, (a, ABILITY): bytes([AFTERMATH]), (a + 2, ABILITY): bytes([AFTERMATH]), **FRAIL(a, a + 2, 5),
	 **(FRAIL(1 - a, 3 - a, 1) if name == "weak" else {}),
	 **({(a + 2, ABILITY): bytes([DAMP])} if name == "damp-holder" else {}),
	 **({(3 - a, ABILITY): bytes([DAMP])} if name == "damp-toucher" else {})}, whole_hp=True, full_level=True)
	for a, side in ((1, "foes"), (0, "mine")) for i, name in enumerate(AFTERMATHS) for k in range(3)})
# Spite (180, effect 100): after the accuracy draw, the target's last move loses 4 PP, or what it has left. For the
# player battlers (Spite beside Tackle, Tackle beside Spite) against Tackle and Growl or Leer; and for Magnemite and
# Ralts with the same against Tackle in both slots, so the first slot holding it pays. Eight turns at 300 HP.
SPITE = 180
CASES.update({
	**{f"spite-player{k}": Case((0xAA000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                            {**moves(0, SPITE, 33), **moves(2, 33, SPITE), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"spite-foes{k}": Case((0xAB000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                          {**PLAYER, **moves(1, SPITE, 33), **moves(3, 33, SPITE), **SOLID})
	   for k in range(6)},
})
# Water Sport (346, effect 210): Mud Sport's twin, with its own mark, halving Fire moves. As the mud cases with Ember
# (52, Fire) in place of ThunderShock. Six turns.
WATER_SPORT = 346
CASES.update({
	**{f"water-player{k}": Case((0xAC000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                            {**moves(0, WATER_SPORT, 33), **moves(2, WATER_SPORT, 33), **moves(1, EMBER, 33),
	                             **moves(3, 33, 45), **SOLID}) for k in range(6)},
	**{f"water-foes{k}": Case((0xAD000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                          {**PLAYER, **moves(1, WATER_SPORT, EMBER), **moves(3, 33, WATER_SPORT), **SOLID})
	   for k in range(6)},
})
# Gust (16, effect 149), Splash (150, effect 85), Magnitude (222, effect 126, at every other battler) and Charge (268,
# effect 174, with ThunderShock). Each beside Tackle (Charge beside ThunderShock) for the player battlers against
# Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle. At 999 HP, so Magnitude knocks no one out.
GUST, SPLASH, MAGNITUDE, CHARGE = 16, 150, 222, 268
BIG = {(i, f): u16(999) for i in range(4) for f in (HP, MAX_HP)}
# The touch abilities in a double battle (battle.md, Abilities): Static, Rough Skin, Effect Spore, Poison Point, Flame
# Body and Cute Charm on both foes against the player battlers' Tackle, and on both player battlers against the foes'
# Tackle and Growl or Leer, at 999 HP.
# Soundproof (43) in a double battle (battle.md, Abilities): on one foe against the player battlers' Hyper Voice (304,
# at both foes) and Growl, or Supersonic (48) at a foe; and on both player battlers against the foes' Growl and Leer.
SOUNDPROOF = 43
CASES.update({
	**{f"sound-foe{k}": Case((0xB2000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                         {**moves(0, 304, 33), **moves(2, [45, 48][k % 2], 33), **PLAIN_FOES, **BIG,
	                          ((1, 3)[k // 2 % 2], ABILITY): bytes([SOUNDPROOF])})
	   for k in range(8)},
	**{f"sound-mine{k}": Case((0xB2800000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                          {**PLAIN, **BIG, (0, ABILITY): bytes([SOUNDPROOF]), (2, ABILITY): bytes([SOUNDPROOF])})
	   for k in range(4)},
})
TOUCHES = (("static", 9), ("roughskin", 24), ("effectspore", 27), ("poisonpoint", 38), ("flamebody", 49),
           ("cutecharm", 56))
CASES.update({
	**{f"touch-{name}-foes{k}": Case((0xB1000000 + 0x2F4051F * k + ability * 0x10000) & 0xFFFFFFFF, 6,
	                                 {**PLAIN, **BIG, (1, ABILITY): bytes([ability]), (3, ABILITY): bytes([ability])})
	   for name, ability in TOUCHES for k in range(4)},
	**{f"touch-{name}-mine{k}": Case((0xB1800000 + 0x30516A1 * k + ability * 0x10000) & 0xFFFFFFFF, 6,
	                                 {**PLAIN, **BIG, (0, ABILITY): bytes([ability]), (2, ABILITY): bytes([ability])})
	   for name, ability in TOUCHES for k in range(4)},
})
CASES.update({
	**{f"{name}-player{k}": Case((base + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                             {**moves(0, move, other), **moves(2, other, move), **PLAIN_FOES, **BIG})
	   for k in range(6) for name, move, other, base in (("gust", GUST, 33, 0xAE000000), ("splash", SPLASH, 33, 0xB0000000),
	                                                     ("magnitude", MAGNITUDE, 33, 0xB2000000),
	                                                     ("charge", CHARGE, THUNDERSHOCK, 0xB4000000))},
	**{f"{name}-foes{k}": Case((base + 0x30516A1 * k) & 0xFFFFFFFF, 5,
	                           {**PLAYER, **moves(1, move, other), **moves(3, other, move), **BIG})
	   for k in range(6) for name, move, other, base in (("gust", GUST, 33, 0xAF000000), ("splash", SPLASH, 33, 0xB1000000),
	                                                     ("magnitude", MAGNITUDE, 33, 0xB3000000),
	                                                     ("charge", CHARGE, THUNDERSHOCK, 0xB5000000))},
})
# Endeavor (283, effect 189: the target's HP down to the user's) beside Tackle for the player battlers, the user's HP
# from 300 of 300 (equal: it fails) down to 12, against Tackle and Growl or Leer; and for Magnemite and Ralts against
# Growl. Rage (99, effect 81: attack up when hit while raging) the same way at 300 HP, six turns.
ENDEAVOR, RAGE = 283, 99
CASES.update({
	**{f"endeavor-player{k}": Case((0xB6000000 + 0x2F4051F * k) & 0xFFFFFFFF, 4,
	                               {**moves(0, ENDEAVOR, 33), **moves(2, 33, ENDEAVOR), **PLAIN_FOES, **SOLID,
	                                (0, HP): u16(FLAIL_HP[k]), (2, HP): u16(FLAIL_HP[-1 - k])})
	   for k in range(6)},
	**{f"endeavor-foes{k}": Case((0xB7000000 + 0x30516A1 * k) & 0xFFFFFFFF, 4,
	                             {**moves(0, 45, 45), **moves(2, 45, 45), **moves(1, ENDEAVOR, 33),
	                              **moves(3, 33, ENDEAVOR), **SOLID,
	                              (1, HP): u16(FLAIL_HP[k]), (3, HP): u16(FLAIL_HP[-1 - k])})
	   for k in range(6)},
	**{f"rage-player{k}": Case((0xB8000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                           {**moves(0, RAGE, 33), **moves(2, 33, RAGE), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"rage-foes{k}": Case((0xB9000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                         {**PLAYER, **moves(1, RAGE, 33), **moves(3, 33, RAGE), **SOLID})
	   for k in range(6)},
})
# Rage's clear with another bit of +0x70 set: the rage-foes cases with Defense Curl's bit (0x40000000) on both foes,
# which must survive the clear (battle-moves.md, Rage).
CURLED = (0x40000000).to_bytes(4, "little")
CASES.update({
	f"rage-curled{k}": Case((0xBE000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                        {**PLAYER, **moves(1, RAGE, 33), **moves(3, 33, RAGE), **SOLID,
	                         (1, CONDITION): CURLED, (3, CONDITION): CURLED})
	for k in range(6)
})
# Hidden Power (237, effect 135: type and power from the IVs, battler +0x14) beside Tackle for the player battlers, at
# six IV words, against Tackle and Growl or Leer; and for Magnemite and Ralts against Growl. Encore (227, effect 90: the
# target repeats its last move) the same way, six turns at 300 HP.
HIDDEN_POWER, ENCORE = 237, 227
HIDDEN_IVS = (0, 0x3FFFFFFF, 0x2AAAAAAA, 0x15555555, 0x0F0F0F0F, 0x3C3C3C3C)
CASES.update({
	**{f"hidden-player{k}": Case((0xBA000000 + 0x2F4051F * k) & 0xFFFFFFFF, 4,
	                             {**moves(0, HIDDEN_POWER, 33), **moves(2, 33, HIDDEN_POWER), **PLAIN_FOES, **SOLID,
	                              (0, IVS): HIDDEN_IVS[k].to_bytes(4, "little"),
	                              (2, IVS): HIDDEN_IVS[-1 - k].to_bytes(4, "little")})
	   for k in range(6)},
	**{f"hidden-foes{k}": Case((0xBB000000 + 0x30516A1 * k) & 0xFFFFFFFF, 4,
	                           {**moves(0, 45, 45), **moves(2, 45, 45), **moves(1, HIDDEN_POWER, 33),
	                            **moves(3, 33, HIDDEN_POWER), **SOLID,
	                            (1, IVS): HIDDEN_IVS[k].to_bytes(4, "little"),
	                            (3, IVS): HIDDEN_IVS[-1 - k].to_bytes(4, "little")})
	   for k in range(6)},
	**{f"encore-player{k}": Case((0xBC000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**moves(0, ENCORE, 33), **moves(2, 33, ENCORE), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"encore-foes{k}": Case((0xBD000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                           {**PLAYER, **moves(1, ENCORE, 33), **moves(3, 33, ENCORE), **SOLID})
	   for k in range(6)},
})
# Selfdestruct (120, effect 7: the user faints, every other battler hit), Rollout (205, effect 117: five turns, power
# doubling), Endure (203, effect 116: the user keeps 1 HP this turn) and Leech Seed (73, effect 84: the target loses an
# eighth at each turn's end to the user's side). Each beside Tackle for the player battlers against Tackle and Growl or
# Leer, and for Magnemite and Ralts against Tackle, at 999 HP; Selfdestruct three turns (a foe that blows itself up
# gives a level from the player battlers' real experience, so the made-up maximum HP changes after it).
SELFDESTRUCT, ROLLOUT, ENDURE, LEECH_SEED = 120, 205, 203, 73
CASES.update({
	**{f"selfdestruct-foes{k}": Case((0xBF000000 + 0x30516A1 * k) & 0xFFFFFFFF, 3,
	                                 {**PLAYER, **moves(1, SELFDESTRUCT, 33), **moves(3, 33, SELFDESTRUCT), **BIG})
	   for k in range(12)},
	**{f"selfdestruct-player{k}": Case((0xC6000000 + 0x2F4051F * k) & 0xFFFFFFFF, 3,
	                                   {**moves(0, SELFDESTRUCT, 33), **moves(2, 33, SELFDESTRUCT), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"{name}-player{k}": Case((base + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**moves(0, move, 33), **moves(2, 33, move), **PLAIN_FOES, **BIG})
	   for k in range(6) for name, move, base in (("rollout", ROLLOUT, 0xC0000000), ("endure", ENDURE, 0xC2000000),
	                                               ("leech", LEECH_SEED, 0xC4000000))},
	**{f"{name}-foes{k}": Case((base + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                           {**PLAYER, **moves(1, move, 33), **moves(3, 33, move), **BIG})
	   for k in range(6) for name, move, base in (("endure", ENDURE, 0xC3000000), ("leech", LEECH_SEED, 0xC5000000))},
	# Endure at 3 HP, where a Tackle would knock the user out: for both player battlers, and for both foes.
	**{f"endure-low-player{k}": Case((0xC7000000 + 0x2F4051F * k) & 0xFFFFFFFF, 3,
	                                 {**moves(0, ENDURE, 33), **moves(2, 33, ENDURE), **PLAIN_FOES, **BIG,
	                                  (0, HP): u16(3), (2, HP): u16(3)}) for k in range(6)},
	**{f"endure-low-foes{k}": Case((0xC8000000 + 0x30516A1 * k) & 0xFFFFFFFF, 3,
	                               {**PLAYER, **moves(1, ENDURE, 33), **moves(3, 33, ENDURE), **BIG,
	                                (1, HP): u16(3), (3, HP): u16(3)}) for k in range(6)},
	# One Rollout user among the foes: the other's pick opens each turn of the record, as a locked foe is not asked.
	**{f"rollout-foe{b}-{k}": Case((0xC1000000 + 0x100000 * b + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                               {**PLAYER, **PLAIN_FOES, **moves(b, ROLLOUT, 33), **BIG})
	   for b in (1, 3) for k in range(6)},
})
# Copycat (383, effect 242: the battle's last move used) beside Tackle for the player battlers against Tackle and Growl
# or Leer, and for Magnemite and Ralts against Tackle; Stockpile (254, effect 160), Spit Up (255, effect 161) and
# Swallow (256, effect 162) for the foes beside Tackle, at half their HP so Swallow heals, and Stockpile alone for the
# player battlers. Six turns at 999 HP.
COPYCAT, STOCKPILE, SPIT_UP, SWALLOW = 383, 254, 255, 256
HALF_FOES = {(i, HP): u16(500) for i in (1, 3)}
CASES.update({
	**{f"copycat-player{k}": Case((0xC9000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                              {**moves(0, COPYCAT, 33), **moves(2, 33, COPYCAT), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"copycat-foes{k}": Case((0xCA000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                            {**PLAYER, **moves(1, COPYCAT, 33), **moves(3, 33, COPYCAT), **BIG})
	   for k in range(6)},
	**{f"stockpile-player{k}": Case((0xCB000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                                {**moves(0, STOCKPILE, 33), **moves(2, 33, STOCKPILE), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"stockpile-foes{k}": Case((0xCC000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                              {**PLAYER, **moves(1, STOCKPILE, SPIT_UP, SWALLOW, 33),
	                               **moves(3, 33, STOCKPILE, SPIT_UP, SWALLOW), **BIG, **HALF_FOES})
	   for k in range(12)},
	# Magnemite with Stockpile and Spit Up, Ralts with Stockpile and Swallow, at 999 HP, eight turns: the counts build
	# past 1 before the release.
	**{f"stockpile-build{k}": Case((0xCD000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                               {**PLAYER, **moves(1, STOCKPILE, SPIT_UP), **moves(3, STOCKPILE, SWALLOW), **BIG})
	   for k in range(8)},
})
# Frustration (218, effect 123) and Return (216, effect 121): power from the friendship. For the player battlers with
# Frustration and Return against Tackle and Growl or Leer, at friendship 0, 100 and 255 (two cases each), and for
# Magnemite with Frustration and Ralts with Return against Tackle, at the same three. Five turns at 999 HP.
FRUSTRATION, RETURN = 218, 216
FRIENDSHIPS = (0, 100, 255)
CASES.update({
	**{f"frustration-player{k}": Case((0xCE000000 + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                                  {**moves(0, FRUSTRATION, 33), **moves(2, RETURN, 33), **PLAIN_FOES, **BIG,
	                                   **{(i, FRIENDSHIP): bytes([FRIENDSHIPS[k % 3]]) for i in (0, 2)}})
	   for k in range(6)},
	**{f"frustration-foes{k}": Case((0xCF000000 + 0x30516A1 * k) & 0xFFFFFFFF, 5,
	                                {**PLAYER, **moves(1, FRUSTRATION, 33), **moves(3, 33, RETURN), **BIG,
	                                 **{(i, FRIENDSHIP): bytes([FRIENDSHIPS[k % 3]]) for i in (1, 3)}})
	   for k in range(6)},
})
# Payback (371, effect 230), Tickle (321, effect 205), Worry Seed (388, effect 247), Disable (50, effect 86) and Helping
# Hand (270, effect 176), each beside Tackle for the player battlers against Tackle and Growl or Leer, and for
# Magnemite and Ralts against Tackle, six turns at 999 HP. Disable for the player battlers only: a disabled Tackle in
# the player's slot would leave the touch with no move.
PAYBACK, TICKLE, WORRY_SEED, DISABLE, HELPING_HAND = 371, 321, 388, 50, 270
CASES.update({
	**{f"{name}-player{k}": Case((base + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**moves(0, move, 33), **moves(2, 33, move), **PLAIN_FOES, **BIG})
	   for k in range(6) for name, move, base in (("payback", PAYBACK, 0xD0000000), ("tickle", TICKLE, 0xD2000000),
	                                               ("worryseed", WORRY_SEED, 0xD4000000),
	                                               ("disable", DISABLE, 0xD6000000),
	                                               ("helpinghand", HELPING_HAND, 0xD7000000))},
	**{f"{name}-foes{k}": Case((base + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                           {**PLAYER, **moves(1, move, 33), **moves(3, 33, move), **BIG})
	   for k in range(6) for name, move, base in (("payback", PAYBACK, 0xD1000000), ("tickle", TICKLE, 0xD3000000),
	                                               ("worryseed", WORRY_SEED, 0xD5000000),
	                                               ("helpinghand", HELPING_HAND, 0xD8000000))},
})
# Dragon Rage (82, effect 41), Soft-Boiled (135, effect 32), Fury Cutter (210, effect 119), Refresh (287, effect 193)
# and Acupressure (367, effect 226), each beside Tackle for the player battlers against Tackle and Growl or Leer, and
# for Magnemite and Ralts against Tackle, six turns at 999 HP. Soft-Boiled's battlers start at 500 HP; Refresh's
# player battlers start burned and its foes poisoned.
DRAGON_RAGE, SOFT_BOILED, FURY_CUTTER, REFRESH, ACUPRESSURE = 82, 135, 210, 287, 367
BURNED, POISONED = bytes([0x10, 0, 0, 0]), bytes([0x08, 0, 0, 0])
# Heal Bell (215, effect 102; battle-doubles.md, Heal Bell) for Magnemite beside Tackle, burned, with Ralts poisoned
# beside Tackle and Growl, or Ralts alone poisoned. Six turns at 300 HP.
HEAL_BELL = 215
CASES.update({
	**{f"healbell-foes{k}": Case((0xC2200000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                             {**PLAYER, **moves(1, HEAL_BELL, 33), **moves(3, 33, 45), **SOLID,
	                              **({} if k % 2 else {(1, STATUS): BURNED}), (3, STATUS): POISONED})
	   for k in range(8)},
})
HALF = {(i, HP): u16(500) for i in range(4)}
SURVEY2_EXTRA = {"softboiled": HALF, "refresh": {(0, STATUS): BURNED, (2, STATUS): BURNED,
                                                 (1, STATUS): POISONED, (3, STATUS): POISONED}}
SURVEY2 = (("dragonrage", DRAGON_RAGE, 0xE0000000), ("softboiled", SOFT_BOILED, 0xE2000000),
           ("furycutter", FURY_CUTTER, 0xE4000000), ("refresh", REFRESH, 0xE6000000),
           ("acupressure", ACUPRESSURE, 0xE8000000))
CASES.update({
	**{f"{name}-player{k}": Case((base + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**moves(0, move, 33), **moves(2, 33, move), **PLAIN_FOES, **BIG,
	                              **SURVEY2_EXTRA.get(name, {})})
	   for k in range(6) for name, move, base in SURVEY2},
	**{f"{name}-foes{k}": Case((base + 0x1000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                           {**PLAYER, **moves(1, move, 33), **moves(3, 33, move), **BIG,
	                            **SURVEY2_EXTRA.get(name, {})})
	   for k in range(6) for name, move, base in SURVEY2},
})
# Tailwind (366, effect 225), beside Tackle for the player battlers against Tackle and Growl or Leer, and for
# Magnemite and Ralts against Tackle, eight turns at 999 HP: long enough for it to end and be used again.
TAILWIND = 366
CASES.update({
	**{f"tailwind-player{k}": Case((0xEA000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                               {**moves(0, TAILWIND, 33), **moves(2, 33, TAILWIND), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"tailwind-foes{k}": Case((0xEB000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                             {**PLAYER, **moves(1, TAILWIND, 33), **moves(3, 33, TAILWIND), **BIG})
	   for k in range(6)},
})
# Sandstorm (201, effect 115), every battler at 999 HP so it runs out and comes again in eight turns: beside Tackle
# for the player battlers against Tackle and Growl or Leer, and for the foes; with Ember into Rock-typed foes (the
# Special Defence rise); into Sand Veil foes (the accuracy fall); and beside Morning Sun at 300 HP (the heal).
SANDSTORM, ROCK, SAND_VEIL = 201, 5, 8
SAND_FOES = {**moves(1, 33, SANDSTORM), **moves(3, SANDSTORM, 33)}
CASES.update({
	**{f"sand-player{k}": Case((0xEC000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                           {**moves(0, SANDSTORM, 33), **moves(2, 33, SANDSTORM), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"sand-foes{k}": Case((0xED000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                         {**PLAYER, **SAND_FOES, **BIG, **[{}, {(1, TYPES): bytes([ROCK, ROCK])},
	                                                           {(3, TYPES): bytes([ROCK, ROCK])}][k % 3]})
	   for k in range(6)},
	**{f"sand-rock{k}": Case((0xEE000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                         {**moves(0, SANDSTORM, EMBER), **moves(2, EMBER), **PLAIN_FOES, **BIG,
	                          (1, TYPES): bytes([ROCK, ROCK]), (3, TYPES): bytes([ROCK, ROCK])})
	   for k in range(6)},
	**{f"sand-veil{k}": Case((0xEF000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                         {**moves(0, SANDSTORM, 33), **moves(2, 33), **PLAIN_FOES, **BIG,
	                          (1, ABILITY): bytes([SAND_VEIL]), (3, ABILITY): bytes([SAND_VEIL])})
	   for k in range(6)},
	**{f"sand-sun{k}": Case((0xF0000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                        {**moves(0, SANDSTORM, 33), **moves(2, MORNING_SUN, 33), **PLAIN_FOES, **BIG,
	                         (2, HP): u16(300)})
	   for k in range(6)},
})
# Stealth Rock (446, effect 266): for the foes beside Tackle at 999 HP, with player battler 0 or 2 at 8 to 24
# HP so it falls and the third member comes in onto the rocks; and for the player battlers beside Tackle against
# Tackle and Growl or Leer, every battler at 999 HP, eight turns, so a second use fails.
STEALTH_ROCK = 446
BIG_FOES = {(i, f): u16(999) for i in (1, 3) for f in (HP, MAX_HP)}   # no foe falls, so no level is gained
CASES.update({
	**{f"rocks-foes{k}": Case((0xF1000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                          {**PLAYER, **moves(1, STEALTH_ROCK, 33), **moves(3, 33, STEALTH_ROCK),
	                           **BIG_FOES, (k % 2 * 2, HP): u16(8 + 8 * (k % 3))}, three=True)
	   for k in range(6)},
	**{f"rocks-player{k}": Case((0xF2000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                            {**moves(0, STEALTH_ROCK, 33), **moves(2, 33, STEALTH_ROCK), **PLAIN_FOES,
	                             **BIG})
	   for k in range(6)},
})
# Spikes (191, effect 112) the same way.
SPIKES = 191
CASES.update({
	**{f"spikes-foes{k}": Case((0xF2800000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                           {**PLAYER, **moves(1, SPIKES, 33), **moves(3, 33, SPIKES), **BIG_FOES, (k % 2 * 2, HP): u16(8 + 8 * (k % 3))}, three=True)
	   for k in range(6)},
	**{f"spikes-player{k}": Case((0xF2C00000 + 0x30516A1 * k) & 0xFFFFFFFF, 8, {**moves(0, SPIKES, 33), **moves(2, 33, SPIKES), **PLAIN_FOES, **BIG})
	   for k in range(4)},
})
# Healing Wish (361, effect 220): a player's battler with a hurt third member behind it, with nobody, and onto
# Stealth Rock.
WISH, HURT = 361, 5
WISHED = 4000   # frames with no draw until the members surely show after it
CASES.update({
	**{f"wish-first{k}": Case((0xF3000000 + 0x2F4051F * k) & 0xFFFFFFFF, 3, {**PLAIN, **BIG_FOES, **moves(0, WISH)}, three=True, third_hp=HURT, settle=WISHED, idle=3 * WISHED)
	   for k in range(6)},
	**{f"wish-second{k}": Case((0xF3100000 + 0x2F4051F * k) & 0xFFFFFFFF, 3, {**PLAIN, **BIG_FOES, **moves(2, WISH)}, three=True, third_hp=HURT, settle=WISHED, idle=3 * WISHED)
	   for k in range(6)},
	**{f"wish-rocks{k}": Case((0xF3200000 + 0x2F4051F * k) & 0xFFFFFFFF, 3,
	                          {**PLAIN, **BIG_FOES, **moves(0, WISH), **moves(3, STEALTH_ROCK, 33), (0, 0x06): u16(1)}, three=True, third_hp=HURT, settle=WISHED, idle=3 * WISHED)
	   for k in range(6)},
	**{f"wish-nobody{k}": Case((0xF3300000 + 0x2F4051F * k) & 0xFFFFFFFF, 2, {**PLAIN, **BIG, **moves(0, WISH)}) for k in range(4)},
})
# Baton Pass and U-turn by a player's battler, its partner hitting before or after it; the stages at +2 pass or not.
# The third member has battler 2's moves, so a second turn there would ask again: one turn.
PASSED = {(0, 0x19): bytes([8]), (2, 0x19): bytes([8])}   # Attack +2
for i, (name, edits) in enumerate((
		("baton-first", moves(0, 226)), ("baton-second", moves(2, 226)), ("uturn-first", moves(0, 369)), ("uturn-second", moves(2, 369)))):
	CASES.update({f"mine-{name}{k}": Case((0xF3800000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 1 if "second" in name else 2, {**PLAIN, **BIG_FOES, **PASSED, **edits},
	                                      three=True, passes=True, settle=WISHED, idle=3 * WISHED) for k in range(4)})
# Snatch (289, effect 195): who takes what, by a foe or a player's battler, from the other side and from its partner, with two that wait,
# with Pressure, and a move for the whole side. HALF leaves Recover something to do.
SNATCH, DANCE, RECOVER, REFLECT, HALF = 289, 14, 105, 115, {(i, HP): u16(400) for i in range(4)}
for i, (name, edits) in enumerate((
		("foe", {**moves(1, SNATCH), **moves(3, 33), **moves(0, DANCE), **moves(2, RECOVER)}),
		("foes", {**moves(1, SNATCH), **moves(3, SNATCH), **moves(0, DANCE), **moves(2, RECOVER)}),
		("foes-slow", {**moves(1, SNATCH), **moves(3, SNATCH), **moves(0, DANCE), **moves(2, RECOVER), (1, 0x06): u16(1)}),
		("partner", {**moves(1, SNATCH), **moves(3, DANCE), **moves(0, 33), **moves(2, 33)}),
		("mine", {**moves(0, SNATCH), **moves(2, 33), **moves(1, DANCE), **moves(3, RECOVER)}),
		("mine-partner", {**moves(0, SNATCH), **moves(2, RECOVER), **moves(1, 33), **moves(3, 33)}),
		("side", {**moves(1, SNATCH), **moves(3, 33), **moves(0, REFLECT), **moves(2, 33)}),
		("pressed", {**moves(1, SNATCH), **moves(3, 33), **moves(0, DANCE), **moves(2, RECOVER), (0, ABILITY): bytes([46]), (2, ABILITY): bytes([65])}))):
	CASES.update({f"snatch-{name}{k}": Case((0xF4000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 2, {**BIG, **HALF, **edits}) for k in range(4)})
# Sunny Day (241, effect 137), every battler at 999 HP so it runs out and comes again in eight turns: beside
# Water Gun, Sandstorm (one weather in place of the other), Ember, and Morning Sun at 300 HP (the heal) for
# the player battlers against Tackle and Growl or Leer; and for the foes beside Ember and Water Gun, and Growl
# (flag 0's -8).
SUNNY_DAY, WATER_GUN = 241, 55
CASES.update({
	**{f"sun-player{k}": Case((0xF5000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                          {**moves(0, SUNNY_DAY, EMBER), **moves(2, WATER_GUN, SUNNY_DAY), **PLAIN_FOES,
	                           **BIG})
	   for k in range(6)},
	**{f"sun-foes{k}": Case((0xF6000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                        {**PLAYER, **moves(1, EMBER, SUNNY_DAY), **moves(3, SUNNY_DAY, WATER_GUN), **BIG})
	   for k in range(6)},
	**{f"sun-sand{k}": Case((0xF7000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                        {**moves(0, SUNNY_DAY, EMBER), **moves(2, SANDSTORM, WATER_GUN), **PLAIN_FOES,
	                         **BIG})
	   for k in range(6)},
	**{f"sun-growl{k}": Case((0xF9000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                         {**PLAYER, **moves(1, SUNNY_DAY, 45), **moves(3, 45, SUNNY_DAY), **BIG})
	   for k in range(6)},
	**{f"sun-fire{k}": Case((0xFA000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                        {**moves(0, SUNNY_DAY, 33), **moves(2, EMBER, 33), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"sun-heal{k}": Case((0xF8000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                        {**moves(0, SUNNY_DAY, 33), **moves(2, MORNING_SUN, 33), **PLAIN_FOES, **BIG,
	                         (2, HP): u16(300)})
	   for k in range(6)},
})
# Rain Dance (240, effect 136) and Hail (258, effect 164), every battler at 999 HP so the weather runs out and
# comes again in eight turns. For the player battlers against Tackle and Growl or Leer: Rain Dance beside
# Water Gun, Ember and Morning Sun at 300 HP; Hail beside Tackle, into Ice-typed foes, and beside Rain Dance
# (one weather in place of the other). For Magnemite, Rain Dance or Hail beside Growl (flag 0's -8), with
# Ralts on Tackle and Growl.
RAIN_DANCE, HAIL, ICE = 240, 258, 15
CASES.update({
	**{f"rain-player{k}": Case((0xD0000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                           {**moves(0, RAIN_DANCE, 33), **moves(2, WATER_GUN, 33), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"rain-fire{k}": Case((0xD1000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                         {**moves(0, RAIN_DANCE, 33), **moves(2, EMBER, 33), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"rain-heal{k}": Case((0xD2000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                         {**moves(0, RAIN_DANCE, 33), **moves(2, MORNING_SUN, 33), **PLAIN_FOES, **BIG,
	                          (2, HP): u16(300)})
	   for k in range(6)},
	**{f"rain-foes{k}": Case((0xD3000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                         {**PLAYER, **moves(1, RAIN_DANCE, 45), **moves(3, 33, 45), **BIG})
	   for k in range(6)},
	**{f"hail-player{k}": Case((0xD4000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                           {**moves(0, HAIL, 33), **moves(2, 33, 33), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"hail-ice{k}": Case((0xD5000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                        {**moves(0, HAIL, 33), **moves(2, 33, 33), **PLAIN_FOES, **BIG,
	                         (1, TYPES): bytes([ICE, ICE]), (3, TYPES): bytes([ICE, ICE])})
	   for k in range(6)},
	**{f"hail-rain{k}": Case((0xD6000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                         {**moves(0, HAIL, 33), **moves(2, RAIN_DANCE, 33), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"hail-foes{k}": Case((0xD7000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                         {**PLAYER, **moves(1, HAIL, 45), **moves(3, 33, 45), **BIG})
	   for k in range(6)},
})
# Chatter (448, effect 267) by a battler that is not Chatot: beside Tackle for the player battlers against
# Tackle and Growl or Leer, and for the foes, every battler at 999 HP.
CHATTER = 448
CASES.update({
	**{f"chatter-player{k}": Case((0xFB000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                              {**moves(0, CHATTER, 33), **moves(2, CHATTER, 33), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"chatter-foes{k}": Case((0xFC000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                            {**PLAYER, **moves(1, CHATTER, 33), **moves(3, 33, CHATTER), **BIG})
	   for k in range(6)},
})
# Uproar (253, effect 159: a random foe, locked for 3 to 6 turns): for player battler 0 beside Tackle against
# Tackle and Growl or Leer, and for Magnemite beside Tackle (with Ralts on Tackle and Growl, whose AI draws
# open each turn: with both foes locked, no draw marks one), every battler at 999 HP, eight turns.
UPROAR = 253
CASES.update({
	**{f"uproar-player{k}": Case((0xFD000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                             {**moves(0, UPROAR, 33), **moves(2, 33, 33), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"uproar-foes{k}": Case((0xFE000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                           {**PLAYER, **moves(1, UPROAR, 33), **moves(3, 33, 45), **BIG})
	   for k in range(6)},
})
# Natural Gift (363, effect 222; battle-moves.md, Natural Gift) in a double battle beside Tackle, holding berry
# 168, 172 or 177 (berries that do nothing held): for player battler 0, and for Magnemite with Ralts on Tackle and
# Growl. Six turns at 300 HP.
NATURAL_GIFT, GIFT_BERRIES = 363, (168, 172, 177)
CASES.update({
	**{f"gift-player{k}": Case((0xC6000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                           {**moves(0, NATURAL_GIFT, 33), **moves(2, 33, 33), **PLAIN_FOES, **SOLID,
	                            (0, ITEM): u16(GIFT_BERRIES[k % 3])}) for k in range(6)},
	**{f"gift-foes{k}": Case((0xC7000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                         {**PLAYER, **moves(1, NATURAL_GIFT, 33), **moves(3, 33, 45), **SOLID,
	                          (1, ITEM): u16(GIFT_BERRIES[k % 3])}) for k in range(6)},
})
# Pressure (46; battle-doubles.md, Pressure): a move's PP cost by its target. The ability on Magnemite, on Ralts, or on
# player battler 2; player battler 0 with Tackle or Growl (both foes) first, beside Tackle; the foes with Tackle and
# Growl. Six turns at 300 HP.
PRESSURE = 46
PRESSURE_AT = {"magnemite": 1, "ralts": 3, "ally": 2}
CASES.update({f"pressure-{at}-{name}{k}": Case((0xC5000000 + 0x2F4051F * k + i * 0x100000 + j * 0x1000000) & 0xFFFFFFFF,
                                               6, {**moves(0, first, 33), **moves(2, 33, 33), **moves(1, 33, 45),
                                                   **moves(3, 33, 45), **SOLID, (b, ABILITY): bytes([PRESSURE])})
              for i, (at, b) in enumerate(PRESSURE_AT.items()) for j, (name, first) in enumerate((("tackle", 33),
                                                                                                    ("growl", 45)))
              for k in range(3)})
# Outrage (200, effect 27; battle-moves.md, Petal Dance): as the uproar cases, a random foe each turn and locked for 2
# to 3 turns, then confused. Every battler at 999 HP, eight turns.
OUTRAGE = 200
CASES.update({
	**{f"outrage-player{k}": Case((0xC3000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                              {**moves(0, OUTRAGE, 33), **moves(2, 33, 33), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"outrage-foes{k}": Case((0xC4000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                            {**PLAYER, **moves(1, OUTRAGE, 33), **moves(3, 33, 45), **BIG})
	   for k in range(6)},
})
# Roar (46) and Whirlwind (18), effect 28, in trainer 368's double, where neither side has a member to come
# in, so each fails: for the player battlers beside Tackle against Tackle and Growl or Leer; for Magnemite
# beside Growl (flag 0's -10 with no reserve), with Ralts on Tackle and Growl; and with the player's third
# member, a reserve, so flag 0 gives no -10 and a Roar that the foes choose forces a switch. Every battler at
# 999 HP, six turns; with the third member, the party entries of the two out take 999 as their maximum too.
ROAR, WHIRLWIND = 46, 18
CASES.update({
	**{f"roar-player{k}": Case((0xD9000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                           {**moves(0, ROAR, 33), **moves(2, 33, 33), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"roar-whirl{k}": Case((0xDA000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                          {**moves(0, WHIRLWIND, 33), **moves(2, WHIRLWIND, 33), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"roar-foes{k}": Case((0xDB000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                         {**PLAYER, **moves(1, ROAR, 45), **moves(3, 33, 45), **BIG})
	   for k in range(6)},
	**{f"roar-three{k}": Case((0xDC000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                          {**PLAYER, **moves(1, ROAR, 33), **moves(3, 33, 45), **BIG}, three=True,
	                          whole_hp=True)
	   for k in range(18)},
})
# Assist (274, effect 180: a move of the party's other members, one draw) in trainer 368's double, where each
# side's party is the two out. The game reads the partner's party entry, so the partner keeps its own moves:
# for player battler 0 beside the second Turtwig's own moves, against Tackle and Growl or Leer; for Magnemite
# beside Ralts's own (Growl, Confusion); for Ralts beside Magnemite's own (Metal Sound, Tackle, ThunderShock).
# Every battler at 999 HP, six turns.
ASSIST = 274
CASES.update({
	**{f"assist-player{k}": Case((0xE0000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**moves(0, ASSIST, 33), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"assist-magnemite{k}": Case((0xE1000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                                {**PLAYER, **moves(1, ASSIST, 33), **BIG})
	   for k in range(6)},
	**{f"assist-ralts{k}": Case((0xE2000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                           {**PLAYER, **moves(3, ASSIST, 45), **BIG})
	   for k in range(6)},
})
# Mirror Move (119, effect 9: the last move that hit the user, or in a double a drawn one used at it) for player
# battler 0 beside Tackle against Tackle and Growl or Leer; and for Magnemite beside Ralts's Tackle and Growl,
# against the player battlers on Tackle; for player battler 0 against foes at accuracy stage 0, who miss often;
# and against Magnemite's Mimic (102), which lacks the mirror flag. Every battler at 999 HP, eight turns.
MIRROR_MOVE = 119
CASES.update({
	**{f"mirror-player{k}": Case((0xE3000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                             {**moves(0, MIRROR_MOVE, 33), **moves(2, 33, 33), **PLAIN_FOES, **BIG})
	   for k in range(8)},
	**{f"mirror-foes{k}": Case((0xE4000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                           {**PLAYER, **moves(1, MIRROR_MOVE, 33), **moves(3, 33, 45), **BIG})
	   for k in range(8)},
	**{f"mirror-miss{k}": Case((0xE5000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                           {**moves(0, MIRROR_MOVE, 33), **moves(2, 33, 33), **PLAIN_FOES, **BIG,
	                            (1, 0x1E): bytes([0]), (3, 0x1E): bytes([0])})
	   for k in range(8)},
	**{f"mirror-mimic{k}": Case((0xE6000000 + 0x30516A1 * k) & 0xFFFFFFFF, 8,
	                            {**moves(0, MIRROR_MOVE, 33), **moves(2, 33, 33), **moves(1, MIMIC, 33),
	                             **moves(3, 33, 45), **BIG})
	   for k in range(8)},
})
# Chatter by a foe Chatot (441): Magnemite made Chatot, with Chatter beside Tackle, against the player
# battlers on Tackle, every battler at 999 HP, eight turns; its confusion chance comes from the default cry.
CHATOT, SPECIES = 441, 0x00
CASES.update({
	**{f"chatot-foes{k}": Case((0xD8000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                           {**PLAYER, **moves(1, CHATTER, 33), **moves(3, 33, 45), **BIG,
	                            (1, SPECIES): u16(CHATOT)})
	   for k in range(12)},
})
# What the player's battlers, strong, hold after a battle in which the foes, faster, knocked off Leftovers (234) or ate a Cheri Berry.
CASES.update({f"taken-won-{name}{k}": Case((0x8D800000 + 0x2F4051F * k + 0x10000 * move) & 0xFFFFFFFF, 2, {
	**PLAIN, **SOLID, **moves(1, move), **moves(3, move), **{(i, ITEM): u16(item) for i in (0, 2)},
	**{(i, 0x06): u16(200) for i in (1, 3)}, **{(i, 0x02): u16(300) for i in (0, 2)},
	(1, HP): u16(1), (3, HP): u16(1)})
	for name, move, item in (("knock", 282, 234), ("bite", 450, 149)) for k in range(4)})
# The prize with an Amulet Coin (223) or a Luck Incense (319) held by one of the player's battlers, and with none.
CASES.update({f"taken-won-coin-{name}{k}": Case((0x8DA00000 + 0x2F4051F * k + 0x10000 * i) & 0xFFFFFFFF, 2, {
	**PLAIN, **SOLID, **{(b, ITEM): u16(item) for b, item in held.items()}, **{(b, 0x02): u16(300) for b in (0, 2)},
	(1, HP): u16(1), (3, HP): u16(1)})
	for i, (name, held) in enumerate({"none": {0: 0}, "first": {0: 223}, "second": {2: 223}, "both": {0: 223, 2: 319}}.items()) for k in range(1)})
# The coin knocked off in the turn that wins, by a foe that is the faster.
CASES.update({f"taken-won-coin-lost{k}": Case((0x8DB00000 + 0x2F4051F * k) & 0xFFFFFFFF, 2, {
	**PLAIN, **SOLID, (0, ITEM): u16(223), **{(b, 0x02): u16(300) for b in (0, 2)}, **{(b, 0x06): u16(900) for b in (1, 3)},
	**{(b, 0x0C): u16(282) * 2 for b in (1, 3)}, (1, HP): u16(1), (3, HP): u16(1)}) for k in range(3)})
# The coin of one with Klutz; and one foe felled first, the other striking at the coin's holder or its partner until it falls.
CASES["taken-won-coin-klutz"] = CASES["taken-won-coin-first0"]._replace(seed=0x8DC00000, edits={**CASES["taken-won-coin-first0"].edits, (0, ABILITY): bytes([103])})
CASES.update({f"taken-won-coin-later{k}": Case((0x8DD00000 + 0x2F4051F * k) & 0xFFFFFFFF, 6, {
	**PLAIN, **SOLID, (0, ITEM): u16(223), **{(b, 0x02): u16(60) for b in (0, 2)}, (1, 0x06): u16(900), (1, 0x0C): u16(282) * 2, (1, HP): u16(12), (3, HP): u16(1)})
	for k in range(6)})
# The coin knocked off after one foe has fallen, before the other does; and a coin held in a multi battle by the player's, by the partner's, by both.
CASES.update({f"taken-won-coin-fell{k}": Case((0x8DE00000 + 0x2F4051F * k) & 0xFFFFFFFF, 8, {
	**PLAIN, **SOLID, (0, ITEM): u16(223), (1, 0x0C): u16(282) * 2, **{(b, 0x02): u16(40) for b in (0, 2)}, **{(b, 0x06): u16(200) for b in (0, 2)},
	(1, HP): u16(12), (3, HP): u16(1)}) for k in range(6)})
CASES.update({f"multi-won-coin-{name}{k}": Case((0x8DF00000 + 0x2F4051F * k + 0x10000 * i) & 0xFFFFFFFF, 4, {
	**PLAIN, **SOLID, **{(b, ITEM): u16(223) for b in who}, **{(b, 0x02): u16(300) for b in (0, 2)}, **{(b, 0x06): u16(200) for b in (0, 2)},
	(1, HP): u16(1), (3, HP): u16(1)}, multi=True) for i, (name, who) in enumerate((("none", ()), ("own", (0,)), ("partner", (2,)), ("both", (0, 2)))) for k in range(1)})
# Bug Bite (450) and Pluck (365), effect 224, and Knock Off (282, effect 188), with no item held anywhere:
# beside Tackle for the player battlers against Tackle and Growl or Leer, and for the foes, every battler at 999
# HP.
BUG_BITE, PLUCK, KNOCK_OFF = 450, 365, 282
CASES.update({
	**{f"bite-player{k}": Case((0xF3000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                           {**moves(0, BUG_BITE, 33), **moves(2, PLUCK, KNOCK_OFF), **PLAIN_FOES, **BIG})
	   for k in range(6)},
	**{f"bite-foes{k}": Case((0xF4000000 + 0x30516A1 * k) & 0xFFFFFFFF, 6,
	                         {**PLAYER, **moves(1, BUG_BITE, KNOCK_OFF), **moves(3, KNOCK_OFF, PLUCK), **BIG})
	   for k in range(6)},
})
# Gyro Ball (360, effect 219: power 25 x the target's speed / the user's + 1, at most 150, from the speeds the last
# turn-order compare stored). For both player battlers against Tackle and Growl or Leer, at their own speed and at speed
# 20 (the turn's first compare stores it before any move); and for Magnemite beside Ralts with Gyro Ball and Tackle.
GYRO_BALL, SPEED = 360, 0x06
CASES.update({
	**{f"gyro-player{k}": Case((0x7A000000 + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                           {**moves(0, GYRO_BALL, 33), **moves(2, GYRO_BALL, 33), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"gyro-slow{k}": Case((0x7B000000 + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                         {**moves(0, GYRO_BALL, 33), **moves(2, GYRO_BALL, 33), **PLAIN_FOES, **SOLID,
	                          (0, SPEED): u16(20), (2, SPEED): u16(20)}) for k in range(6)},
	**{f"gyro-foes{k}": Case((0x7C000000 + 0x30516A1 * k) & 0xFFFFFFFF, 5,
	                         {**PLAYER, **moves(1, GYRO_BALL, 33), **moves(3, GYRO_BALL, 33), **SOLID})
	   for k in range(6)},
})
# Captivate (445, effect 265: special attack two stages down at each foe of the other gender). The player battlers are
# male Turtwigs and Ralts male: made female by its gender nibble and its personality's low byte (below Ralts' ratio,
# 127), so the two agree. For both player battlers against Magnemite (genderless: it fails) and Ralts made female, and
# left male (it fails at both); and for the foes, Magnemite and the female Ralts with Captivate and Tackle.
CAPTIVATE = 445
FEMALE_RALTS = {(3, GENDER): bytes([1]), (3, PERSONALITY): bytes([0x10])}
CASES.update({
	**{f"captivate-player{k}": Case((0x7D100000 + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                                {**moves(0, CAPTIVATE, 33), **moves(2, CAPTIVATE, 33), **PLAIN_FOES, **SOLID,
	                                 **FEMALE_RALTS}) for k in range(6)},
	**{f"captivate-male{k}": Case((0x7E000000 + 0x2F4051F * k) & 0xFFFFFFFF, 4,
	                              {**moves(0, CAPTIVATE, 33), **moves(2, CAPTIVATE, 33), **PLAIN_FOES, **SOLID})
	   for k in range(6)},
	**{f"captivate-foes{k}": Case((0x7F000000 + 0x30516A1 * k) & 0xFFFFFFFF, 5,
	                              {**PLAYER, **moves(1, CAPTIVATE, 33), **moves(3, CAPTIVATE, 33), **SOLID,
	                               **FEMALE_RALTS}) for k in range(6)},
})

# A multi battle (command 672): the player's Turtwig and the partner's beside it against two trainers' Pokémon, with
# Tackle and Growl or Leer each side, 300 HP. The partner's battler (2) chooses by its own AI.
CASES.update({
	**{f"multi-plain{k}": Case((0x5D000000 + 0x2F4051F * k) & 0xFFFFFFFF, 5,
	                           {**moves(0, 33, 33), **moves(2, 33, 45), **PLAIN_FOES, **SOLID}, multi=True)
	   for k in range(6)},
})

# Multi battles' ends: the foes fall (a win), the partner falls, battler 0 falls and the second member comes in, and
# both player-side battlers fall with no member left (a loss).
MULTI_BASE = {**moves(0, 33, 33), **moves(2, 33, 45), **PLAIN_FOES, **SOLID}
FRAIL_FOES = {(1, HP): u16(14), (3, HP): u16(14), (1, DEFENCE): u16(5), (3, DEFENCE): u16(5)}
HARD_FOES = {(1, ATTACK): u16(60), (3, ATTACK): u16(60), **moves(1, 33, 33), **moves(3, 33, 33)}
CASES.update({
	# Battler 0 keeps its own HP: a level-up rebuilds it from the party entry.
	**{f"multi-win{k}": Case((0x6E000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                         {k: v for k, v in {**MULTI_BASE, **FRAIL_FOES}.items() if k[0] != 0 or k[1] not in (HP, MAX_HP)},
	                         multi=True) for k in range(3)},
	**{f"multi-partner{k}": Case((0x6F000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**MULTI_BASE, **HARD_FOES, (2, HP): u16(9)}, multi=True) for k in range(3)},
	**{f"multi-replace{k}": Case((0x70000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**MULTI_BASE, **HARD_FOES, (0, HP): u16(9)}, multi=True) for k in range(3)},
	**{f"multi-lose{k}": Case((0x71000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8,
	                          {**MULTI_BASE, **HARD_FOES, (0, HP): u16(9), (2, HP): u16(9)}, multi=True,
	                          reserve_down=True) for k in range(3)},
})
# Jubilife's battle as the game sets it: every battler's own moves, at 300 HP so each move comes up, and as it is.
CASES.update({
	**{f"multi-real{k}": Case((0x72000000 + 0x2F4051F * k) & 0xFFFFFFFF, 8, dict(SOLID), multi=True) for k in range(6)},
	**{f"multi-jubilife{k}": Case((0x73000000 + 0x2F4051F * k) & 0xFFFFFFFF, 12, {}, multi=True) for k in range(4)},
})
# Foe replacements (battle-doubles.md, Multi battles): Eterna Forest's pair beside the companion, foe 1 (trainer
# 201, three Pokémon) at 1 HP so it falls on turn 1 and the next comes in; with the partner at 1 HP too, against
# foes that hit hard, so two fall in one turn; foe 1 at level 2, so the player gains no level. Tackle alone each
# side: the AI's ability guess plays plain damage.
FOREST_BASE = {**moves(0, 33, 33), **moves(2, 33), **moves(1, 33), **moves(3, 33), **SOLID}
CASES.update({
	**{f"forest-faint{k}": Case((0x74000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                            {**FOREST_BASE, (1, HP): u16(1), (1, LEVEL): bytes([2])}, multi=True,
	                            forest=True) for k in range(6)},
	**{f"forest-two{k}": Case((0x75000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                          {**FOREST_BASE, (1, ATTACK): u16(60), (3, ATTACK): u16(60), (1, HP): u16(1),
	                           (1, LEVEL): bytes([2]), (2, HP): u16(1)}, multi=True, forest=True)
	   for k in range(4)},
	# The foes and Cheryl with their own moves (Pachirisu's Bide, Quick Attack, Charm and Spark; Chansey's
	# Soft-Boiled, Refresh and Egg Bomb): the AI's ability guess for each (battle.md, The AI's ability guess).
	**{f"forest-own{k}": Case((0x76000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                          {**moves(0, 33, 33), **SOLID}, multi=True, forest=True) for k in range(8)},
})
# Two single trainers with no partner (battle-doubles.md, Two single trainers): 201 with three Pokémon, 204 with one.
# Plain turns; a foe of 1 HP on either side; a player battler of 1 HP, alone or beside foe 1; and a player that wins.
TWO_BASE = {**moves(0, 33, 33), **moves(2, 33, 33), **moves(1, 33), **moves(3, 33), **SOLID}
LAST = {(1, HP): u16(1), (1, LEVEL): bytes([2])}
STRONG = {(b, ATTACK): u16(300) for b in (0, 2)}
WEAK = {(b, HP): u16(20) for b in (1, 3)}
for i, (name, turns, edits) in enumerate((
		("plain", 5, {}), ("first", 6, LAST), ("second", 6, {(3, HP): u16(1), (3, LEVEL): bytes([2])}),
		("mine", 5, {(2, HP): u16(1), (1, ATTACK): u16(60), (3, ATTACK): u16(60)}),
		("both", 5, {**LAST, (0, HP): u16(1), (3, ATTACK): u16(60)}), ("win", 20, {**STRONG, **WEAK}))):
	CASES.update({f"pair-{name}{k}": Case((0xC3000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, turns,
	                                      {**TWO_BASE, **edits}, three=True, pair=True, whole_hp=name == "win")
	              for k in range(4)})
# Foe 1 falls beside a standing foe 3, twice over: its trainer sends its next; then trainer 204's only one falls, and
# its place stays empty beside 201's.
CASES.update({f"pair-next{k}": Case((0xC4000000 + 0x2F4051F * k) & 0xFFFFFFFF, 7, {**TWO_BASE, **LAST, **STRONG},
                                    three=True, pair=True, aim_first=True, whole_hp=True) for k in range(4)})
# A side out at the turn's end (battle-doubles.md, A side out at the turn's end): Growl alone each side, and poison takes
# the last HP of the foes, of the player's side or of all four. In the tick cases the players are poisoned and stand; in
# the mixed ones foe 3 falls to a Tackle before foe 1 falls to poison. In a multi battle the player's own battler falls
# with no member left, the partner standing, falling too, or both foes with it (first: it is the fastest).
GROWL, POISONED = 45, 8
CALM = {f: v for i in range(4) for f, v in moves(i, GROWL, GROWL).items()} | SOLID


def fallen(*who: int) -> dict:
	"""Poison takes the last HP of these battlers at the turn's end."""
	return {(i, f): v for i in who for f, v in ((HP, u16(10)), (STATUS, POISONED.to_bytes(4, "little")))}


# The foes at level 1, so no level gained rebuilds a player battler's HP.
LOW = {(i, LEVEL): bytes([1]) for i in (1, 3)}
SICK = {(i, STATUS): POISONED.to_bytes(4, "little") for i in (0, 2)} | LOW
MIXED = {**moves(0, 33, 33), (3, HP): u16(1), **fallen(1), **LOW}
for i, (name, edits, fields) in enumerate((
		("foes", fallen(1, 3), {}), ("mine", fallen(0, 2), {}), ("all", {**fallen(0, 1, 2, 3), **LOW}, {}),
		("tick", {**fallen(1, 3), **SICK}, {}), ("mixed", MIXED, {}),
		("multi-foes", fallen(1, 3), {"multi": True}), ("multi-tick", {**fallen(1, 3), **SICK}, {"multi": True}),
		("multi-own", fallen(0), {"multi": True, "reserve_down": True}),
		("multi-mine", fallen(0, 2), {"multi": True, "reserve_down": True}),
		("multi-all", {**fallen(0, 1, 2, 3), **LOW}, {"multi": True, "reserve_down": True}),
		("multi-foes-own", {**fallen(0, 1, 3), **LOW}, {"multi": True, "reserve_down": True}),
		("pair-mine", fallen(0, 2), {"pair": True, "three": True, "reserve_down": True}),
		("multi-first", {**fallen(0, 1, 2, 3), **LOW, (0, SPEED): u16(40)}, {"multi": True, "reserve_down": True}))):
	CASES.update({f"out-{name}{k}": Case((0xCB000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 2, {**CALM, **edits},
	                                     whole_hp=True, idle=9000, **fields) for k in range(4)})
# The player's switch by choice (battle-doubles.md, A switch by choice): battler 0 or 2 gives its place to the third member
# in the first turn, the foes with Tackle first, or with Quick Attack, whose priority is 1.
QUICK = {**moves(1, 98, 98), **moves(3, 98, 98)}
# `both`: battler 0 for the third and battler 2 for the fourth, each the faster in turn; `both-tie` at one speed.
FAST_FIRST, FAST_SECOND = {(0, SPEED): u16(60), (2, SPEED): u16(50)}, {(0, SPEED): u16(50), (2, SPEED): u16(60)}
for i, (name, swaps, edits) in enumerate((
		("first", (0,), PLAIN), ("second", (2,), PLAIN), ("quick-first", (0,), {**PLAYER, **QUICK}),
		("quick-second", (2,), {**PLAYER, **QUICK}), ("both", (0, 2), {**PLAIN, **FAST_FIRST}),
		("both-later", (0, 2), {**PLAIN, **FAST_SECOND}), ("both-tie", (0, 2), {**PLAIN, (0, SPEED): u16(50), (2, SPEED): u16(50)}))):
	CASES.update({f"pair-swap-{name}{k}": Case((0xCD000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 3, {**edits, **LONG},
	                                           pair=True, three=True, swaps=swaps) for k in range(4)})
# The third member has Intimidate, and a foe an ability that keeps its attack, or neither (battle.md, Intimidate).
CASES.update({f"pair-swap-scare-{ability}-{foe}": Case(0xCE000000 + 0x2F4051F * foe + 0x10001 * ability, 3,
                                                       {**PLAIN, **LONG, **({(foe, ABILITY): bytes([ability])} if ability else {})},
                                                       pair=True, three=True, swaps=(0,), third=22)
              for ability, foe in ((0, 1), (52, 1), (52, 3), (29, 1), (73, 3))})
# The same as a foe has Pursuit, or onto what the foes laid in the turn before: Stealth Rock, one layer of Toxic Spikes, two.
# `down`: the one that leaves has 1 HP.
PURSUIT, STEALTH_ROCK = 228, 446
for i, (name, swaps, edits, turn) in enumerate((
		("pursuit1", (0,), {**PLAIN, **moves(1, PURSUIT, PURSUIT)}, 0), ("pursuit3", (0,), {**PLAIN, **moves(3, PURSUIT, PURSUIT)}, 0),
		("pursuit-second", (2,), {**PLAIN, **moves(1, PURSUIT, PURSUIT)}, 0),
		("pursuit-two", (0,), {**PLAIN, **moves(1, PURSUIT, PURSUIT), **moves(3, PURSUIT, PURSUIT)}, 0),
		("pursuit-both", (0, 2), {**PLAIN, **FAST_FIRST, **moves(1, PURSUIT, PURSUIT)}, 0),
		("pursuit-down", (0,), {**PLAIN, **moves(1, PURSUIT, PURSUIT), (0, HP): u16(1)}, 0),
		("rocks", (0,), {**PLAIN, **moves(1, STEALTH_ROCK, STEALTH_ROCK)}, 1),
		("rocks-second", (2,), {**PLAIN, **moves(3, STEALTH_ROCK, STEALTH_ROCK)}, 1),
		("layer", (0,), {**PLAIN, **moves(1, TOXIC_SPIKES, TOXIC_SPIKES)}, 1),
		("layers", (0,), {**PLAIN, **moves(1, TOXIC_SPIKES, TOXIC_SPIKES), **moves(3, TOXIC_SPIKES, TOXIC_SPIKES)}, 1))):
	CASES.update({f"pair-swap-{name}{k}": Case((0xC5000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 3 + turn,
	                                           {**LONG, **edits}, pair=True, three=True, swaps=swaps, swap_turn=turn)
	              for k in range(4)})
# Pursuit at it by foe 1 asleep, paralysed or confused, or at Pressure; and by foe 3 asleep beside foe 1 awake.
for i, (name, edits) in enumerate((
		("asleep", {(1, STATUS): (3).to_bytes(4, "little")}), ("lame", {(1, STATUS): (0x40).to_bytes(4, "little")}),
		("dazed", {(1, CONDITION): (4).to_bytes(4, "little")}), ("pressure", {(0, ABILITY): bytes([46])}),
		("one-asleep", {**moves(3, PURSUIT, PURSUIT), (3, STATUS): (3).to_bytes(4, "little")}))):
	CASES.update({f"pair-swap-chase-{name}{k}": Case((0xC7000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 3,
	                                            {**LONG, **PLAIN, **moves(1, PURSUIT, PURSUIT), **edits}, pair=True, three=True, swaps=(0,)) for k in range(4)})
# The same by one frozen, burned or poisoned, and, in the second turn, at a battler behind the Substitute (164) of the first.
for i, (name, edits, turn) in enumerate((
		("frozen", {(1, STATUS): (0x20).to_bytes(4, "little")}, 0), ("burned", {(1, STATUS): (0x10).to_bytes(4, "little")}, 0),
		("poisoned", {(1, STATUS): POISONED.to_bytes(4, "little")}, 0), ("wall", moves(0, 164, 164), 1))):
	CASES.update({f"pair-swap-chaser-{name}{k}": Case((0xC7800000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 3 + turn,
	                                             {**LONG, **PLAIN, **moves(1, PURSUIT, PURSUIT), **edits}, pair=True, three=True, swaps=(0,), swap_turn=turn)
	              for k in range(4)})
# A switch the game refuses: a foe's Shadow Tag (23), Arena Trap (71) or Magnet Pull (42), for the pictures alone.
CASES.update({f"pair-trap-{ability}-{foe}": Case(0xC6000000 + ability, 1, {**PLAIN, **LONG, (foe, ABILITY): bytes([ability])},
                                                 pair=True, three=True, swaps=(0,)) for ability in (23, 71, 42) for foe in (1, 3)})
# A Potion in the first turn (battle-doubles.md, Items from the bag): battler 0's, battler 2's, both; for its user, for the
# other, for the member on the bench. Foes with Tackle, or Quick Attack; the player's side slower than the foes or faster.
HURT = {(b, HP): u16(100) for b in (0, 2)}
for i, (name, items, edits) in enumerate((
		("first", ((0, 0),), PLAIN), ("second", ((2, 1),), PLAIN), ("both", ((0, 0), (2, 1)), {**PLAIN, **FAST_FIRST}),
		("both-later", ((0, 0), (2, 1)), {**PLAIN, **FAST_SECOND}), ("other", ((0, 1),), PLAIN),
		("quick", ((0, 0),), {**PLAYER, **QUICK}))):
	CASES.update({f"pair-item-{name}{k}": Case((0xCF000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 3, {**edits, **LONG, **HURT},
	                                           pair=True, three=True, whole_hp=True, items=items) for k in range(3)})
# The same with hail, which battler 0's Hail starts, in place of poison: it takes a sixteenth of all four.
HAILS, LITTLE = moves(0, HAIL, HAIL), u16(10)
for i, (name, who, fields) in enumerate((
		("foes", (1, 3), {}), ("mine", (0, 2), {}), ("all", (0, 1, 2, 3), {}),
		("multi-foes", (1, 3), {"multi": True}), ("multi-own", (0,), {"multi": True, "reserve_down": True}),
		("multi-all", (0, 1, 2, 3), {"multi": True, "reserve_down": True}))):
	CASES.update({f"hailed-{name}{k}": Case((0xCC000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 2,
	                                        {**CALM, **HAILS, **LOW, **{(b, HP): LITTLE for b in who}}, whole_hp=True,
	                                        idle=9000, **fields) for k in range(4)})
# Beat Up (251, effect 154; battle-doubles.md, Beat Up) in a multi battle: Eterna Forest's foe 1 (trainer 201, three
# Pokémon) beside Tackle, so its own party strikes; and foe 3 (trainer 204, one) beside Tackle, so it strikes alone.
BEAT_UP = 251
CASES.update({
	**{f"forest-beatup{k}": Case((0x77800000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**FOREST_BASE, **moves(1, BEAT_UP, 33)}, multi=True, forest=True) for k in range(6)},
	**{f"forest-beatup3-{k}": Case((0x77900000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                             {**FOREST_BASE, **moves(3, BEAT_UP, 33)}, multi=True, forest=True) for k in range(4)},
})
# Beat Up in the double battle of one trainer, whose two strike together, in a pair's order by place, and by the player's two; the partner down or with a
# status; and in a multi battle by the player, by the partner, and by the foe sent in after the lead.
CASES.update({f"beatup-{name}{k}": Case((0x77A00000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 4, {**PLAIN, **SOLID, **edits}) for i, (name, edits) in enumerate((
	("own", moves(0, BEAT_UP)), ("own2", moves(2, BEAT_UP)), ("foe", moves(1, BEAT_UP)), ("foe3", moves(3, BEAT_UP)),
	("burnt", {**moves(0, BEAT_UP), (2, STATUS): u16(0x10) + u16(0)}), ("down", {**moves(0, BEAT_UP), (2, HP): u16(1)}))) for k in range(3)})
CASES.update({f"forest-beatup-{name}{k}": Case((0x77B00000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 5, {**FOREST_BASE, **edits}, multi=True, forest=True)
	for i, (name, edits) in enumerate((("own", moves(0, BEAT_UP)), ("partner", moves(2, BEAT_UP)))) for k in range(3)})
# A faint from Bide's release in a double battle: of a foe by the player's, whose HP is its own as a level gained counts it again, and
# of a player's by a foe's.
for i, (name, aim, edits) in enumerate((
		("own", False, {**moves(0, BIDE), **moves(2, 45), **moves(1, 33), **moves(3, 33), (1, HP): u16(3), (3, HP): u16(3)}),
		("foe", True, {**SOLID, **moves(1, BIDE), **moves(3, 45), (0, HP): u16(5), (2, HP): u16(5)}))):
	CASES.update({f"bide-fells-{name}{k}": Case((0x77C00000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 3, {**PLAIN, **edits}, aim_first=aim)
	              for k in range(6)})
# Baton Pass (226) in a double battle (battle-moves.md, Baton Pass): Eterna Forest's foe 1 (trainer 201, three
# Pokemon) with Baton Pass alone, plain and with its Attack at +2 (stage byte 0x19), against the player's Tackle.
CASES.update({f"forest-baton{k}": Case((0xB3000000 + 0x2F4051F * k) & 0xFFFFFFFF, 4,
                                       {**FOREST_BASE, **moves(1, 226), **({(1, 0x19): bytes([8])} if k % 2 else {})},
                                       multi=True, forest=True) for k in range(6)})
# U-turn (369) in a double battle (battle-moves.md, U-turn): Eterna Forest's foe 1 (trainer 201, three Pokemon) with
# U-turn alone, or beside Tackle, against the player's Tackle.
CASES.update({f"forest-uturn{k}": Case((0xC2000000 + 0x2F4051F * k) & 0xFFFFFFFF, 4,
                                       {**FOREST_BASE, **(moves(1, 369) if k % 2 else moves(1, 369, 33))},
                                       multi=True, forest=True) for k in range(8)})
# The partner's replacement (battle-doubles.md, Multi battles: the partner's replacement): beside Barry (607), the
# partner at 1 HP so it falls on turn 1 and his next comes in, Tackle alone each side; and with the foes hitting hard,
# so the partner and a foe may fall together; and every battler's own moves.
# Battler 0 keeps its own HP: a level-up rebuilds it from the party entry.
BARRY_BASE = {**moves(0, 33, 33), **moves(2, 33), **moves(1, 33), **moves(3, 33),
              **{k: v for k, v in SOLID.items() if k[0] != 0}}
CASES.update({
	**{f"barry-faint{k}": Case((0x77000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                           {**BARRY_BASE, (2, HP): u16(1)}, multi=True, barry=True) for k in range(6)},
	**{f"barry-two{k}": Case((0x78000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                         {**BARRY_BASE, (1, ATTACK): u16(60), (3, ATTACK): u16(60), (1, HP): u16(1),
	                          (2, HP): u16(1)}, multi=True, barry=True) for k in range(4)},
	**{f"barry-own{k}": Case((0x79000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
	                         {**moves(0, 33, 33), **{k: v for k, v in SOLID.items() if k[0] != 0}, (2, HP): u16(1)},
	                         multi=True, barry=True) for k in range(4)},
})
# The story's multi battles with every battler's own moves (battle-doubles.md, Multi battles in the story): Veilstone's
# pair and Spear Pillar's. The player's lead has the stats to stand, at level 100 so that they last, with an Attack
# that leaves the foes some turns; `weak` has each trainer's lead at 1 HP.
VEILSTONE, SPEAR_PILLAR = (624, 848, 849), (619, 528, 407)
STURDY = {**moves(0, 33, 33), (0, HP): u16(700), (0, MAX_HP): u16(700),
          **{(0, 0x02 + 2 * k): u16(120) for k in range(5)}, (0, ATTACK): u16(12)}
for i, (name, fight) in enumerate((("veilstone", VEILSTONE), ("spear", SPEAR_PILLAR))):
	CASES.update({f"{name}{k}": Case((0xC5000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 8, STURDY, multi=True,
	                                 fight=fight, whole_hp=True, full_level=True) for k in range(6)})
	CASES.update({f"{name}-weak{k}": Case((0xC6000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 6,
	                                      {**STURDY, **{(b, HP): u16(1) for b in (1, 2, 3)}}, multi=True, fight=fight,
	                                      whole_hp=True, full_level=True)
	              for k in range(4)})
# Ground moves in a double battle beside Levitate, and at what floats under Gravity (battle-doubles.md, Ground moves):
# Earthquake (89), Magnitude (222) and Bone Club (125) by the player's first or by foe 1.
EARTHQUAKE, MAGNITUDE, BONE_CLUB, GRAVITY, SURF = 89, 222, 125, 356, 57
LEVITATE, FLYING = 26, 2
STOUT = {(i, f): u16(300) for i in range(4) for f in (HP, MAX_HP)}
TOUGH = {**PLAYER, **moves(1, 33), **moves(3, 33), **STOUT,
         **{(b, 0x02 + 2 * k): u16(60) for b in range(4) for k in range(5)}}
GROUND = {
	"eq-foe": {**moves(0, EARTHQUAKE, 33), (3, ABILITY): bytes([LEVITATE])},
	"eq-ally": {**moves(0, EARTHQUAKE, 33), (2, ABILITY): bytes([LEVITATE])},
	"eq-first": {**moves(1, EARTHQUAKE), (3, ABILITY): bytes([LEVITATE])},
	"eq-both": {**moves(1, EARTHQUAKE), (0, ABILITY): bytes([LEVITATE]), (2, ABILITY): bytes([LEVITATE])},
	"mag": {**moves(0, MAGNITUDE, 33), (1, ABILITY): bytes([LEVITATE])},
	"bone": {**moves(0, BONE_CLUB, 33), (3, ABILITY): bytes([LEVITATE])},
	"bone-foe": {**moves(1, BONE_CLUB, 33), (0, ABILITY): bytes([LEVITATE])},
	"down-eq": {**moves(0, EARTHQUAKE, 33), **moves(2, GRAVITY, 33), (2, 0x06): u16(90), (3, TYPES): bytes([FLYING, 0]),
	            (1, ABILITY): bytes([LEVITATE])},
	"down-bone": {**moves(0, BONE_CLUB, 33), **moves(2, GRAVITY, 33), (2, 0x06): u16(90),
	              (3, TYPES): bytes([FLYING, FLYING])},
	"down-foe": {**moves(1, EARTHQUAKE), **moves(2, GRAVITY, 33), (2, 0x06): u16(90), (0, TYPES): bytes([0, FLYING]),
	             (3, ABILITY): bytes([LEVITATE])},
	"surf": {**moves(0, SURF, 33)},
	"surf-foe": {**moves(1, SURF), **moves(3, SURF, 33)},
}
for i, (name, edits) in enumerate(GROUND.items()):
	CASES.update({f"ground-{name}-{k}": Case((0xC7000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 5,
	                                         {**TOUGH, **edits}) for k in range(3)})
# The foes' Surf beside Tackle, with a partner that Water Absorb or Dry Skin keeps, one of a type weak to it and one that
# only takes it (battle-doubles.md, Surf): foe 1 chooses beside foe 3.
SURF_FOES = {**TOUGH, **moves(1, 33, SURF), **moves(3, 33), (3, ABILITY): bytes([RUN_AWAY])}
SURF_BESIDE = {"absorb": {(3, ABILITY): bytes([11])}, "dry": {(3, ABILITY): bytes([87])}, "fire": {(3, TYPES): bytes([10, 10])},
               "ground": {(3, TYPES): bytes([4, 4])}, "plain": {(3, TYPES): bytes([0, 0])}}
for i, (name, edits) in enumerate(SURF_BESIDE.items()):
	CASES.update({f"surf-{name}-{k}": Case((0xC7800000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 5,
	                                       {**SURF_FOES, **edits}) for k in range(3)})
# A multi battle's switch-out test against the last move at the battler (battle-doubles.md, The switch-out check):
# Barry's lead struck by Mud-Slap (189), which some of his others resist, from Dark foes that act after it or before
# it, and by the player's Earthquake.
MUD_SLAP, DARK = 189, 17
STRUCK = {**moves(0, 33, 33), **moves(1, MUD_SLAP), **moves(2, 33), **moves(3, MUD_SLAP), **STOUT,
          (1, TYPES): bytes([DARK, DARK]), (3, TYPES): bytes([DARK, DARK]), (0, HP): u16(23), (0, MAX_HP): u16(23),
          (0, 0x06): u16(300)}
for i, (name, edits) in enumerate((
		("after", {(1, 0x06): u16(1), (3, 0x06): u16(1)}), ("before", {(1, 0x06): u16(400), (3, 0x06): u16(400)}),
		("ally", {**moves(0, EARTHQUAKE, 33), **moves(1, 33), **moves(3, 33), (0, 0x06): u16(1), (0, HP): u16(300),
		          (0, MAX_HP): u16(300)}))):
	CASES.update({f"barry-out-{name}{k}": Case((0xC8000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 6,
	                                           {**STRUCK, **edits}, multi=True, barry=True) for k in range(8)})
# The bag items of two single trainers (battle-doubles.md, Two single trainers): a Potion (17) for a foe that lacks
# more HP than it heals, alone, for both in one turn, and beside a foe that falls; an X Attack (57) on the first turn;
# a second slot, which opens as its own trainer's party shrinks; and speeds that tie, for the draws of the order.
POTION, FULL_RESTORE, X_ATTACK, SPEED = 17, 23, 57, 0x06
HURT = {b: {(b, HP): u16(100)} for b in (1, 3)}
for i, (name, bags, edits) in enumerate((
		("one", ((POTION,), ()), HURT[1]), ("two", ((), (POTION,)), HURT[3]),
		("both", ((POTION,), (POTION,)), {**HURT[1], **HURT[3]}),
		("x", ((X_ATTACK,), (X_ATTACK,)), {}), ("own", ((), (POTION,)), HURT[1]),
		("restore", ((FULL_RESTORE,), (FULL_RESTORE,)), {(1, HP): u16(20), (3, HP): u16(20)}),
		("slots", ((0, POTION), (0, POTION)), {**HURT[1], **HURT[3]}),
		("tie", ((POTION,), (POTION,)), {**HURT[1], **HURT[3], **{(b, SPEED): u16(20) for b in range(4)}}),
		("tie-one", ((POTION,), ()), {**HURT[1], **{(b, SPEED): u16(20) for b in range(4)}}))):
	CASES.update({f"pair-items-{name}{k}": Case((0xC9000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 5,
	                                            {**TWO_BASE, **edits}, three=True, pair=True, bags=bags)
	              for k in range(4)})
# The same with the player's battler 2 falling and nobody to replace it: one battler left to pick from.
CASES.update({f"pair-items-down{k}": Case((0xCA000000 + 0x2F4051F * k) & 0xFFFFFFFF, 6,
                                          {**TWO_BASE, (1, HP): u16(40), (3, HP): u16(40), (2, HP): u16(1),
                                           (2, SPEED): u16(1)}, pair=True, reserve_down=True,
                                          bags=((FULL_RESTORE, POTION), (FULL_RESTORE, POTION))) for k in range(4)})
# Roost (355) and Miracle Eye (357) in a double battle (battle-moves.md, Roost; battle-moves-2.md, Miracle Eye): each by
# the player's first and by foe 1, Roost by a Flying battler that an Earthquake then strikes, or by one at full HP; the
# eye at a foe with its evasion at +3, which the others then attack.
ROOST, MIRACLE_EYE, EVASION = 355, 357, 0x18 + 7
WINGS = bytes([FLYING, FLYING])
for i, (name, edits) in enumerate((
		("mine", {**moves(0, ROOST, ROOST), **moves(1, EARTHQUAKE), (0, TYPES): WINGS, (0, HP): u16(100),
		          (0, SPEED): u16(400)}),
		("foe", {**moves(1, ROOST), **moves(0, EARTHQUAKE, 33), (1, TYPES): WINGS, (1, HP): u16(100),
		         (1, SPEED): u16(400)}),
		("foe-beside", {**moves(1, ROOST, 33), (1, TYPES): bytes([0, FLYING]), (1, HP): u16(100)}),
		("full", {**moves(1, ROOST), (1, TYPES): WINGS, (1, SPEED): u16(400), **moves(0, 45, 45), **moves(2, 45, 45)}))):
	CASES.update({f"wings-{name}{k}": Case((0xCB000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 5,
	                                       {**TOUGH, **edits}, whole_hp=True) for k in range(4)})
for i, (name, edits) in enumerate((
		("mine", {**moves(0, MIRACLE_EYE, MIRACLE_EYE), (1, EVASION): bytes([9]), (3, EVASION): bytes([9]),
		          (0, SPEED): u16(400)}),
		("foe", {**moves(1, MIRACLE_EYE), (0, EVASION): bytes([9]), (2, EVASION): bytes([9]), (1, SPEED): u16(400)}),
		("foe-beside", {**moves(1, MIRACLE_EYE, 33), **moves(3, 33, MIRACLE_EYE)}))):
	CASES.update({f"sight-{name}{k}": Case((0xCC000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 5,
	                                       {**TOUGH, **edits}, whole_hp=True) for k in range(4)})
# The AI's memory of a shown ability (battle.md, The AI's memory of an ability), a byte a battler: both player's battlers
# are Geodude, a species with two abilities. The foes' Tackle meets Rough Skin at one, at the other or at both.
SHOWN_AT = {"first": (24, 65), "second": (65, 24), "both": (24, 24), "none": (65, 65)}
CASES.update({f"seen-{name}-{k}": Case(
	(0x6D000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 5,
	{**{f: v for b in (0, 2) for f, v in {**moves(b, 150), (b, 0): u16(74), (b, TYPES): bytes([0, 0]),
	                                      (b, ABILITY): bytes([held[b // 2]])}.items()},
	 **moves(1, 33), **moves(3, 33), **{(b, f): u16(700) for b in range(4) for f in (HP, MAX_HP)}}, whole_hp=True)
	for i, (name, held) in enumerate(SHOWN_AT.items()) for k in range(3)})
# Trace in a double battle (battle.md, Trace): battler 0's, or both player's battlers', or a foe's; the foes' abilities
# differ, so the one copied tells the pick. `one`: only the second foe's can be copied; `down`: the first foe falls first.
TRACE_AT = {"pick": {0: 36, 1: 9, 3: 24}, "both": {0: 36, 2: 36, 1: 9, 3: 24}, "foe": {3: 36, 0: 9, 2: 24},
            "one": {0: 36, 1: 121, 3: 9}, "fear": {0: 36, 1: 22, 3: 22}, "rain": {0: 36, 1: 2, 3: 2},
            "press": {0: 36, 1: 46, 3: 104}}
CASES.update({f"trace-{name}-{k}": Case(
	(0x6E000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 3,
	{**TOUGH, **{(b, ABILITY): bytes([held]) for b, held in at.items()}}, whole_hp=True)
	for i, (name, at) in enumerate(TRACE_AT.items()) for k in range(6 if name in ("pick", "both", "foe") else 2)})
FEARED = ((1, 22), (3, 22))
CASES.update({f"trace-led-fear-{k}": Case(
	(0x6F000000 + 0x2F4051F * k) & 0xFFFFFFFF, 3,
	{**TOUGH, (0, ABILITY): bytes([36]), **{(b, ABILITY): bytes([held]) for b, held in FEARED}}, whole_hp=True, led=FEARED)
	for k in range(2)})
# Two wild Pokémon beside the companion (battle-doubles.md): their choices, with one, two and four moves; one of them
# or the companion down; the end by each side. The partner keeps its moves.
TWO_WILD = {**moves(0, 33, 33), **LONG}
WILD_CASES = {
	"plain": (6, 4, TWO_WILD),
	"four": (6, 4, {**TWO_WILD, **moves(1, 33, 45, 43, 98), **moves(3, 98, 28, 110, 33)}),
	"one": (5, 2, {**TWO_WILD, **moves(1, 33), **moves(3, 45)}),
	"foe1": (4, 2, {**TWO_WILD, (1, HP): u16(1)}),
	"foe3": (4, 2, {**TWO_WILD, (3, HP): u16(1)}),
	"alone": (4, 2, {**TWO_WILD, (2, HP): u16(1)}),
	"win": (6, 2, {**moves(0, 33, 33)}),
	"loss": (4, 2, {**TWO_WILD, (0, HP): u16(1)}),
}
CASES.update({f"wild-{name}{k}": Case((0x71000000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, turns, edits, multi=True,
                                      reserve_down=True, whole_hp=True, idle=1200, wild=True)
	for i, (name, (turns, count, edits)) in enumerate(WILD_CASES.items()) for k in range(count)})
# A ball at the one left: battler 1 with 3 down, 3 with 1 down, by a Poké Ball and by a Master Ball.
# `hard`: the one left as a species of a low catch rate, which shakes off a Poké Ball.
SPECIES, HARD = 0x00, u16(387)
BALL_FOES = {"at1": {(3, HP): u16(1)}, "at3": {(1, HP): u16(1)},
             "hard1": {(3, HP): u16(1), (1, SPECIES): HARD}, "hard3": {(1, HP): u16(1), (3, SPECIES): HARD}}
CASES.update({f"wild-ball-{name}-{ball}-{k}": Case(
	(0x72000000 + 0x2F4051F * k + 0x51F2B3 * i + 0x10101 * ball) & 0xFFFFFFFF, 3, {**TWO_WILD, (0, SPEED): u16(200), **edits}, multi=True, reserve_down=True,
	whole_hp=True, idle=1500, wild=True, ball=ball)
	for i, (name, edits) in enumerate(BALL_FOES.items()) for ball in ((POKE_BALL,) if name.startswith("hard") else (POKE_BALL, MASTER_BALL)) for k in range(2 if ball == POKE_BALL else 1)})
ITEM_PLAYS = 700   # frames for an item's two lines and the HP bar, after which the next menu is open
MONEY = BLOCK0 + 0x7C   # the player's money (saves.md): read at the case's start and end, for the prize

MULTI = False   # the case being run is a multi battle's
# Both of the player's down in one turn with members left (battle-doubles.md, Both down): by one Swift of foe 1's, by the two
# foes' Tackles, or by poison at the turn's end; one member behind or two; against one trainer of two and two trainers.
SWIFT, GROWL_TOO = 129, 45
SETTLES = {"settle": 2000, "idle": 6000}   # the losses at the turn's end and the faints play with no draw
FELL = {"one": {**moves(1, SWIFT), **moves(3, GROWL_TOO)}, "each": {**moves(1, 33), **moves(3, 33)},
        "end": {**moves(1, GROWL_TOO), **moves(3, GROWL_TOO), (0, STATUS): bytes([8]), (2, STATUS): bytes([8])}}
CASES.update({f"fell-{how}-{left}-{'pair-' if pair else ''}{k}": Case(
	(0xD5000000 + 0x2F4051F * k + 0x10203 * i + 0x51F2B3 * left) & 0xFFFFFFFF, 4,
	{**PLAYER, **BIG_FOES, **edits, (0, HP): u16(1), (2, HP): u16(1)}, three=True, pair=pair, fourth=15 if left == 2 else 0,
	**(SETTLES if how == "end" else {}))
	for i, (how, edits) in enumerate(FELL.items()) for left in (1, 2) for pair in (False, True) for k in range(3)})
# Foe 1 falls beside them, to poison too: its trainer has a next one.
CASES.update({f"fell-foe-{left}-pair-{k}": Case(
	(0xD5800000 + 0x2F4051F * k + 0x51F2B3 * left) & 0xFFFFFFFF, 3,
	{**PLAYER, **BIG_FOES, **FELL["end"], (0, HP): u16(1), (2, HP): u16(1), (1, HP): u16(1), (1, STATUS): bytes([8]), (1, LEVEL): bytes([2])},
	three=True, pair=True, fourth=15 if left == 2 else 0, **SETTLES) for left in (1, 2) for k in range(3)})

SLOTS: dict[int, int] = {}   # each player battler's party slot, read while it stands: a fainted battler's byte changes


# Struggle (165) in a double battle: one battler with no PP left, 200 HP each, so its cost fells it on the fourth use
# (battle-moves.md, Struggle).
CASES.update({f"struggle-{who}-{k}": Case((0xD1000000 + 0x2F4051F * k + 0x51F2B3 * who) & 0xFFFFFFFF, 5,
                                          {**PLAIN, **LONG, (who, PP): bytes(4)})
              for who in range(4) for k in range(3)})
# SonicBoom (49) and Comet Punch (4) at Ghosts, which they cannot touch: by battler 0, 1 or 3 at both of the other side
# (battle.md, A type it cannot touch).
CASES.update({f"ghosts-{move}-{who}-{k}": Case((0xD2000000 + 0x2F4051F * k + 0x51F2B3 * who + 0x10001 * move) & 0xFFFFFFFF, 4,
                                               {**PLAIN, **LONG, **moves(who, move, move if who == 0 else 0),
                                                **{(b, TYPES): bytes((GHOST, GHOST)) for b in ((1, 3) if who == 0 else (0, 2))}})
              for move in (49, 4) for who in (0, 1, 3) for k in range(2)})
# A trainer's Comet Punch beside Tackle, or beside Gust, which a Ghost can take, with battler 0 a Ghost and battler 2 not:
# the AI scores it at both (battle.md, Multi-hit and level damage in the trainer's scoring).
CASES.update({f"ghosts-ai-{who}-{k}": Case((0xD4000000 + 0x2F4051F * k + 0x51F2B3 * who) & 0xFFFFFFFF, 4,
                                           {**PLAIN, **LONG, **moves(who, 4, 33 if k % 2 else 16),
                                            (0, TYPES): bytes((GHOST, GHOST))}) for who in (1, 3) for k in range(4)})
# Take Down's recoil that knocks its user out, each of the four in turn (battle-moves.md, Recoil).
CASES.update({f"recoil-down-{who}-{k}": Case((0xD6000000 + 0x2F4051F * k + 0x51F2B3 * who) & 0xFFFFFFFF, 3,
                                             {**PLAIN, **LONG, **moves(who, 36, 36 if who % 2 == 0 else 0),
                                              (who, HP): u16(1), (who, SPEED): u16(99)}) for who in range(4) for k in range(2)})
# Stages lowered at one holder of the two a move is aimed at (battle.md, Stat-stage moves): Growl beside Leer by the foes
# at battler 0 or 2 with Hyper Cutter, Clear Body or White Smoke, and by the player's two at battler 1 or 3.
CASES.update({f"kept-{ability}-{holder}-{k}": Case((0xD5000000 + 0x2F4051F * k + 0x51F2B3 * holder + 0x10001 * ability) & 0xFFFFFFFF, 4,
                                                   {**LONG, **moves(holder ^ 1, 45), **moves(holder ^ 3, 43),
                                                    **moves(holder, 33, 33), **moves(holder ^ 2, 33, 33),
                                                    (holder, ABILITY): bytes([ability])})
              for ability in (52, 29, 73) for holder in range(4) for k in range(1 + (ability == 52))})
# The AI's weather moves beside a partner that has fallen (battle-moves-3.md, Sandstorm; Rain Dance and Hail): battler 3 falls to
# the first turn's Tackle, a Rock type, with Sand Veil (8) or with Blizzard, which count while it stands, or with nothing. Nine
# turns: the weather of the first is over after the fifth, and the AI then chooses with its partner down.
FALLEN_BY = {"hail-knows": (258, moves(3, 59, 59)), "hail": (258, {}), "sand-rock": (201, {(3, TYPES): bytes((5, 5))}),
             "sand-veil": (201, {(3, ABILITY): bytes([8])}), "sand": (201, {}), "sun": (241, {}), "rain": (240, {})}
CASES.update({f"fallen-{name}-{k}": Case((0xD7800000 + 0x2F4051F * k + 0x51F2B3 * i) & 0xFFFFFFFF, 9,
                                         {**PLAIN, **BIG, **moves(1, move, 45), (3, HP): u16(1), (0, SPEED): u16(99), **edits},
                                         full_level=True, whole_hp=True)
              for i, (name, (move, edits)) in enumerate(FALLEN_BY.items()) for k in range(4)})
# Its moves with a test of their own in flag 7, each beside Tackle, by a foe whose partner knows Helping Hand (battle-moves.md).
CASES.update({f"helped-{move}-{k}": Case((0xD8800000 + 0x2F4051F * k + 0x51F2B3 * move) & 0xFFFFFFFF, 5,
                                         {**PLAIN, **LONG, **moves(1, move, 33), **moves(3, 270, 33)})
              for move in (52, 55, 84, 89, 222) for k in range(3)})
# SonicBoom by battler 1 at two battlers with just the HP it takes, or with less (battle.md, Fixed damage).
CASES.update({f"boom-down-1-{k}": Case((0xD3000000 + 0x2F4051F * k + 0x51F2B3) & 0xFFFFFFFF, 3,
                                       {**PLAIN, **LONG, **moves(1, 49),
                                        **{(b, HP): u16(20 - 9 * (k % 2)) for b in (0, 2)}}) for k in range(4)})


def growth(n: Nds, i: int) -> list[int]:
	"""A player battler's party entry, in the battle's copy of the party: its experience, effort values and original
	trainer's id (saves.md, Party entry); zeros for the trainers' battlers and a multi battle's partner."""
	if i % 2 or (i == 2 and MULTI):
		return [0] * 8
	if n.u16(BATTLERS + BATTLER_SIZE * i + HP) > 0:
		SLOTS[i] = n.u8(CONTEXT + PARTY_SLOT + i)   # a replacement changes it
	slot = SLOTS.setdefault(i, n.u8(CONTEXT + PARTY_SLOT + i))
	e = PLAYER_PARTY + 0xEC * slot
	pid, _, check = struct.unpack("<IHH", n.read(e, 8))
	halves = crypt(list(struct.unpack("<64H", n.read(e + 8, 128))), check)
	a = ORDERS[(pid >> 13 & 31) % 24].index("A")
	block = struct.pack("<16H", *halves[16 * a:16 * a + 16])
	return [struct.unpack_from("<I", block, 8)[0], *block[16:22], struct.unpack_from("<I", block, 4)[0]]


FULL_LEVEL, FULL_EXPERIENCE = 100, 1059860   # Turtwig's growth table's last row (species.md, Experience tables)


def fill_level(n: Nds) -> None:
	"""Battler 0 at level 100, in the battle and in its party entry with the experience of that level."""
	n.write(BATTLERS + LEVEL, bytes([FULL_LEVEL]))
	e = PLAYER_PARTY + 0xEC * SLOTS.setdefault(0, n.u8(CONTEXT + PARTY_SLOT))
	pid, flags, check = struct.unpack("<IHH", n.read(e, 8))
	halves = crypt(list(struct.unpack("<64H", n.read(e + 8, 128))), check)
	a = 16 * ORDERS[(pid >> 13 & 31) % 24].index("A")
	halves[a + 4], halves[a + 5] = FULL_EXPERIENCE & 0xFFFF, FULL_EXPERIENCE >> 16
	check = sum(halves) & 0xFFFF
	n.write(e, struct.pack("<IHH", pid, flags, check) + struct.pack("<64H", *crypt(halves, check)))
	stats = crypt(list(struct.unpack("<50H", n.read(e + 0x88, 100))), pid)
	stats[2] = stats[2] & 0xFF00 | FULL_LEVEL
	n.write(e + 0x88, struct.pack("<50H", *crypt(stats, pid)))


def party_match(n: Nds, i: int, slot: int | None = None, whole: bool = False) -> None:
	"""Copy a player battler's moves, PP and HP into its party entry (or the entry at `slot`), so a
	level-up, which rebuilds the battler from the entry, keeps the case's edits (saves.md, Party entry); with
	`whole` its maximum HP too, so a member switched out and back keeps it."""
	b = n.read(BATTLERS + BATTLER_SIZE * i, BATTLER_SIZE)
	e = PLAYER_PARTY + 0xEC * (SLOTS.setdefault(i, n.u8(CONTEXT + PARTY_SLOT + i)) if slot is None else slot)
	pid, flags, _ = struct.unpack("<IHH", n.read(e, 8))
	halves = crypt(list(struct.unpack("<64H", n.read(e + 8, 128))), n.u16(e + 6))
	at = 16 * ORDERS[(pid >> 13 & 31) % 24].index("B")
	halves[at:at + 4] = struct.unpack("<4H", b[MOVES:MOVES + 8])
	halves[at + 4:at + 6] = struct.unpack("<2H", b[PP:PP + 4])
	a = 16 * ORDERS[(pid >> 13 & 31) % 24].index("A")
	halves[a + 1] = b[ITEM] | b[ITEM + 1] << 8   # the held item
	halves[a + 6] = halves[a + 6] & 0xFF00 | b[FRIENDSHIP]   # the friendship, below the ability
	check = sum(halves) & 0xFFFF
	n.write(e, struct.pack("<IHH", pid, flags, check) + struct.pack("<64H", *crypt(halves, check)))
	stats = crypt(list(struct.unpack("<50H", n.read(e + 0x88, 100))), pid)
	if whole:
		stats[4] = b[MAX_HP] | b[MAX_HP + 1] << 8
	stats[3] = min(b[HP] | b[HP + 1] << 8, stats[4])  # within the entry's max HP, which a level-up starts from
	n.write(e + 0x88, struct.pack("<50H", *crypt(stats, pid)))


def party_ability(n: Nds, slot: int, ability: int) -> None:
	"""Set the ability of the battle's copy of party entry `slot`: section A's byte 13 (saves.md, Party entry)."""
	e = PLAYER_PARTY + 0xEC * slot
	pid, flags, check = struct.unpack("<IHH", n.read(e, 8))
	halves = crypt(list(struct.unpack("<64H", n.read(e + 8, 128))), check)
	at = 16 * ORDERS[(pid >> 13 & 31) % 24].index("A") + 6
	halves[at] = halves[at] & 0xFF | ability << 8
	check = sum(halves) & 0xFFFF
	n.write(e, struct.pack("<IHH", pid, flags, check) + struct.pack("<64H", *crypt(halves, check)))


def held_after(n: Nds, pids: dict) -> list[str]:
	"""After the battle, each player battler's held item and HP in the field's party, found by its personality (saves.md,
	Party entry): "held BATTLER ITEM" and "left BATTLER HP". The entry as before the battle while it has not ended. The
	states' members are copies, so one entry stands for one battler alone."""
	party = n.read(BLOCK0 + PARTY_SECTION, PARTY_BYTES)
	out, taken = [], set()
	for i, pid in pids.items():
		at = next((k for k in range(0, PARTY_BYTES - 0x88, 4)
		           if k not in taken and struct.unpack_from("<I", party, k)[0] == pid), None)
		if at is None:
			continue
		taken.add(at)
		halves = crypt(list(struct.unpack_from("<64H", party, at + 8)), struct.unpack_from("<H", party, at + 6)[0])
		out.append(f"held {i} {halves[16 * ORDERS[(pid >> 13 & 31) % 24].index('A') + 1]}")
		stats = crypt(list(struct.unpack_from("<50H", party, at + 0x88)), pid)
		out.append(f"left {i} {stats[3]}")
	return out


def party_hp(n: Nds, slot: int, hp: int) -> None:
	"""Set the HP of the battle's copy of party entry `slot` (saves.md, Party entry)."""
	e = PLAYER_PARTY + 0xEC * slot
	pid = n.u32(e)
	stats = crypt(list(struct.unpack("<50H", n.read(e + 0x88, 100))), pid)
	stats[3] = hp
	n.write(e + 0x88, struct.pack("<50H", *crypt(stats, pid)))


def battler_line(n: Nds, i: int) -> str:
	b = n.read(BATTLERS + BATTLER_SIZE * i, BATTLER_SIZE)
	w = lambda o: b[o] | b[o + 1] << 8  # noqa: E731
	u = lambda o: int.from_bytes(b[o:o + 4], "little")  # noqa: E731
	fields = [w(0), b[TYPES], b[TYPES + 1], b[LEVEL], *(w(0x02 + 2 * k) for k in range(5)), w(HP), w(MAX_HP),
	          *(w(0x0C + 2 * k) for k in range(4)), *b[0x2C:0x30], *b[0x18:0x20], b[ABILITY], u(STATUS), u(CONDITION),
	          u(PERSONALITY), u(IVS), *growth(n, i), u(MOVE_EFFECTS), u(COUNTERS), w(ITEM), b[FRIENDSHIP]]
	return " ".join(str(v) for v in fields)


def bag_at(n: Nds, foe: int) -> tuple[int, int]:
	"""Where the AI's work area holds the bag items of battler 1's or 3's trainer (four u16) and the count that opens the
	later slots (battle.md, The trainer's items)."""
	from battle_turns import AI_FLAGS_AT, TRAINER_ITEMS, TRAINER_SIZE
	work = n.u32(AI_FLAGS_AT[0])
	return work + TRAINER_ITEMS + 8 * (foe // 2), work + TRAINER_SIZE + foe // 2


def foe_hp(n: Nds, foe: int) -> None:
	"""The foe's entry in the battle's party of its trainer takes its battler's HP and maximum HP: an item's heal reads
	the entry. At the states' frames the game may hold foe 1's entry open, its values not encrypted."""
	at = BATTLERS + BATTLER_SIZE * foe
	e = PLAYER_PARTY + PARTY_STEP * foe + 0xEC * n.u8(CONTEXT + PARTY_SLOT + foe)
	pid, flags = n.u32(e), n.u16(e + 4)
	if pid != n.u32(at + PERSONALITY):
		raise SystemExit(f"battle_doubles: foe {foe}'s party entry is not where it should be")
	key = (lambda values: values) if flags & VALUES_OPEN else (lambda values: crypt(values, pid))
	stats = key(list(struct.unpack("<50H", n.read(e + 0x88, 100))))
	if stats[4] != n.u16(at + MAX_HP) and stats[2] & 0xFF != n.u8(at + LEVEL):
		raise SystemExit(f"battle_doubles: foe {foe}'s party entry does not read")
	stats[3], stats[4] = n.u16(at + HP), n.u16(at + MAX_HP)
	n.write(e + 0x88, struct.pack("<50H", *key(stats)))


def start(n: Nds, three: bool, multi: bool = False, forest: bool = False, barry: bool = False,
          pair: bool = False, fight: tuple | None = None, bag: bool = False) -> None:
	"""From the house state, starts trainer 368's double battle with two-wild's party, and with `three` a copy of its
	second member as a third (saves.md, Party count), or with `multi` a multi battle beside PARTNER against FOES, or
	with `pair` FOREST_PAIR's battle with no companion, or with `fight` that partner and foes; returns at the battle's
	start."""
	from battle_turns import BAG_BALLS, BAG_MEDICINE
	from script_commands import patched, words
	n.load(STATES / "two-wild-interp.dst")
	party = bytearray(n.read(BLOCK0 + PARTY_SECTION, PARTY_BYTES))
	if three:
		party[4:8] = struct.pack("<I", 3)
		party[8 + 2 * 0xEC:8 + 3 * 0xEC] = party[8 + 0xEC:8 + 2 * 0xEC]
	command = (words(672, *fight) if fight else words(229, *FOREST_PAIR) if forest or pair
	           else words(672, BARRY, *FOES) if barry
	           else words(672, PARTNER, *FOES) if multi else words(229, TRAINER, 0, 2))

	def before(m: Nds) -> None:
		from script_commands import flag, variable
		m.write(BLOCK0 + PARTY_SECTION, bytes(party))
		if forest:
			at, bit = flag(COMPANION_FLAG)
			m.write(at, bytes([m.u8(at) | bit]))
			m.w16(variable(COMPANION_VAR), CHERYL)
		if pair:
			at, bit = flag(COMPANION_FLAG)
			m.write(at, bytes([m.u8(at) & ~bit & 0xFF]))
		if bag:
			m.write(BAG_MEDICINE, u16(POTION) + u16(30))
			m.write(BAG_BALLS, u16(POKE_BALL) + u16(30))
	patched(n, command, before=before)


def make_state(rom: str, three: bool, multi: bool = False, forest: bool = False, barry: bool = False,
               pair: bool = False, fight: tuple | None = None, led: tuple = (), bag: bool = False) -> None:
	n = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
	start(n, three or pair, multi, forest, barry, pair, fight, bag)
	begin = WORK / "doubles-begin.dst"
	WORK.mkdir(parents=True, exist_ok=True)
	if led:
		n.run(2)
		for b, ability in led:
			n.write(BATTLERS + BATTLER_SIZE * b + ABILITY, bytes([ability]))
	n.save(begin)
	begun = n.frame
	first = []
	n.hook("write", BATTLE_RNG, lambda a, s: first.append(n.frame) if not first and n.register("r14") == FIRST_CHOICE
	       else None, size=4)
	while not first and n.frame - begun < 9000:
		n.run(1)
	n.hook("write", BATTLE_RNG, None)
	if not first:
		sys.exit("battle_doubles: no enemy choice in 9000 frames")
	n.load(begin)
	n.run(first[0] - begun - LEAD)
	species = [n.u16(BATTLERS + BATTLER_SIZE * i) for i in range(4)]
	if 0 in species:
		sys.exit(f"battle_doubles: battlers not set {LEAD} frames before the first choice: {species}")
	name = led_state(led) if led else fight_state(fight) if fight else STATEI if bag else STATEP if pair else STATEF if forest else STATEB if barry \
		else STATEM if multi else STATE3 if three else STATE
	n.save(STATES / name)
	print(f"saved {name}: {first[0] - begun - LEAD} frames after the battle's script started; species {species}",
	      [battler_line(n, b) for b in range(4)] if led else "")
	n.close()


# The berries that cure a status, Shed Skin and Hydration (battle-moves.md, Held items; battle.md, Shed Skin and
# Hydration). Everyone is Normal at 300 HP. In the `given` cases the other side's first battler gives the status in turn;
# in the `had` cases the holders have it as the first turn begins.
CHERI, CHESTO, PECHA, RAWST, ASPEAR, PERSIM, LUM = 149, 150, 151, 152, 153, 156, 157
NORMAL = {(i, TYPES): bytes([0, 0]) for i in range(4)}
WORD = {"sleep": 3, "poison": 0x08, "burn": 0x10, "freeze": 0x20, "paralysis": 0x40, "toxic": 0x80}
CURES = {"sleep": (CHESTO, 79), "poison": (PECHA, 77), "burn": (RAWST, 261), "paralysis": (CHERI, 86), "toxic": (PECHA, 92),
         "confusion": (PERSIM, 109), "freeze": (ASPEAR, 0)}


def had(name: str, who: tuple) -> dict:
	"""The status `name` on each battler of `who` as the first turn begins; confusion for three turns."""
	return {(i, CONDITION if name == "confusion" else STATUS): (3 if name == "confusion" else WORD[name]).to_bytes(4, "little") for i in who}


CASES.update({
	**{f"cure-given-{name}-{a}{'-lum' if item == LUM else ''}": Case(
		(0xD1000000 + 0x30516A1 * k + a) & 0xFFFFFFFF, 4,
		{**PLAIN, **SOLID, **NORMAL, **moves(a, move, 33), **moves(a + 2, 33, move),
		 **{(i, ITEM): u16(item) for i in (1 - a, 3 - a)}})
	   for k, (name, (berry, move)) in enumerate(CURES.items()) if move for a in (0, 1) for item in (berry, LUM)},
	**{f"cure-had-{name}-{a}": Case((0xD2000000 + 0x2F4051F * k + a) & 0xFFFFFFFF, 3,
	                                {**PLAIN, **SOLID, **NORMAL, **had(name, (a, a + 2)), (a, ITEM): u16(berry), (a + 2, ITEM): u16(LUM)})
	   for k, (name, (berry, _)) in enumerate(CURES.items()) for a in (0, 1)},
	# A switch as the turn's first action: is a berry checked after it? Both foes confused, so a draw tells.
	**{f"cure-swap-{k}": Case((0xD2900000 + 0x2F4051F * k) & 0xFFFFFFFF, 2,
	                          {**PLAIN, **SOLID, **NORMAL, **had("confusion", (1, 3)), (1, ITEM): u16(PERSIM), (3, ITEM): u16(LUM)},
	                          three=True, swaps=(0,)) for k in range(2)},
	"cure-had-both-0": Case(0xD2800000, 3, {**PLAIN, **SOLID, **NORMAL, **had("poison", (0, 2)), **had("confusion", (0, 2)),
	                                        (0, ITEM): u16(LUM), (2, ITEM): u16(PERSIM)}),
	**{f"shed-{name}-{a}": Case((0xD3000000 + 0x30516A1 * k + a) & 0xFFFFFFFF, 5,
	                            {**PLAIN, **SOLID, **NORMAL, **had(name, (a, a + 2)), **{(i, ABILITY): bytes([61]) for i in (a, a + 2)}})
	   for k, name in enumerate(WORD) for a in (0, 1)},
	**{f"hydrate-{name}-{a}": Case((0xD4000000 + 0x2F4051F * k + a) & 0xFFFFFFFF, 4,
	                               {**PLAIN, **SOLID, **NORMAL, **moves(0, 240, 33), **had(name, (a, a + 2)),
	                                **{(i, ABILITY): bytes([93]) for i in (a, a + 2)}})
	   for k, name in enumerate(WORD) for a in (0, 1)},
})

# The AI's ability guess with Captivate and Attract (213), for battler 1, whose trainer has flag 0, made a female Ralts, at player battlers of two abilities (battle.md, The AI's
# ability guess): Swinub's Oblivious or Snow Cloak, Tentacool's Clear Body or Liquid Ooze, Glameow's Limber or Own Tempo; male,
# and female; and with Mold Breaker.
MALE, FEMALE = (bytes([0]), bytes([0xF0])), (bytes([1]), bytes([0x10]))
TWO_ABILITIES = {"swinub": 220, "tentacool": 72, "glameow": 431}
GUESSES = [(name, move, species, MALE, {}) for name, move in (("captivate", CAPTIVATE), ("attract", 213)) for species in TWO_ABILITIES] + [
	(f"{name}-female", move, "swinub", FEMALE, {}) for name, move in (("captivate", CAPTIVATE), ("attract", 213))] + [
	(f"{name}-breaker", move, "swinub", MALE, {(1, ABILITY): bytes([104])}) for name, move in (("captivate", CAPTIVATE), ("attract", 213))]
CASES.update({f"guess-{name}-{species}-{k}": Case((0x76D00000 + 0x2E6F7B1 * k + 0x51F2B3 * i) & 0xFFFFFFFF, 4, {
	**PLAYER, **moves(1, move, 33), **moves(3, 33, 45), **LONG, (1, 0): u16(280), **{(1, at): value for (_, at), value in FEMALE_RALTS.items()}, **extra,
	**{(b, 0): u16(TWO_ABILITIES[species]) for b in (0, 2)}, **{(b, GENDER): gender[0] for b in (0, 2)}, **{(b, PERSONALITY): gender[1] for b in (0, 2)}})
	for i, (name, move, species, gender, extra) in enumerate(GUESSES) for k in range(2)})
# Uproar (253) by battler 0 and sleep at others: the foes' Spore (147) at both player battlers, and a partner asleep without and with Soundproof.
CASES.update({f"loud-{name}-{k}": Case((0x76F00000 + 0x2E6F7B1 * k + 0x51F2B3 * i) & 0xFFFFFFFF, 4, {
	**moves(0, 253), **moves(2, 150, 150), **moves(1, 33, 33), **moves(3, 33, 33), **LONG, (0, SPEED): u16(200), **extra})
	for i, (name, extra) in enumerate({"spore": {**moves(1, 147, 147), **moves(3, 147, 147)}, "partner": {(2, STATUS): bytes([5, 0, 0, 0])},
		"proof": {(2, STATUS): bytes([5, 0, 0, 0]), (2, ABILITY): bytes([43])}}.items()) for k in range(3)})
# Flag 7 with no move that deals damage: a raise beside other status moves, with a partner that has a damaging move and with none.
QUIET = {"raise": (347, 45), "two": (14, 106), "four": (347, 45, 14, 104), "drop": (106, 43)}
CASES.update({f"quiet-{name}-{who}-{k}": Case((0x76E00000 + 0x2E6F7B1 * k + 0x51F2B3 * i + 0x3D4C5 * j) & 0xFFFFFFFF, 6, {
	**PLAYER, **moves(1, *(ids if who == "both" else (33, 45))), **moves(3, *ids), **LONG})
	for i, (name, ids) in enumerate(QUIET.items()) for j, who in enumerate(("both", "one")) for k in range(2)})
# The moves the story's battles still refuse in a double battle, each for both player battlers, for the second alone, and in a
# wild pair's choice beside Tackle (battle-doubles.md, Moves played as in a single battle).
ALONE = {"solar": 76, "present": 217, "conversion2": 176, "painsplit": 220, "bond": 194, "roleplay": 272, "coat": 277, "belly": 187, "assurance": 372}
CASES.update({f"{'wild-' if who == 'wild' else ''}alone-{name}-{who}-{k}": Case((0x76000000 + 0x2E6F7B1 * k + 0x51F2B3 * i + 0x3D4C5 * j) & 0xFFFFFFFF, 5, edits, wild=who == "wild", multi=who == "wild",
                                                     reserve_down=who == "wild", whole_hp=who == "wild", idle=1200 if who == "wild" else IDLE)
              for i, (name, move) in enumerate(ALONE.items())
              for j, (who, edits) in enumerate({"both": {**moves(0, move, move), **moves(2, move, move), **PLAIN_FOES, **LONG},
                                                "second": {**moves(0, 33, 33), **moves(2, move, move), **PLAIN_FOES, **LONG},
                                                "wild": {**TWO_WILD, **moves(1, move, 33), **moves(3, 33, 45), **LONG}}.items())
              for k in range(2)})
# Assurance by the slower of the player's two at foe 1, which the other hit and which then healed to above where the turn began (Recover), or did not.
CASES.update({f"alone-assurance-{name}-{k}": Case((0x76D00000 + 0x2E6F7B1 * k + 0x51F2B3 * i) & 0xFFFFFFFF, 3, {
	**moves(0, 372, 372), **moves(2, 33, 33), **moves(1, move, move), **moves(3, 45, 45), **LONG, (2, SPEED): u16(200), (1, SPEED): u16(100),
	(1, HP): u16(120)}, aim_first=True) for i, (name, move) in enumerate({"healed": 105, "struck": 45}.items()) for k in range(3)})
# SolarBeam by battler 0 at foe 3, which battler 2's Swift knocks out between its two turns.
CASES.update({f"alone-solar-down-{k}": Case((0x76B00000 + 0x2E6F7B1 * k) & 0xFFFFFFFF, 3, {
	**moves(0, 76, 76), **moves(2, 129, 129), **moves(1, 45, 45), **moves(3, 45, 45), **LONG, (0, SPEED): u16(200), (3, HP): u16(1), **LOW})
	for k in range(3)})
# Destiny Bond by battlers at 1 HP, faster than the foes that knock them out (the foes at level 1, so no level is gained).
CASES.update({f"alone-bond-down-{k}": Case((0x76C00000 + 0x2E6F7B1 * k) & 0xFFFFFFFF, 3, {**moves(0, 194, 194), **moves(2, 33, 33), **moves(1, 33, 33), **moves(3, 33, 33), **LONG,
                                                                                    (0, HP): u16(1), (0, SPEED): u16(200), **LOW}, three=True) for k in range(4)})
# Perish Song (195) in one: three turns, as at the fourth's end everybody falls; at Soundproof (43); and by a wild one.
CASES.update({f"{'wild-' if who == 'wild' else ''}alone-perish-{who}-{k}": Case((0x76800000 + 0x2E6F7B1 * k + 0x3D4C5 * j) & 0xFFFFFFFF, 3, edits, wild=who == "wild", multi=who == "wild",
                                                     reserve_down=who == "wild", whole_hp=who == "wild", idle=1200 if who == "wild" else IDLE)
              for j, (who, edits) in enumerate({"second": {**moves(0, 33, 33), **moves(2, 195, 195), **PLAIN_FOES, **LONG},
                                                "proof": {**moves(0, 33, 33), **moves(2, 195, 195), **PLAIN_FOES, **LONG, (3, ABILITY): bytes([43])},
                                                "wild": {**TWO_WILD, **moves(1, 195, 33), **moves(3, 33, 45), **LONG}}.items())
              for k in range(2)})
# Its end at the fourth turn's: all four fall, or one side alone, the other or all but one with Soundproof, the foes' trainer with nobody left.
DEAF = {"all": (), "foes": (0, 2), "mine": (1, 3), "one-foe": (0, 2, 3), "one-mine": (1, 2, 3)}
CASES.update({f"perish-end-{name}-{k}": Case((0x76A00000 + 0x2E6F7B1 * k + 0x51F2B3 * i) & 0xFFFFFFFF, 5, {
	**CALM, **moves(2, 195, 45), **{(b, ABILITY): bytes([43]) for b in deaf}, **LOW}, whole_hp=True, idle=9000)
	for i, (name, deaf) in enumerate(DEAF.items()) for k in range(3)})
# Brick Break (280) at screens (battle-moves-2.md, Brick Break): the player's battler 0 at what foe 1 puts up, with battler 2's Tackle
# after it; the foes' at what battlers 0 and 2 put up; at a Ghost; and missing. In the Spear Pillar battle (partner 619, foes 528 and
# 407) the foes' beside their own AI flags, and the player's beside the partner.
BRICK, REFLECT, LIGHT, FASTER = 280, 115, 113, lambda b: {(b, SPEED): u16(250)}
MINE = {**moves(0, BRICK, BRICK), **moves(2, 33, 33), **moves(3, 45, 45), **FASTER(1), (0, SPEED): u16(100)}
THEIRS = {**moves(0, REFLECT, REFLECT), **moves(2, LIGHT, LIGHT), **moves(1, BRICK, 33), **moves(3, BRICK, 33), **FASTER(0), **FASTER(2)}
BRICKS = {
	"mine": {**MINE, **moves(1, REFLECT, REFLECT)}, "both": {**MINE, **moves(1, REFLECT, LIGHT)},
	"miss": {**MINE, **moves(1, REFLECT, REFLECT), (1, EVASION): bytes([12]), (3, EVASION): bytes([12])},
	"ghost": {**MINE, **moves(1, REFLECT, REFLECT), **GHOSTLY(1), **GHOSTLY(3)}, "theirs": THEIRS}
CASES.update({f"brick-{name}-{k}": Case((0x77000000 + 0x2E6F7B1 * k + 0x51F2B3 * i) & 0xFFFFFFFF, 4, {**LONG, **LOW, **edits})
              for i, (name, edits) in enumerate(BRICKS.items()) for k in range(3)})
SPEAR_BRICKS = {"theirs": {**moves(0, REFLECT, REFLECT), **moves(1, BRICK, 33), **moves(3, BRICK, 33), **FASTER(0)},
                "mine": {**moves(0, BRICK, BRICK), **moves(1, REFLECT, 33), **moves(3, LIGHT, 33), **FASTER(1), **FASTER(3)},
                "partner": {**moves(0, REFLECT, LIGHT), **moves(2, BRICK, 33), **moves(1, REFLECT, 33), **FASTER(1)}}
CASES.update({f"spear-brick-{name}-{k}": Case((0x77800000 + 0x2E6F7B1 * k + 0x51F2B3 * i) & 0xFFFFFFFF, 4, {**edits, **{
	(b, f): u16(900) for b in range(4) for f in (HP, MAX_HP)}}, multi=True, fight=(619, 528, 407), whole_hp=True, full_level=True)
	for i, (name, edits) in enumerate(SPEAR_BRICKS.items()) for k in range(4)})
# Teeter Dance (298; battle-moves-2.md, Teeter Dance) at every other battler: by battler 0, by foe 1, with a partner that has Own Tempo, and a
# foe down. Facade (263) and Superpower (276) by both of the player's, battler 0 burned.
TEETER, OWN_TEMPO, CALM_FOES = 298, 20, {**moves(1, 150, 150), **moves(3, 150, 150)}
DANCES = {
	"mine": {**moves(0, TEETER, TEETER), **moves(2, 33, 33), **PLAIN_FOES}, "theirs": {**PLAYER, **moves(1, TEETER, 33), **moves(3, 33, 33)},
	"tempo": {**moves(0, TEETER, TEETER), **moves(2, 33, 33), **PLAIN_FOES, (2, ABILITY): bytes([OWN_TEMPO])},
	"down": {**moves(0, TEETER, TEETER), **moves(2, 98, 98), **CALM_FOES, (3, HP): u16(1)}}
CASES.update({f"teeter-{name}-{k}": Case((0x76C80000 + 0x2E6F7B1 * k + 0x51F2B3 * i) & 0xFFFFFFFF, 4, {**LONG, **LOW, **edits})
              for i, (name, edits) in enumerate(DANCES.items()) for k in range(3)})
CASES.update({f"late-hits-{k}": Case((0x76C90000 + 0x2E6F7B1 * k) & 0xFFFFFFFF, 4, {
	**LONG, **LOW, **moves(0, 263, 263), **moves(2, 276, 276), **CALM_FOES, (0, STATUS): bytes([0x10, 0, 0, 0])}) for k in range(3)})
# Heal Block (377; battle-moves-2.md, Heal Block) at both foes: by battler 0 at foes with Recover or Aqua Ring, by foe 1 at the player's two, and
# at a foe behind a substitute.
HURT_ALL = {(b, HP): u16(90) for b in range(4)}
BLOCKS = {
	"mine": {**moves(0, 377, 377), **moves(2, 150, 150), **moves(1, 105, 33), **moves(3, 392, 392), **HURT_ALL},
	"theirs": {**moves(0, 392, 392), **moves(2, 33, 33), **moves(1, 377, 33), **moves(3, 377, 377), **HURT_ALL},
	"decoy": {**moves(0, 377, 377), **moves(2, 150, 150), **moves(1, 164, 164), **moves(3, 33, 33), (1, 0x06): u16(300)}}
CASES.update({f"healblock-{name}-{k}": Case((0x76CA0000 + 0x2E6F7B1 * k + 0x51F2B3 * i) & 0xFFFFFFFF, 6, {**LONG, **LOW, **edits})
              for i, (name, edits) in enumerate(BLOCKS.items()) for k in range(3)})


def run_case(rom: str, name: str, out: Path) -> None:
	from battle_turns import BAG_BUTTON, BALL_AT, BALL_POCKET, HEAL_AT, HEAL_POCKET, USE_BUTTON   # it imports this module
	global MULTI
	case = CASES[name]
	MULTI = case.multi
	n = Nds(rom, jit=False)
	n.load(STATES / (led_state(case.led) if case.led
	                 else STATEI if case.items else STATEW if case.wild else fight_state(case.fight) if case.fight else STATEP if case.pair else STATEF if case.forest
	                 else STATEB if case.barry else STATEM if case.multi else STATE3 if case.three else STATE))
	for (who, offset), data in case.edits.items():
		if who == 2 and case.three and offset in (MOVES, PP):
			n.write(BATTLERS + BATTLER_SIZE * who + offset, data)
	if case.three:
		# the third member: the case's moves for battler 2, at full HP
		party_match(n, 2, slot=2, whole=case.whole_hp)
		if case.third:
			party_ability(n, 2, case.third)
		if case.third_hp:
			party_hp(n, 2, case.third_hp)
	if len(case.swaps) == 2 or case.fourth:
		# and a fourth, its copy; the word before the entries counts them
		n.write(PLAYER_PARTY + 3 * 0xEC, n.read(PLAYER_PARTY + 2 * 0xEC, 0xEC))
		n.w32(PLAYER_PARTY - 4, 4)
	if case.fourth:
		party_hp(n, 3, case.fourth)
	for (who, offset), data in case.edits.items():
		at = BATTLERS + BATTLER_SIZE * who + offset
		if offset == GENDER:
			data = bytes([n.read(at, 1)[0] & 0xF0 | data[0]])
		n.write(at, data)
	for i in (0,) if case.multi else (0, 2):
		party_match(n, i, whole=case.whole_hp)
	if case.full_level:
		fill_level(n)
	for foe, items in zip((1, 3), case.bags):
		foe_hp(n, foe)
		at, count = bag_at(n, foe)
		for k in range(4):
			n.w16(at + 2 * k, items[k] if k < len(items) else 0)
		n.write(count, bytes([len(items)]))
	if case.reserve_down and not case.wild:
		party_hp(n, 2 if case.pair else 1, 0)
	n.w32(BATTLE_RNG, case.seed)
	pids = {i: n.u32(PLAYER_PARTY + 0xEC * SLOTS[i]) for i in (0, 2) if i in SLOTS}
	lines = [f"case {name}", f"money {n.u32(MONEY)}"] + [f"battler {i} {battler_line(n, i)}" for i in range(4)]
	for foe in (1, 3) if case.bags else ():
		at, count = bag_at(n, foe)
		lines.append(f"bag {foe} " + " ".join(str(n.u16(at + 2 * k)) for k in range(4)) + f" {n.u8(count)}")
	turns: list[str] = []
	pictures = os.environ.get("PT_DOUBLES_PICTURES")   # a folder for a picture after each touch, to find a menu's places
	st = {"rng": case.seed, "draws": [], "drawn": n.frame, "acted": False, "switches": 0}

	def on_draw(a, s):
		lr = n.register("r14")
		if lr == WILD_CHOICE and st["acted"]:   # battler 1's, or 3's with 1 down, opens the turn
			close()
			st["rng0"] = st["rng"]
		# The foe pick also retargets a move whose target fainted: only a pick the AI's setup follows opens a turn.
		# The switch-out check's draws just before the pick belong to the turn it opens.
		if lr == SETUP and st["acted"] and st["draws"] and st["draws"][-1].startswith(f"{FIRST_CHOICE:08x}:"):
			pick = st["draws"].pop()
			switch = st["draws"][len(st["draws"]) - st["switches"]:] if st["switches"] else []
			del st["draws"][len(st["draws"]) - len(switch):]
			close()
			st["draws"] += switch + [pick]
			st["rng0"] = st["before_switch"] if switch else st["before_pick"]
		if lr in SWITCH_DRAWS:
			if st["switches"] == 0:
				st["before_switch"] = st["rng"]
			st["switches"] += 1
		elif lr != FIRST_CHOICE:
			st["switches"] = 0
		if lr == FIRST_CHOICE:
			st["before_pick"] = st["rng"]
		acts = lr not in AI_DRAWS and not (case.wild and lr in WILD_DRAWS)
		if not st["acted"] and acts:
			st["chosen"] = choices()   # the battle's last turn closes after its memory is freed
		st["acted"] = st["acted"] or acts
		st["draws"].append(f"{lr:08x}:{n.read(CONTEXT + ATTACKER, 1)[0]}:{n.read(CONTEXT + TARGET, 1)[0]}")
		st["rng"] = n.u32(BATTLE_RNG)
		st["drawn"] = n.frame
		if pictures and case.items:
			print(f"draw {lr:08x} frame {n.frame} hp {[n.u16(BATTLERS + BATTLER_SIZE * i + HP) for i in range(4)]}", flush=True)

	def choices():
		return ([n.u16(MOVE_SLOTS + 2 * b) for b in range(4)], [n.u32(CONTEXT + CHOSEN_TARGET + 16 * b) for b in range(4)])

	def close(ended: bool = False):
		chosen = st.pop("chosen", None)
		slots, targets = chosen if ended and chosen else choices()
		turns.append(f"turn {st.get('rng0', case.seed):08x} slots {' '.join(map(str, slots))} targets "
		             f"{' '.join(map(str, targets))}\ndraws {' '.join(st['draws'])}\n"
		             + "\n".join(f"end {i} {battler_line(n, i)}" for i in range(4)))
		st["draws"] = []
		st["acted"] = False

	def on_spend(foe: int, slot: int):
		"""A bag item is spent as its trainer chooses: before the picks, so it opens the turn when it comes first."""
		def spend(a, s):
			if st["acted"]:
				switch = st["draws"][len(st["draws"]) - st["switches"]:] if st["switches"] else []
				del st["draws"][len(st["draws"]) - len(switch):]
				close()
				st["draws"] += switch
				st["rng0"] = st["before_switch"] if switch else st["rng"]
			st["draws"].append(f"spent:{foe}:{slot}")
		return spend

	n.hook("write", BATTLE_RNG, on_draw, size=4)
	for foe, items in zip((1, 3), case.bags):
		for k, item in enumerate(items):
			if item:
				n.hook("write", bag_at(n, foe)[0] + 2 * k, on_spend(foe, k), size=2)
	for call in PASS_CALLS:
		n.hook("exec", call, lambda a, s: st["draws"].append(f"call:{a:08x}"))
	if os.environ.get("PT_DOUBLES_LINES"):   # each text entry read and sequence started, with the draws of its turn so far
		def tell(what: str):
			return lambda a, s: print(f"{name} turn {len(turns)} after {len(st['draws'])} frame {n.frame}: {what} "
			                          f"{n.register('r1' if what == 'entry' else 'r0')}", flush=True)
		n.hook("exec", FETCH, tell("entry"))
		n.hook("exec", PLAY_SOUND, tell("sound"))
	give_up = n.frame + 30000
	shown = []

	def touches(*points, frames: int = 8) -> None:
		for spot in points:
			n.touch(*spot)
			n.run(frames)
			n.touch(None)
			n.run(90)
			if pictures:
				n.run(6, render=6)
				n.screenshot(f"{pictures}/{name}-{len(shown)}.png", "both")
				shown.append(spot)

	def swap_in() -> None:
		"""Each of `swaps` gives its place to a member, the other battler uses its first move; then until a move acts."""
		for b in (0, 2):
			swap = (POKEMON_BUTTON, FOURTH_PANEL if b == 2 and len(case.swaps) == 2 else THIRD_PANEL, SHIFT)
			for spot in swap if b in case.swaps else (FIGHT_BUTTON, FIRST_MOVE, MAGNEMITE_BOX):
				touches(spot, frames=4)
		while not st["acted"] and n.frame < give_up:
			n.run(1)

	if case.swaps and case.swap_turn == 0:
		n.run(200)
		swap_in()
	if case.items:
		n.run(300)
		used = dict(case.items)
		for b in (0, 2):
			touches(*((BAG_BUTTON, HEAL_POCKET, HEAL_AT[POTION], USE_BUTTON, MEMBER_AT[used[b]]) if b in used
			          else (FIGHT_BUTTON, FIRST_MOVE, MAGNEMITE_BOX)))
			n.run(ITEM_PLAYS)
			if pictures:
				print(f"asked {b} frame {n.frame} hp {[n.u16(BATTLERS + BATTLER_SIZE * i + HP) for i in range(4)]} draws {len(st['draws'])}", flush=True)
		while not st["acted"] and n.frame < give_up:
			n.run(1)
	thrown = False
	replaced = False
	swapped = not case.swaps or case.swap_turn == 0
	while len(turns) < case.turns and n.frame < give_up:
		if not swapped and len(turns) == case.swap_turn:
			if n.frame - st["drawn"] < MENU_UP:
				n.run(10)
				continue
			swap_in()
			swapped = True
			continue
		if case.ball and len(turns) == 1 and not thrown:
			if n.frame - st["drawn"] < MENU_UP:
				n.run(10)
				continue
			touches(BAG_BUTTON, BALL_POCKET, BALL_AT[case.ball], USE_BUTTON)
			thrown = True
		down = any(n.u16(BATTLERS + BATTLER_SIZE * b + HP) == 0 for b in (0, 2))
		if case.multi:
			down = n.u16(BATTLERS + HP) == 0 and not case.reserve_down   # only battler 0 is the player's to replace
		if case.passes and st["acted"]:
			down = True
		if (case.three or case.multi) and down and not replaced:
			# No A while the turn plays out: on the party screen it picks the fainted member.
			if n.frame - st["drawn"] < case.settle:
				n.run(30)
				continue
			for spot in ((MULTI_PANEL, SHIFT) if case.multi else (THIRD_PANEL, SHIFT)):
				n.touch(*spot)
				n.run(4)
				n.touch(None)
				n.run(60)
			replaced = True
			if case.fourth:
				n.run(SECOND_ASKED)   # the first one comes in, and the members show again
				touches(FOURTH_PANEL, SHIFT, frames=4)
			continue
		if case.aim_first and n.u16(BATTLERS + BATTLER_SIZE + HP) != 0:
			for spot in (FIGHT_BUTTON, FIRST_MOVE, MAGNEMITE_BOX):
				n.touch(*spot)
				n.run(4)
				n.touch(None)
				n.run(40)
			continue
		n.hold("a")
		n.run(4)
		n.hold()
		n.run(26)
		if n.u16(BATTLERS + BATTLER_SIZE * 3 + HP) == 0 and not case.ball:   # a ball's case asks for no target
			# The target menu's cursor rests on the fainted battler's empty box, where A does nothing.
			n.touch(*MAGNEMITE_BOX)
			n.run(4)
			n.touch(None)
		n.run(26)
		if n.frame - st["drawn"] > case.idle:
			if st["draws"]:
				close(ended=True)
			break
	n.run(600)   # back to the field: the prize is paid as the battle closes
	out.write_text("\n".join(lines + turns + [f"money {n.u32(MONEY)}", *held_after(n, pids)]) + "\n")
	n.close()


# The record's first line; the replay refuses a file without it, so another kind of record is not misread.
# Raise the number whenever a line gains or loses a field.
FORMAT = "format battle_doubles 1"


# Cases run side by side, at most this many: each emulator holds about 200 MB (docs/harness.md, Memory).
JOBS = jobs()


def wait_for_room(jobs: list) -> None:
	"""Block until fewer than JOBS of the started cases still run."""
	while True:
		running = [p for _, p in jobs if p.poll() is None]
		if len(running) < JOBS:
			return
		running[0].wait()


def record(rom: str, out: Path) -> None:
	WORK.mkdir(parents=True, exist_ok=True)
	jobs = []
	for name in CASES:
		part = WORK / f"doubles-{name}.txt"
		part.unlink(missing_ok=True)  # a case that fails must not leave an earlier run's record
		jobs.append((part, subprocess.Popen([sys.executable, "-I", str(HERE / "battle_doubles.py"), "case", rom, name,
		                                     str(part)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)))
		wait_for_room(jobs)
	for part, p in jobs:
		p.wait()
	out.write_text(FORMAT + "\n" + "".join(part.read_text() for part, _ in jobs if part.exists()))
	print(f"wrote {out}: {sum(1 for part, _ in jobs if part.exists())} of {len(jobs)} cases")




def bags(rom: str, foes: list[int]) -> None:
	"""A battle against two single trainers with no companion, or with three numbers a multi battle (the partner first),
	as the game begins it: prints both foes' bags and counts in the AI's work area at the first enemy choice."""
	global FOREST_PAIR
	n = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
	if len(foes) == 2:
		FOREST_PAIR = tuple(foes)
		start(n, True, pair=True)
	else:
		start(n, False, multi=True, fight=tuple(foes))
	first, begun = [], n.frame
	n.hook("write", BATTLE_RNG, lambda a, s: first.append(n.frame) if not first and n.register("r14") == FIRST_CHOICE
	       else None, size=4)
	while not first and n.frame - begun < 3000:
		n.run(1)
	for foe, trainer in zip((1, 3), foes[-2:]):
		at, count = bag_at(n, foe)
		print(f"trainer {trainer}, battler {foe}: species {n.u16(BATTLERS + BATTLER_SIZE * foe)}, bag "
		      f"{[n.u16(at + 2 * k) for k in range(4)]}, count {n.u8(count)}")
	n.close()


def companion(rom: str) -> None:
	"""Command 229 with the companion's flag set or clear and its trainer variable at CHERYL, with one enemy and with
	two: prints the parameter block as the trainer loader starts and the four battlers at the first enemy choice (or
	1600 frames on, for a single battle)."""
	from script_commands import TRAINER_LOADER, flag, patched, variable, words
	n = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
	n.load(STATES / "two-wild-interp.dst")
	party = n.read(BLOCK0 + PARTY_SECTION, PARTY_BYTES)
	for enemy2 in (0, FOREST[1]):
		for flagged in (True, False):
			def before(m: Nds, flagged: bool = flagged) -> None:
				m.write(BLOCK0 + PARTY_SECTION, party)
				at, bit = flag(COMPANION_FLAG)
				m.write(at, bytes([m.u8(at) | bit if flagged else m.u8(at) & ~bit & 0xFF]))
				m.w16(variable(COMPANION_VAR), CHERYL)
			blocks, first = [], []

			def onload(a: int, size: int) -> None:
				p = n.register("r0")
				blocks.append((n.u32(p), n.u32(p + 0x1C), n.u32(p + 0x20), n.u32(p + 0x24)))
			n.hook("exec", TRAINER_LOADER, onload)
			patched(n, words(229, FOREST[0], enemy2), before=before)
			n.hook("exec", TRAINER_LOADER, None)
			n.hook("write", BATTLE_RNG, lambda a, s: first.append(n.frame) if not first and n.register("r14") ==
			       FIRST_CHOICE else None, size=4)
			begun = n.frame
			while not first and n.frame - begun < 1600:
				n.run(1)
			n.hook("write", BATTLE_RNG, None)
			species = [n.u16(BATTLERS + BATTLER_SIZE * i) for i in range(4)]
			levels = [n.u8(BATTLERS + BATTLER_SIZE * i + LEVEL) for i in range(4)]
			print(f"229 {FOREST[0]} {enemy2}, flag {COMPANION_FLAG:#x} {'set' if flagged else 'clear'}: block "
			      f"type {blocks[0][0]:#x}, trainers {blocks[0][1:]}; battlers {species}, levels {levels}")
	n.close()


def main() -> None:
	p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	sub = p.add_subparsers(dest="command", required=True)
	s = sub.add_parser("state")
	s.add_argument("rom")
	s.add_argument("--three", action="store_true", help=f"save {STATE3}, with a third member")
	s.add_argument("--multi", action="store_true", help=f"save {STATEM}, a multi battle")
	s.add_argument("--forest", action="store_true", help=f"save {STATEF}, a multi battle beside the companion")
	s.add_argument("--barry", action="store_true", help=f"save {STATEB}, a multi battle beside {BARRY}")
	s.add_argument("--pair", action="store_true", help=f"save {STATEP}, two single trainers with no partner")
	s.add_argument("--bag", action="store_true", help=f"with --pair: save {STATEI}, with Potions and balls")
	s.add_argument("--fight", type=int, nargs=3, metavar=("PARTNER", "FOE1", "FOE2"),
	               help="save fight_state(), a multi battle of these trainers")
	s.add_argument("--led", type=int, nargs="+", default=[], metavar="BATTLER ABILITY",
	               help="save led_state(): abilities, by battler, that the opening plays")
	r = sub.add_parser("record")
	r.add_argument("rom")
	r.add_argument("--out", type=Path, default=WORK / "doubles.txt")
	r.add_argument("--cases", default="", help="record only the cases whose names start with this")
	m = sub.add_parser("companion", help="229 under Eterna Forest's companion, with one enemy and two")
	m.add_argument("rom")
	g = sub.add_parser("bags", help="the foes' bags as a battle against two trainers, or a multi battle, begins")
	g.add_argument("rom")
	g.add_argument("foes", type=int, nargs="+")
	c = sub.add_parser("case")
	c.add_argument("rom")
	c.add_argument("name")
	c.add_argument("out", type=Path)
	a = p.parse_args()
	if a.command == "state":
		make_state(a.rom, a.three, a.multi or a.forest or a.barry or a.fight is not None, a.forest, a.barry, a.pair,
		           a.fight, tuple(zip(a.led[::2], a.led[1::2])), a.bag)
	elif a.command == "companion":
		companion(a.rom)
	elif a.command == "bags":
		bags(a.rom, a.foes)
	elif a.command == "case":
		run_case(a.rom, a.name, a.out)
	else:
		for name in [k for k in CASES if not k.startswith(a.cases)]:
			del CASES[name]
		record(a.rom, a.out)


if __name__ == "__main__":
	main()
