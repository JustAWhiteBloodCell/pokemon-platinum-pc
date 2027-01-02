#!/usr/bin/env python3
"""Whole turns of the game's battles, recorded for the engine to replay (docs/re/battle.md, "The engine's turn").

	battle_turns.py record ROM [--out FILE] [--cases PREFIX]   play every case (or those named PREFIX...) in the game;
	                                          write the start and each turn's end
	battle_turns.py compare ROM               record, then run the engine's battle_turn_test on the record (built first by
	                                          tools/check.py), which plays each turn from the same start and seed

	battle_turns.py ball ROM                  a ball at a foe away with a two-turn move is refused (through run.sh)

The cases are in battle_cases_acts.py, battle_cases_moves.py, battle_cases_abilities.py, battle_cases_ai.py, battle_cases_hazards.py,
battle_cases_barred.py, battle_cases_held.py, battle_cases_holds.py, battle_cases_immune.py, battle_cases_late.py, battle_cases_loud.py, battle_cases_taken.py, battle_cases_turns.py, battle_cases_walks.py and battle_cases_walls.py, and what those share is in battle_case.py. A new case goes in the table of its theme.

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

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, BATTLER_SIZE, BATTLERS, force_enemy, STATES  # noqa: E402
from nds import jobs, lcg_draws, Nds, ROOT  # noqa: E402
from battle_doubles import COUNTERS, growth, IVS, MOVE_EFFECTS, MOVES, party_match, PERSONALITY, PP  # noqa: E402
from battle_case import (ABILITY, BALLS, Case, CONDITION, DESTINY_BOUND, FLY, HEALS, HELD_ITEM, HP, led_state, LEVEL,  # noqa: E402
                         LONG, MAX_HP, PAIR, PAIR_HEALS, PAIRS, PLAYER_FASTER, player_move, SHADOW_FORCE, STATUS, SUBSTITUTE_HP, TRAINER, TWO, TYPES,
                         u16, WILD)
import battle_cases_moves  # noqa: E402
import battle_cases_abilities  # noqa: E402
import battle_cases_ai  # noqa: E402
import battle_cases_acts  # noqa: E402
import battle_cases_guard  # noqa: E402
import battle_cases_hazards  # noqa: E402
import battle_cases_held  # noqa: E402
import battle_cases_isles  # noqa: E402
import battle_cases_stark  # noqa: E402
import battle_cases_barred  # noqa: E402
import battle_cases_late  # noqa: E402
import battle_cases_loud  # noqa: E402
import battle_cases_holds  # noqa: E402
import battle_cases_walks  # noqa: E402
import battle_cases_immune  # noqa: E402
import battle_cases_walls  # noqa: E402
import battle_cases_taken  # noqa: E402
import battle_cases_turns  # noqa: E402

CASES: dict[str, Case] = {}
for table in (battle_cases_acts, battle_cases_moves, battle_cases_abilities, battle_cases_ai, battle_cases_barred, battle_cases_guard, battle_cases_hazards, battle_cases_held, battle_cases_holds, battle_cases_immune, battle_cases_isles, battle_cases_late, battle_cases_loud, battle_cases_stark, battle_cases_taken, battle_cases_turns, battle_cases_walks,
              battle_cases_walls):
	if twice := CASES.keys() & table.CASES.keys():
		sys.exit(f"battle_turns: a case name in two tables: {sorted(twice)}")
	CASES.update(table.CASES)

WORK = ROOT / ".harness" / "work"
HERE = Path(__file__).resolve().parent

# The draws that open a choice: a wild one's, a trainer's, and the trainer's switch-out test before it (battle.md).
CHOICE_LRS = {0x02260E1B, 0x0221FC97, 0x0221FE13, 0x0222384D, 0x022238DB, 0x02223A55, 0x02223AE5, 0x02223CA7, 0x02223BC1, 0x02223DD3, 0x02224023}
CRIT_LR = 0x0225AF91
FALL_TO_PARTY = 1200   # frames from the HP of who came in going to 0 until the party screen takes a touch
TIE_LR = 0x022535C7                   # the turn order's draw between two as fast returns here (battle-moves.md, The order test at equal speeds)
OPENING_LR = 0x0224C6D5               # the turn's four opening draws return here (battle.md, A whole turn)

# The speeds the last compare stored, a word per battler (battle-moves.md, Gyro Ball).
COMPARED = BATTLERS - 0x2D40 + 0x21F0
FREE_ASKED = 1500   # frames after a trainer's faint until the question to switch stands
# Each side's word, 4 bytes, and the layers' word, 8 (battle-moves-3.md, Stealth Rock; Toxic Spikes).
SIDE_WORDS, LAYER_WORDS = BATTLERS - 0x2D40 + 0x1BC, BATTLERS - 0x2D40 + 0x1C8
ROCKS_LIE, SPIKES_LIE, LAYERS_SHIFT = 0x80, 0x400, 2
PLAIN_SPIKES_LIE = 0x4   # Spikes, whose layers are the word's low two bits
TRAINER_ITEMS = 0x39C   # in the AI's work area: the trainer's four bag items (u16), the first trainer's
TRAINER_SIZE = 0x3CD    # and its party's size as the battle began, which opens the later slots
FLAGS_STORED = 0x0221FCDA             # the instruction after the trainer choice stores its flags word
AI_FLAGS_AT = (BATTLE_RNG - 0x2448 + 0x30, 0x360)   # pointer to the AI's work area, and the flags word in it
RUN_BUTTON = (128, 178)   # the bottom screen's Run, as touched
BAG_BALLS = 0x0227E7E0 + 0x6BC    # the bag's ball pocket in RAM (saves.md); the battle copies the bag as it begins

# The bottom screen's Bag, its ball pocket, each ball's place by item (Master 1 to Poké 4) and Use, as touched.
BAG_BUTTON, BALL_POCKET, USE_BUTTON = (40, 175), (190, 50), (110, 172)
BALL_AT = {4: (64, 30), 3: (190, 30), 2: (64, 80), 1: (190, 80)}
BAG_MEDICINE = 0x0227E7E0 + 0x51C

# The HP/PP pocket, each healing item's place (Potion, Super, Hyper and Max Potion, Full Restore) and the first member.
HEAL_POCKET, FIRST_MEMBER = (64, 50), (64, 40)
FIGHT_BUTTON, FIRST_MOVE = (128, 90), (64, 40)
HEAL_AT = {17: (64, 30), 26: (190, 30), 25: (64, 80), 24: (190, 80), 23: (64, 125)}
SHAKE_LR = 0x0224A939
PARTY = 0x0227E250            # party entry 0 in RAM, in the save's layout; the count is the word before it
POKEMON_BUTTON, SECOND_MEMBER, SHIFT_BUTTON, NEXT_BUTTON = (215, 175), (190, 40), (128, 90), (128, 60)
SWITCH_BUTTON = (128, 50)  # "Switch Pokémon", above it
KEEP_BUTTON = (128, 140)   # "Keep battling", under the question to switch before the trainer's next
TERRAIN = BATTLE_RNG - 0x2448 + 0x2400   # the battle's terrain word (battle-moves.md, Camouflage)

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


def set_hp(n: Nds, hp: int, max_hp: int, status: int | None = None) -> None:
	"""Party member 0's HP, maximum HP and status if given, in its battler and in every copy of its entry (the bag reads a copy)."""
	if status is not None:
		n.w32(BATTLERS + STATUS, status)
	n.write(BATTLERS + HP, u16(hp))
	n.write(BATTLERS + MAX_HP, u16(max_hp))
	for at in party_copies(n):
		pid = n.u32(at)
		values = crypt(list(struct.unpack_from("<50H", n.read(at + 0x88, 100))), pid)
		values[3], values[4] = hp, max_hp   # +6 and +8 of the battle values (saves.md, Party entry)
		if status is not None:
			values[0], values[1] = status & 0xFFFF, status >> 16
		n.write(at + 0x88, struct.pack("<50H", *crypt(values, pid)))


def set_trainer_hp(n: Nds, parties: tuple | list = TRAINER_PARTIES, status: bool = False) -> None:
	"""The trainer's first entry takes its battler's HP and maximum HP, and its `status`: an item's heal reads the entry."""
	hp, max_hp = n.u16(BATTLERS + BATTLER_SIZE + HP), n.u16(BATTLERS + BATTLER_SIZE + MAX_HP)
	for at in parties:
		pid = n.u32(at)
		values = crypt(list(struct.unpack_from("<50H", n.read(at + 0x88, 100))), pid)
		values[3], values[4] = hp, max_hp
		if status:
			values[0] = n.u16(BATTLERS + BATTLER_SIZE + STATUS)
		n.write(at + 0x88, struct.pack("<50H", *crypt(values, pid)))


def battler_line(n: Nds, i: int) -> str:
	b = n.read(BATTLERS + BATTLER_SIZE * i, BATTLER_SIZE)
	w = lambda o: b[o] | b[o + 1] << 8
	fields = [w(0), b[TYPES], b[TYPES + 1], b[LEVEL], *(w(0x02 + 2 * k) for k in range(5)), w(HP), w(MAX_HP),
	          *(w(0x0C + 2 * k) for k in range(4)), *b[0x2C:0x30], *b[0x18:0x20], b[ABILITY]]
	return " ".join(str(v) for v in fields)


CLOSING_WAIT = 3000   # frames a `closing` case waits at most for the battle's memory to be freed
CLAW_DRAWS = BATTLERS + 0x3CC   # a draw a battler from the last turn's opening (battle-moves.md, Held items)
QUICK_CLAW = u16(217)
SMOKE_BALL = 228   # its holder gets away all the same
HELD = 0x04000000  # in the condition word: held by Mean Look (battle-moves.md, Mean Look)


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


def run_case(rom: str, name: str, out: Path) -> None:
	case = CASES[name]
	n = Nds(rom, jit=False)
	n.load(STATES / case.state)
	if case.foe_hp:
		n.write(BATTLERS + BATTLER_SIZE + HP, u16(case.foe_hp[0]))
		n.write(BATTLERS + BATTLER_SIZE + MAX_HP, u16(case.foe_hp[1]))
		if len(case.foe_hp) > 2:
			n.w32(BATTLERS + BATTLER_SIZE + STATUS, case.foe_hp[2])
		set_trainer_hp(n, trainer_parties(n) if case.state in PAIRS else TRAINER_PARTIES, len(case.foe_hp) > 2)
	member = fighter(n, 1 if case.switch == "enemy" else 0)   # member 1 is a copy of member 0 as the battle began
	# What the trainer's reserves are copies of, where `member` is the player's.
	other = fighter(n, 1) if case.reserves and case.switch != "enemy" else ""
	if case.switch == "enemy" or case.reserves:
		parties = trainer_parties(n) if case.state in PAIRS else TRAINER_PARTIES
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
			for k, member_of in enumerate(case.mine, 1):
				n.write(a + ENTRY * k, edited(first, *member_of))
			n.write(a - 4, bytes([1 + len(case.mine)]))
	for (who, offset), data in case.edits.items():
		n.write(BATTLERS + BATTLER_SIZE * who + offset, data)
	# The player's moves and PP into its party entry too: a level-up rebuilds the battler from the entry.
	if any(who == 0 and offset in (MOVES, PP) for who, offset in case.edits):
		party_match(n, 0)
	if case.items:
		set_trainer_hp(n, trainer_parties(n) if case.state in PAIRS else TRAINER_PARTIES)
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
	for side, rocks, layers, *plain in case.hazards:
		spikes = plain[0] if plain else 0
		n.w32(SIDE_WORDS + 4 * side, n.u32(SIDE_WORDS + 4 * side) | ROCKS_LIE * rocks | SPIKES_LIE * (layers > 0) | PLAIN_SPIKES_LIE * (spikes > 0))
		n.w32(LAYER_WORDS + 8 * side, n.u32(LAYER_WORDS + 8 * side) | layers << LAYERS_SHIFT | spikes)
		lines.append(f"hazards {side} {int(rocks)} {layers}")
		if spikes:
			lines.append(f"spikes {side} {spikes}")
	if case.compared:
		lines.append("compared " + " ".join(str(n.u32(COMPARED + 4 * i)) for i in (0, 1)))
	if any(offset == SUBSTITUTE_HP for _, offset in case.edits):
		lines.append("substitute " + " ".join(str(n.u16(BATTLERS + BATTLER_SIZE * i + SUBSTITUTE_HP)) for i in (0, 1)))
	if any(offset == HELD_ITEM for _, offset in case.edits):
		lines.append("held " + " ".join(str(n.u16(BATTLERS + BATTLER_SIZE * i + HELD_ITEM)) for i in (0, 1)))
	if any(value == QUICK_CLAW for (_, offset), value in case.edits.items() if offset == HELD_ITEM):
		lines.append("claw " + " ".join(str(n.u16(CLAW_DRAWS + 2 * i)) for i in (0, 1)))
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
		for species, moves, *ability in case.mine:
			fields = (species, *moves, *[0] * (4 - len(moves)), mine, *ability)
			lines.append("mine " + " ".join(str(v) for v in fields))
	turns: list[str] = []
	flags: list[int] = []
	crits = [0]
	# A hidden foe is not asked: no draw opens its next choice, so the case starts inside it.
	state = {"rng": case.seed, "in_choice": case.hidden, "first": None, "drawn": n.frame, "lines": "", "before": case.seed, "last": 0}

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
			# A turn with no choice draw before it (a foe between two turns of a move): it starts at its opening draws, or
			# at the order's draw just before them where both are as fast.
			start = state["before"] if state["last"] == TIE_LR else state["rng"]
			turns.append(f"turn {start:08x} {state['first']} {fighter(n, 0)} {fighter(n, 1)}")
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
		state["before"], state["last"] = state["rng"], lr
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
	switched = sent = stood = False   # stood: who came in was seen standing, before its own fall
	fell = 0   # the frame of that fall, which draws nothing after a faint
	coming = [False]
	both_down = False   # the trainer's next one comes in with the player's: the turn goes on until both stand
	lead = n.u16(BATTLERS)
	baton_pp = n.read(BATTLERS + 0x2C, 1)[0]
	# No party screen comes after a U-turn that ends a wild battle (battle-moves.md, U-turn).
	asked_now = lambda: state["in_choice"] or (case.unasked and not turns and state["first"] is None and not state.get("began"))
	passed = lambda: case.switch in ("baton", "wish") and n.read(BATTLERS + 0x2C, 1)[0] != baton_pp \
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
			if not (asked_now() and n.frame - state["drawn"] >= 240):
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
		menu = 240 if case.state in PAIRS else 60   # frames from the choice's draw until the menu takes a touch
		if case.switch == "turn1" and not switched and asked_now() and n.frame - state["drawn"] >= menu:
			before = (pp(0), pp(1))
			touches(POKEMON_BUTTON, SECOND_MEMBER, SHIFT_BUTTON)
			switched = True
			if case.hidden:
				state["first"] = 1   # only the foe moves, and the members' PP differ after the turn before
		waited = n.frame - state["drawn"] >= case.send_after
		stood = stood or (switched and hp(0) > 0)
		fell = n.frame if stood and hp(0) > 0 else fell
		if case.then and stood and not sent and hp(0) == 0 and waited and n.frame - fell >= FALL_TO_PARTY and not state["in_choice"]:
			touches(NEXT_BUTTON, case.then, SHIFT_BUTTON)
			sent = True
			continue
		if case.switch == "faint" and not switched and ended is not None and hp(0) == 0 and waited:
			touches(NEXT_BUTTON, SECOND_MEMBER, SHIFT_BUTTON)
			switched, ended, both_down = True, None, hp(1) == 0 and bool(case.reserves)
			continue
		switched = switched or passed() and n.u16(BATTLERS) != lead
		if passed() and not switched and not state["in_choice"] and n.frame - state["drawn"] >= 240:
			touches(SECOND_MEMBER, SHIFT_BUTTON)   # the party screen waits, with no draw
			switched = n.u16(BATTLERS) != lead
			continue
		if case.switch == "free" and not switched and state.get("felled") and n.frame - state["drawn"] >= FREE_ASKED:
			touches(SWITCH_BUTTON, SECOND_MEMBER, SHIFT_BUTTON)
			switched = True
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
				waits = waits or bool(case.then and switched and not sent and hp(0) == 0)   # A would pick the fallen one
				waits = waits or (case.switch == "free" and state["felled"] and not switched)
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
			if case.switch in ("baton", "free") and case.reserves and hp(0) > 0:
				continue   # the trainer's next comes in by itself
			if case.switch == "wish" and hp(1) > 0 and (not switched or hp(0) > 0):
				continue   # the player's user falls and its next comes in within the turn
			both_down = both_down and (hp(0) == 0 or hp(1) == 0)
			if ended is None and (case.then is None or (case.switch == "faint" and not switched)) and not both_down and (hp(0) == 0 or hp(1) == 0):
				ended = n.frame
				bonded = any(hp(i) == 0 and n.u32(BATTLERS + BATTLER_SIZE * i + CONDITION) & DESTINY_BOUND
				             for i in (0, 1))
			if case.switch == "turn1" and not switched and state["in_choice"]:
				break
		quiet = 1800 if case.switch not in ("enemy", "wish") and case.send_after <= 1000 and not case.reserves else 4000
		if (not case.run and case.then is None and state["first"] is not None and hp(0) > 0 and hp(1) > 0
		        and n.frame - state["drawn"] >= quiet):
			# A move ended the battle with no faint (Roar at a wild Pokemon): nothing draws again; it is
			# recorded as a run's end (battle-moves.md, Roar and Whirlwind).
			turns.append(f"turn {state['rng']:08x} 2 {state['lines']}")
			break
		# A battle left clears a hidden foe's lock, which is no move of its own.
		if case.run and (state["first"] is None or case.hidden) and n.frame - state["drawn"] >= 900:   # nothing draws again
			# Away (2), or held by Mean Look (-1): the game says it cannot escape and asks again, the enemy's choice
			# already drawn and no turn played (battle-moves.md, Mean Look).
			held = n.u32(BATTLERS + CONDITION) & HELD and case.edits.get((0, HELD_ITEM)) != u16(SMOKE_BALL)
			turns.append(f"turn {state['rng']:08x} {-1 if held else 2} {state['lines']}")
			break
		if case.switch == "turn1" and ended is not None and hp(0) > 0 and hp(1) > 0:
			ended = None   # one felled as it left (Pursuit): the member chosen came in, and the turn goes on
		waited = n.frame - ended if ended is not None else 0
		if case.closing and ended is not None and (hp(0) > 0 or hp(1) == 0):
			# The foe fell, alone or with the player's last: the record is the last frame before the battle's memory is
			# freed, the experience and the closing draws made by then, however long the messages before them (a touch's status).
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
	kind = "trainer" if case.state in (TRAINER, *PAIRS) or case.state.startswith("led-") else "wild"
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


def make_pair(rom: str, held: dict | None = None, heals: bool = False) -> None:
	"""pair-trainer-interp.dst, with `heals` pair-heals-interp.dst, or with `held` (abilities by battler) led_state(held): grass-jit.dst's party entry 0,
	twice, in script_commands.py's house state, then PAIR_TRAINER's battle, 5 frames before its first choice."""
	from script_commands import patched, words  # noqa: E402
	# In a process of its own: the house state does not load after another save's in one process.
	with multiprocessing.get_context("fork").Pool(1) as pool:
		entry = pool.apply(lead_entry, (rom,))
	n = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")

	def party(m: Nds) -> None:
		m.write(PARTY, entry * 2)
		m.write(PARTY - 4, bytes([2]))
		if heals:   # the battle copies the bag as it begins
			m.write(BAG_MEDICINE, b"".join(u16(item) + u16(30) for item in HEAL_AT))

	def start() -> None:
		patched(n, words(229, PAIR_TRAINER, 0, 2), before=party)
		n.run(2)
		for b, ability in (held or {}).items():
			n.write(BATTLERS + BATTLER_SIZE * b + ABILITY, bytes([ability]))
		n.w32(BATTLE_RNG, 0x12345678)

	start()
	seen: list[int] = []
	n.hook("write", BATTLE_RNG, lambda a, s: seen.append(n.frame) if n.register("r14") in CHOICE_LRS else None, size=4)
	first = n.frame
	while not seen and n.frame < first + 9000:
		n.run(1)
	n.hook("write", BATTLE_RNG, None, size=4)
	if not seen:
		raise SystemExit("the trainer's battle made no choice")
	taken = seen[0] - first
	start()
	n.run(taken - 5)
	name = led_state(held) if held else PAIR_HEALS if heals else PAIR
	n.save(STATES / name)
	print(f"wrote {STATES / name}", [battler_line(n, b) for b in (0, 1)] if held else "")
	n.close()


# The same while the foe is hidden (battle-moves-2.md, What misses a hidden battler), but for the ball, which the bag
# refuses (refused_ball).
AWAY = 0x20000000 | 0x40 | 0x80 | 0x40000   # the marks of Shadow Force, Fly and Bounce, Dig and Dive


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


def in_a_process(rom: str, held: dict | None, heals: bool = False) -> int:
	"""make_pair in a process of its own: a second state in one ends in a crash."""
	child = multiprocessing.get_context("fork").Process(target=make_pair, args=(rom, held, heals))
	child.start()
	child.join()
	return child.exitcode or 0


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("command", choices=["record", "compare", "case", "state", "led", "bag", "ball"])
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
		return in_a_process(a.rom, None, True)
	if a.command == "bag":
		return in_a_process(a.rom, None, True)
	if a.command == "led":
		for held in battle_cases_abilities.LED:   # a process each: a second state in one ends in a crash
			if in_a_process(a.rom, held) or not (STATES / led_state(held)).exists():
				return 1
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
