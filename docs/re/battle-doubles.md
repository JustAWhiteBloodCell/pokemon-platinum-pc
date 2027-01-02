# Battles: double and multi battles

Double and multi battles, as measured. The battle states, the battler layout, the generator and the terms are
in [battle.md](battle.md); the move effects are in [battle-moves.md](battle-moves.md).

## Double battles

**The runs.** `tools/harness/battle_doubles.py`:

1. `state ROM`: from the house state, copy `two-wild-interp.dst`'s party of two Turtwigs (387, level 6) into the save
   in RAM, start trainer 368 (battle kind 2, AI flags 1: flag 0 alone; trainers.md) with command 229, and save
   `doubles-trainer-interp.dst` five frames before the first draw of the first enemy choice. The trainer's Magnemite
   (81) and Ralts (280) are level 6 too.
2. `record ROM`: play 80 cases from that state: interpreter, the battle generator pinned, a write hook on it reading
   `r14`, exec hooks on the three callers of the passes below. Press A every second, and touch Magnemite's box once
   Ralts is down (the target menu's cursor rests on the empty box, where A does nothing).

| Cases | Moves |
|---|---|
| 4 | the moves as they come (the natural cases) |
| 8 | the enemies' set to Tackle and Growl (Magnemite) and Tackle and Leer (Ralts); the players' to Tackle in both slots |
| 4 of those | as the 8, with every battler at 200 HP |
| 24 more | the battle's end and the stat-stage moves |
| 6 | a replacement (below) |
| then | the Quick Attack, paralysis, confusion, drain, flinch, sure, burn, poison, stomp, swift, wrap, drop, bide and other cases (their sections) |

- 1454 turns compared, the natural cases not.
- The players aim at Ralts (battler 3), or Magnemite once Ralts is down.
- A level-up rebuilds a player battler's moves and HP from its party entry, so `record` copies the case's moves, PP
  and HP (within the entry's maximum) into the battle's copy of the party too.

**Battlers.** Four records at the same stride, 0xC0 from 0x022C5754. `confirmed`: species 387, 81, 387 and 280 read
there, and every HP, PP and stage change below lands on them.

| Battler | Side |
|---|---|
| 0, 2 | the player's |
| 1, 3 | the trainer's |

- Battler b's foes are b XOR 1 and b XOR 3.
- The trainer has no third Pokémon: a battler that faints stays down, and the battle goes on three against two.

**A whole turn.** In every recorded turn (`confirmed`, 107 turns), the battle generator draws in this order:

1. Battler 1's choice, then battler 3's, each standing one (The AI, below).
2. A sort by speed (below). Its order is the turn's order.
3. Four draws from 0x0224C6D5, three battlers standing or four.
4. For each of the four places in the turn's order: a sort, then that battler's move. A battler down by then makes no
   move and draws only the move's closing pass (from 0x02250618, below). Its place:
   - down as the turn began: at the end of the order;
   - fell during the turn: keeps its place.
5. A sort, the end-of-turn effects (Future Sight's accuracy draw), a sort, the closing pass from 0x0224BAAE, and a
   sort.

**Sorting by speed.** From the list 0, 1, 2, 3, every pair of places i < j in turn (the same pair can be compared
twice, as the list changes):

| Pair | Result | Confidence |
|---|---|---|
| the later is faster, or the earlier is down | the later battler goes before the earlier | as below the table |
| both stand at the same speed | one draw from 0x022535C7; the later goes first on an odd draw | as below the table |
| one down, one standing | no tie draw | as below the table |
| two down at the same speed | draw as two standing do | `confirmed` for battlers 0 and 3, both at speed 9, in the 41 compared turns that began with one down on each side |
| two down | ordered by speed at all | `guess` |

`confirmed`: with speeds 9, 10, 9 and 9 every sort drew three times, and once Ralts was down once; the rule gives the
order and the draws of all 83 turns the engine's replay below compares.

A paralysed battler's speed is quartered in the sort (`likely`: a paralysed Turtwig, status 0x40 at battler +0x6C,
moved last and its tie draws stopped).

**The opening.** From the battle's start to the first choice, in a double battle against one trainer, against two single
trainers and beside a partner alike, and in a single battle:

1. The generator is seeded and four draws follow, as the battle is set up (battle.md, The battle's start); one run of each
   kind.
2. A sort by speed.
3. The ability pass (Passes), where Trace copies.
4. What each lead's ability does as it comes in ([battle.md](battle.md), Abilities), from the fastest battler: Intimidate
   lowers both foes' Attack, and of two weathers the slower lead's stays. Tied leads go in the first sort's order.
5. A sort by speed.

| Lead's ability | Draws in step 4 |
|---|---|
| Intimidate, a weather, Pressure, Mold Breaker, Anticipation | none |
| Forewarn, Frisk | battle.md, Forewarn and Frisk |

Hazards cannot lie yet. `confirmed` by `tools/harness/battle_openings.py`: 172 cases, 43 in each of
the four kinds of battle, with each ability above in a lead at either side, equal and unequal speeds, and Trace. All 172
come out as the game's: generator, stages, abilities and weather (`battle_doubles_test`, `PT_BATTLE_OPENINGS`). In 108 of
them, recorded twice, the draws are the same again.

| Without | Openings that would differ, by the record |
|---|---|
| the sorts' draws at equal speeds | 35 |
| Frisk's draw | 6 |
| Forewarn's draws for status moves and empty slots | 11 |

**Not measured:** the order of two leads whose abilities draw; leads with other abilities.

**Priority**: the sort after the choices, which gives the turn's order, puts a standing battler with a higher priority
first and draws a tie only between equal priorities; the other sorts are by speed alone (`confirmed`: the quick cases,
both player battlers with Quick Attack, 48 turns the same, generator and all). With Quick Attack beside Tackle,
Ralts' choices follow Flag 7 and Quick Attack (below).

**Passes.** A pass from 0x0225B88F is Trace's pick of a foe to copy, made for every battler whether it has Trace or
not. A battler, standing or down, draws once when both its foes stand and neither has Trace, Forecast or Multitype
(abilities 36, 59 and 121; `confirmed` by the trace cases, [battle.md](battle.md), Trace, which has what a holder does).

| Battlers down | Trace passes |
|---|---|
| none | 4 |
| one | 2 |
| one on each side, or both of one side | 0 |

In a single battle the one foe is both, so 2 with both up. The single-battle records draw none once a battler is
down, where the rule gives 1 (why is not known).

After a move:

| Result | Passes |
|---|---|
| each target hit | one from 0x0224FFA2 for each, then one from 0x02250618 |
| a miss | only the one from 0x02250618 |

`confirmed` in every recorded turn, each pass marked by its caller: 2516 double and 147 multi turns, with battler 0,
battler 3, battlers 2 and 3, and 0 and 3 down.

**Moves.** Moves at one foe or at both foes:

| Move | Draws | Confidence |
|---|---|---|
| a damaging move at one foe | as in a single battle: critical hit, random factor, accuracy | |
| the same, its target down | one draw from 0x0225705B first, and the move goes to the foe still standing; with one foe standing the draw decides nothing that can be seen | `confirmed`, 5 times |
| Growl and Leer (target field 0x04, both foes) | accuracy once for each standing foe, in the order of the sort before the move; a pass after each hit and one at the end; one PP | `confirmed`, 18 targets in the compared turns |

**Stat-stage moves** (Stat-stage moves) draw the same way at their targets:

| Move | Draws |
|---|---|
| aimed at one foe: Metal Sound | accuracy at it (with the retarget when it is down), a pass if it lands and one at the end |
| on the user: Withdraw | no accuracy; a pass and one at the end |

At the limit the stage stays and the draws are the same. `confirmed`: the metal and guard cases below, Withdraw to 12
and 20 turns past it, and Ralts' Withdraw.

**Spread moves.** A damaging move aimed at both foes (target field 0x04, Swift):

- hits each standing foe in the order of the sort before the move;
- each hit has its own critical-hit and random-factor draws (and accuracy, for a move that has it);
- a pass after each hit and one at the end;
- its damage is 3/4 of the base, after a burn's half and before the 2 is added, while the target's partner stands at
  that hit.

`confirmed`: `battle_doubles.py`'s swift cases, Swift for both player battlers and for the foes beside Tackle, 12
cases, 60 of 60 turns the same, the foes' Swift under flag 7 too.

**Discharge.** A move aimed at every battler but the user (0x08: Discharge, Earthquake, Surf):

- hits each standing one in the same order, the user's ally included, with the same draws per target (for
  Discharge, its 30% paralysis chance last);
- a battler that fell earlier in the move is skipped;
- its 3/4 applies at a hit while at least 2 battlers other than the target stand, the user counted, so with the ally
  and one foe down the last foe takes full damage.

Flag 7 adds a term for Discharge (move 435 only) after its strongest-move step, with no draw, from the AI's partner.
The first that holds:

1. Motor Drive or Volt Absorb: +3.
2. A Water or Flying type: -10.
3. A Ground type: +3.
4. Otherwise: -3.

`confirmed`: `battle_doubles.py`'s discharge cases, 24 cases, 102 of 102 turns the same. Ralts' ability was made Run
Away in every case.

- Both player battlers' Discharge against the foes with Tackle and Growl or Leer.
- The foes' Discharge beside Tackle, with Ralts as it is (-3) or made Water (-10 for Magnemite's Discharge).
- The players' Discharge at foes of 8 HP, so a foe falls mid-move.

The order, the 3/4 rule and the partner term are the explainer's reading (`likely`), which these cases agree with.
Surf is the same (below); Earthquake is `likely` so: no case that replays used it.

**Surf.** As Discharge, with no draw of its own after the damage's: every other battler standing is hit, the user's
partner too, at 3/4. `confirmed` by the ground-surf cases, the player's Surf and the foes', 6 cases, 30 of 30 turns the
same.

Flag 7's term for it, from the AI's partner, with no draw. The first that holds:

1. Dry Skin or Water Absorb: +3.
2. A Ground or Fire type: -10.
3. Otherwise: -3.

`confirmed` by `battle_doubles.py`'s surf cases, foe 1 with Tackle and Surf beside a partner with Water
Absorb, Dry Skin, a Fire type, a Ground type or none of these: 15 cases, 75 of 75 turns the same.

Refused:

- A spread move with a status chance at a target with Synchronize, the ally included. In earlier runs with Ralts' own
  ability, its Synchronize passed paralysis back to the user in two turns and not in two others (in both, the user's
  ally was already paralysed). That is open.
- An Electric move at Volt Absorb or Motor Drive, in the battle and in the AI.
- Flag 7's Discharge with no partner standing.

**PP**: the players picked their Tackle in slot 1 (with a touch on the move menu), and the game took the PP from slot
0 every time: the PP comes off the first slot holding the move (`confirmed` in every such turn; with two different
moves the two are the same slot).

**Other moves at one foe** play as in a single battle, with the retarget:

| Move | Draws |
|---|---|
| Hypnosis (sleep), Supersonic (confusion), Thunder Wave | accuracy, then the status's own draws; a pass when the status takes and one at the end |
| Night Shade (the user's level) | accuracy; a pass after the hit and one at the end |
| Fury Attack (multi-hit) | its count, then each strike's critical-hit and random-factor draws (accuracy at the first); a pass after each strike and one at the end |

A sleeping battler counts down and passes once, as a flinch.

`confirmed`: `battle_doubles.py`'s other cases, Hypnosis, Fury Attack, Supersonic and Night Shade for the player
battlers against the foes with Tackle and Growl or Leer, and Supersonic for Magnemite beside Tackle (flags 0x81), 18
cases, 90 of 90 turns the same, 17 turns asleep, 70 strikes.

**Each foe's flags.**

| Foe | Scores with |
|---|---|
| the first (battler 1) | the trainer's flags, and the double battle's flag 7 |
| the second (battler 3) | none of the trainer's flags; the double battle's flag 7 only |

- The explainer reads the flags as taken from a word per battler (battle + 0xB8 + 0x34 × battler), which a
  one-trainer double fills for battler 1 alone (`likely` for the address).
- `confirmed`: Ralts (battler 3) with Hypnosis beside Tackle or Night Shade and Magnemite with Thunder Wave
  (other-foes cases, both records, 180 turns). With battler 3 under flag 7 alone every turn is the game's, among them
  two where Ralts chose Hypnosis at a battler with a status, which flag 0 would take 10 from. With battler 1 under
  flag 7 alone too, 10 turns differ. The 1454 turns before keep matching.
- A target whose best move scores below 0 is refused: the explainer reads each target's best as an unsigned byte, so
  such a target would win.

**The AI.** Each enemy's choice draws:

1. One value from 0x0225705B, four from 0x0221FC97.
2. For each other standing battler in index order, four values from 0x0221FC97, then:
   - for a foe: the flag scripts' chance draws (here flag 7's from 0x022201A9: the double battle adds flag 7, bit
     0x80, to the trainer's flags) and the move tie-break from 0x0221FF5D among the slots with the highest score;
   - for the ally: the tie-break only.
3. One tie-break from 0x0221FFE9 among the foes with the highest best score, in index order. The move is that foe's
   best slot.

The scores are those of a single battle (battle.md, The enemy's choice), against that foe.

`confirmed`: from each turn's pinned generator this predicts every enemy choice, slot and target, of the 83 turns of
the cases with set moves (a Python model over the records, then the engine below). With the ally a candidate at a
score of 100 it mispredicts 17 turns.

The ally is a candidate only with a best of 100 or more, which among the moves played only Helping Hand and
Acupressure reach (battle-moves.md, Helping Hand; battle-moves-3.md, Acupressure). Flag 7 gives every other
move -30 at the ally.

**Stat-stage moves in the AI.** With Metal Sound (effect 62) beside Tackle:

- Flag 7 draws only for the strongest damaging move, as with Growl: the status move gets no chance draw (`confirmed`,
  9 picks of Metal Sound and every other choice of the metal cases).
- Flag 0 takes 10 from it once the target's special defence is at 0, as in a single battle (seen once).
- Flag 7 with no damaging move has no rule of its own: each move goes through the list as ever. `confirmed` by the quiet cases, raises and drops
  alone for both foes or for one beside a partner with Tackle: 16 cases, 96 of 96 turns the same.

**Flag 7 and Quick Attack.** The explainer reads flag 7's strongest-move step (AI command 105, 0x02222648; its answer
in `~/pt-explainer/out/ai-flag7-effect103.txt`) as: a move whose estimate is at least that of each of the attacker's
moves and, in a double battle, each of its partner's, gets +1 on a chance draw; a failed draw goes on to a
super-effective chance.

| Move's effect | +1 when the draw's low byte is |
|---|---|
| 103 | 50 or more |
| 7 | none |
| any other | 128 or more |

- Flag 1 adds 2 more to the knock-out bonus of a move of effect 103 (+6).
- The engine plays this, with the partner's moves counted while it stands.
- `confirmed`: the quick-ai cases, Ralts with Tackle and Quick Attack beside Magnemite, 100 turns the same, 200 enemy
  choices; and `battle_turns.py`'s quick-ko cases, the trainer's Mega Punch (80) and Quick Attack both knocking the
  player out at 1 HP: Quick Attack chosen 4 times of 4, as only the +6 predicts.
- That a partner's stronger move takes the bonus away is `likely` (not set up).
- A move of its own without PP counts too, though the AI cannot choose it: Magnemite with Knock Off twice and a Thunder
  Shock at 0 PP makes no bonus draw, nor does Ralts beside it. `confirmed` by the `taken-won-coin-lost` cases, 3 of 3
  turns the same; with that move not counted, 1 of 3. Whether it counts for flag 1's "less than the best" in a single
  battle is not measured.

**Flag 7 and resisted moves.** Before the strongest-move step, flag 7 reads the move's effectiveness on the target as
40 × the chart's factors.

| Value | Step | Confidence |
|---|---|---|
| 20 (a half) | a chance draw takes 1 off when its low byte is 64 or more, unless the estimate knocks the target out or the target's ally is at 0% of its HP | `confirmed` with both foes standing: the doubles para-foes cases, Thunder Shock (Electric) against the Turtwigs (Grass), 60 turns, 120 enemy choices the same |
| 10 (a quarter) | the same draw takes 2 off | `confirmed`: `battle_doubles.py`'s quarter cases, Tackle at a Rock and Steel player, 12 cases, 72 of 72 turns the same |

- 0% of its HP: HP × 100 / maximum, rounded down (AI command 7 with battler selector 2, as the explainer reads it).
  The ally at 0% is `likely` (no case has a fallen player battler then).
- The explainer reads a super-effective chance after the strongest-move step when it gave nothing (not the
  strongest, or its draw failed):

| Value | +1 when the draw's low byte is | Confidence |
|---|---|---|
| 80 (double) | 100 or more | `confirmed`: the doubles burn-foes cases, Ember (Fire) against the Turtwigs, 30 turns, 60 enemy choices the same |
| 160 (four times) | 64 or more | `likely` |

**The ROM's trainers.** `battle_doubles_test` (with PT_ROM) lists, for each of the 28 trainers of battle kind 2, the
moves a double battle does not play and the AI's refusals on its first choice, from the speeds the opening sorts
store.

- All 28 have none.
- The last to play was 687, whose Gravity needed flag 7's block (see battle-moves.md, Gravity).

`tests/play_test.cpp` (doublesThrough) plays trainer 112's battle from a script's request through `apps::Game`, as
pt_play does. Synthetic members and a pinned seed: the game's own run of it is not compared.

| Part | Value |
|---|---|
| Foes | three level 30 Turtwigs, the first at 1 HP |
| Result | a win in 3 turns |
| Replacement | the third Turtwig sent in for the first |
| Afterwards | the result given to the scripts |

**The end.**

| Rule | Cases | Confidence |
|---|---|---|
| A battler that faints has its stat stages set back to 6 | the record shows its stages neutral at the turn's end, in the win, loss and one-each cases | `confirmed` |
| When both battlers of a side are down the battle ends after that move and nobody else moves | the win and loss cases: each foe at 8 HP and defence 5, or each foe's attack at 60 and the players at 12 HP | |
| Turns with one battler down on each side play by the rules above, with no passes while neither standing battler faces another | one-each: battlers 0 and 3 at 1 HP, Magnemite at 200 | |
| A battler that falls to poison or a burn at the turn's end faints there as one that falls to a move | the multi records (Multi battles), where the partner falls to poison: every such turn the same | `confirmed` |
| A strike of a multi-hit move that knocks its target out ends the strikes, with no pass after it, then the move's end pass | the multi records, where Stunky's Fury Swipes knocks a battler out: every such turn the same | `confirmed` |

**A side out at the turn's end.**

1. Each battler's own losses are checked one battler at a time, in the order of the turn's end.
2. The battle ends as soon as a side is out, and the losses still to come do not happen. So when both sides would
   fall to poison, the side that is out first loses.
3. Each foe that falls gives its experience there, before the end.
4. Nothing draws after the turn's end's first sort: no second sort, no pass, and nobody comes in.
5. A win pays the prize (both in a multi battle) and a loss costs money as after a hit.

| Case | Rule |
|---|---|
| Weather | not checked so: it hurts all four first, and with both sides out after it the battle is lost |
| Multi battle | the player's side is out as the player's own battler falls with no member left, the partner standing or not (Multi battles) |

`confirmed`: `battle_doubles.py`'s `out-` cases (poison) and `hailed-` cases (hail), each side at 10 of 300 HP and Growl
alone: the foes out, the player's side, or both, in a double battle and a multi battle, and the player's side against
two single trainers. The record keeps the money and the HP left in the party: 76 cases, 77 of 77 turns the same.

| Engine changed to | Turns the same |
|---|---|
| the losses going on past a side out | 59 |
| hail judged battler by battler | 62 |
| the second sort made | 1 |

- Not measured: the foes out against two single trainers.
- The engine plays a burn and sand as poison and hail (`likely`: the same steps).
- Perish Song ends a battle the same way ([below](#moves-that-play-as-in-a-single-battle)). The engine refuses this end by Future Sight; Leech Seed, a curse or a hold is refused for any faint
  in a double battle.

After a hit that ends the battle in the middle of a turn the game goes on drawing for a moment (seen in one `out-mixed`
case, a pass over the foes that began); what it draws is not measured, and the engine draws nothing there
(open-items.md, O285).

**A replacement.** `state --three ROM` saves `doubles-three-interp.dst` the same way with a third Turtwig, a copy of
the second, in the party (party count 3). In its replace cases battler 0 or 2 starts at 1 HP. Once it falls `record`:

1. stops pressing A (on the party screen A picks the fainted member);
2. waits for 600 frames with no draw;
3. touches the third member's panel and Shift.

The game asks for the member after the turn's first closing sort and its end-of-turn effects. Then it:

1. waits;
2. puts the member in;
3. makes the second closing sort, with the member in;
4. makes the turn's closing pass from 0x0224BAAE and its sort.

An earlier reading had the second sort and two more before the wait. The cases of one battler down have the same count of
draws either way; those of both down (below) tell the two apart.

The member's share of a foe's experience after that is as for any standing battler. `confirmed`: 6 replacements, and
every turn of the 6 cases the same in the engine's replay.

**Both down.** Both of the player's battlers may fall in one turn with members left. The game fills battler 0's place
first and battler 2's after it, never both at one time:

1. The party screen asks for the member at battler 0's place, before the turn's second closing sort, as for one alone.
2. That member comes in, and after it a foe's next one, if one fell too.
3. With another member left the party screen opens again, for battler 2's place, and that one comes in. With none left
   battler 2's place stays empty: the next turn asks only battler 0, and the foes aim at it alone.
4. The second closing sort, the pass and the last sort come once, after the last member.

`confirmed`: `battle_doubles.py`'s 42 `fell-` cases, one trainer with two Pokémon and two single trainers, with one
member left and with two: both down to one Swift, to two Tackles, or to poison at the turn's end, the last with a foe's
fall in the same turn too. 157 of 157 turns the same, and the lines and party screens of every case as above.

| Engine changed to | Turns the same |
|---|---|
| the second closing sort before the wait, with the two more of the earlier reading | 128 |
| the pass and both sorts after the first member already | 137 |
| battler 2's place first | 136 |

**A switch by choice.** The player's battler 0 or 2 changes for the third member in turn 1 of the 16 `pair-swap-` cases
(two single trainers with a third Turtwig; `quick` ones give a foe's lead Quick Attack).

1. The turn opens and sorts as any.
2. The switch comes before every move, one of priority 1 too, and before a faster foe's. It draws nothing of its own:
   the member takes the place.
3. The closing pass of an action follows (4 draws with all four standing).
4. The other three act by speed.

- A foe that aimed at the place hits the newcomer.
- The one that left keeps its HP.

`confirmed`: all 48 turns of the cases, 16 with a switch, come out the same (`battle_doubles_test` on the record of
`tools/harness/battle_doubles.py`).

| Engine changed to | Turns the same |
|---|---|
| the switch after the moves | 32 |
| one draw more | 31 |
| the foes' moves at the one that left | 34 |

**Both of the player's in one turn** (ten `pair-swap-both` cases: battler 0 the faster, battler 2 the faster, equal
speeds). The faster switches first, and of two equal ones either may, by the turn's own order. Each is followed by its
closing pass; then the foes act. No other draw. `confirmed`: the 30 turns come out the same, and who switches first in the
ten, by the battler the first pass names. With the switches in the order of their places
instead, 24 of the 30: the three with battler 2 the faster and three of equal speeds differ.

The engine (`TurnInput::swaps`, `comeIn`; `Choice::switchTo` in `sim::wild::chooseDouble`) refuses:

- a battler that is kept in, as the game does ([battle.md](battle.md), Kept in), or locked in a move, as not measured.

**Pursuit at a switch.** As a battler goes out, each foe that chose Pursuit and has yet to act strikes it, whomever it had
aimed at, battler 1 before battler 3 though slower: its PP, a critical-hit and a random-factor draw, double power, no accuracy draw.
Then the newcomer comes in, with the one closing pass of any switch. At its own place in the turn that foe has
only the pass of a battler that does not move. A foe asleep or frozen does not chase; one
paralysed, confused, burned or poisoned does, and Pressure on the one leaving costs 2 PP, as in a [single battle](battle-moves.md#pursuit).
Of two that go out in one turn, only the first is struck. One knocked out as it leaves is
replaced by the member chosen, with no other draw.

`confirmed` for who chases and for Pressure: `battle_doubles.py`'s `pair-swap-chase` cases, foe 1's Pursuit as battler 0 leaves in the first
turn, and in the second from behind a substitute: 36 cases, 111 of 112 turns the same. The other is a third turn of one case, where the
recorder's edits have left a battler with more HP than its maximum. That the substitute takes the hit is `likely`: the records do not hold
the HP of the one that left.

| Engine changed | Turns the same, of 112 |
|---|---|
| a sleeping or frozen foe chases | 99 |
| one with any status does not | 99 |
| a confused one does not | 107 |
| no more PP at Pressure | 107 |

**Kept in.** Beside a foe's Shadow Tag or Arena Trap the member's screen says that the Pokémon can't be switched out, and stays;
Magnet Pull lets one go that is not a Steel type. Seen by the pictures of `pair-trap-23`, `-71` (either foe) and `-42`, a
Grass type: `likely`, one run each. Who else is let go was recorded in single battles ([battle.md](battle.md), Kept in).

**What lies on the side.** The newcomer loses HP to Stealth Rock, or is poisoned by Toxic Spikes (badly by two layers), before that
pass, with no draw. In a single battle it is the same
([battle-moves-3.md](battle-moves-3.md#onto-what-lies-on-a-side)).

`likely`, one run each: `battle_doubles.py`'s 20 cases `pair-swap-pursuit`, `-rocks`, `-layer` and `-layers`, played again by the
engine, 68 of 68 turns the same. With a draw as one comes in onto Toxic Spikes, 64 of 68: the four cases with layers differ.

In a multi battle the partner's battler takes no choice.

**Experience.** When an enemy faints, each standing player battler gets its share at once, before the next move, as in
a single battle (battle.md, Experience, and Switching for the share):

    the foe's yield × its level / 7, split between them, × 3 / 2 for a trainer battle

Ralts (yield 70, level 6) gave each Turtwig 60 / 2 × 3 / 2 = 45, and Magnemite 57; both rose to level 7 as Ralts fell,
and a later Tackle on Magnemite did 2 HP instead of 1. `confirmed`: the experience read from the battle's copy of the
player's party at 0x022C9A48 as it was won, and the engine's replay below, levels and all.

Effort values are given as in a single battle (`likely`: the replay's battlers match, effort included, but a gain that
crosses a limit is not tried).

**Other effects seen.** `likely` (14 and 3 draws in the cases with the moves as they come). Not played.

| Draw | From |
|---|---|
| Thunder Shock and Confusion draw once more after damage | 0x022538B3 (their effect's chance) |
| A paralysed battler draws before its move | 0x0224EC8F |

**The engine.** `src/sim/battle/turn.cpp` plays a turn of 4 battlers by these rules (the design:
docs/design/battle-engine.md):

- both enemies' choices, the sorts, the passes;
- damage at one foe with the retarget;
- the stat-stage moves at the user, one foe or both;
- the stages reset at a faint;
- the end when a side is down;
- a player's replacement (`battle::replace`, after step leaves the battler `replacing`);
- the experience of each foe as it falls (`battle::gain`).

It refuses, by name, any other move effect or target field, a held item, an aim at the ally, three battlers down,
and a move with no effect on its target; a refused turn changes nothing.

`tests/battle_doubles_record_test.cpp` plays each recorded turn of the 42 cases with set moves from the recorded
battlers and generator (`PT_BATTLE_DOUBLES`, the file `record` writes). It compares:

- the enemies' choices;
- every field of the four battlers (level, stats, HP, PP, stages, experience and effort values among them);
- the generator after the turn;
- after the last faint, only that the battle ended.

A battler the turn left `replacing` gets the record's member first.

Last run: **280 of 280 turns the same**, none refused.

| Count | Last run |
|---|---|
| Enemy choices | 457 |
| Retargets | 19 |
| Status-move targets | 132 |
| Misses | 46 |
| Critical hits | 58 |
| Levels gained | 46 |
| Faints | 47 |
| Replacements | 6 |
| Turns that began with a battler down | 84 |

**From a script.** `sim::wild::beginTrainer` begins a double battle for a trainer whose record says battle kind 2:

| Part | Value |
|---|---|
| Battlers | its first two Pokémon against the party's first two able to fight |
| AI | the trainer's AI flags |
| Critical-hit draw | on (as in trainer 368's) |
| First turn | draws from the battle seed (the draws as a double battle opens are not measured; the seed is the game's only when pinned, O43) |

- `sim::wild::chooseDouble` plays its turns.
- At the end the members out take back their HP, PP, level, stats, moves, experience and effort values, and a win
  pays the prize, a loss costs money, as in a single battle.
- After a turn that leaves a player battler `replacing`, `sim::wild::replaceDouble` brings in a member able to fight
  that is not out, and the fainted one takes back its fields; chooseDouble waits for it.
- Before a turn, `chooseDouble` also refuses a standing member's choice aimed at a fainted foe or the ally
  (`battle::aimed`): the game retargets only a foe that falls during the turn, and play offers only standing foes.
- `battle::played` says whether a move is one the engine plays, so a menu can leave out the rest.

Refused:

- a second trainer without a partner or the other way round (multi battles below);
- a trainer of kind 2 with other than two Pokémon;
- a party with fewer than two able to fight.

`tests/wild_kinds_test.cpp` plays one to a win on synthetic data.

**The explainer's checks** (`~/pt-explainer/out/doubles.txt`):

| Check | What | Status |
|---|---|---|
| (a) | positions | not run |
| (b) | send-outs with a fainted member | not run |
| (c) | the retarget draw | `confirmed` with one foe standing (the replay's 4 retargets) |
| (d) | the 3/4 damage | not run |
| (e) | the per-target order | `confirmed` for Growl and Leer |
| (f) | the AI's draws | `confirmed` |
| (g) | the ally rule | `confirmed` for these moves |
| (h) | the trainer's replacements | not run (trainer 368 has none); the player's are, above |

**Lightning Rod.** In a double battle an Electric move aimed at one battler (target kind 0) goes to a battler with
Lightning Rod:

| Point | Rule |
|---|---|
| Who takes the move | The first battler in turn order, other than its user, that stands with Lightning Rod; the user's own partner too |
| What stops it | The user's Normalize or Mold Breaker; Follow Me up on the other side |
| Draw | None |
| Single battle | The ability does nothing: the only other battler is the target (no immunity, no raise in this game) |

The trainer's AI, flag 7:

| Lightning Rod on | Score |
|---|---|
| The AI battler's own partner | An Electric move but Discharge -10 |
| The target's partner | Nothing until the AI has been shown its Lightning Rod (battle.md, The AI's memory of an ability), then -1, and -8 more when it is Ground |

The explainer: `~/pt-explainer/out/lightningrod-stormdrain-single.txt`, `doubles-ai-2.txt`.

`confirmed` by `battle_doubles.py`'s rod cases: 20 cases, 120 of 120 turns the same, the foes' choices included.

| User | Move | Lightning Rod on |
|---|---|---|
| Player battler 0 | Thunder Shock beside Tackle | Magnemite; Ralts; player battler 2 |
| Magnemite | Thunder Shock beside Tackle | Player battler 2; Ralts |

| Model that does not match | Turns the same |
|---|---|
| No redirect | 70 of 120 |
| Only foes draw the move | 96 of 120 |
| Without the -10 | 115 of 120 |
| With the -1 at a target's partner whose ability was not shown | 119 of 120 |

A redirect shows the ability to the AI: its message names it. `confirmed` by the rod-foes-ground cases, a Ground Lightning
Rod beside the target: 4 cases, 24 of 24 turns the same, and 23 with the redirect not shown. `likely`: the two amounts, the
explainer's; with either one left out all 24 are still the same.

**Not measured, refused by the engine:**

- Lightning Rod beside Follow Me;
- Lightning Rod beside an Electric move at a random foe (target kind 2) or at a fallen target.

**Beat Up** (251, effect 154) in a multi battle strikes with the user's own trainer's party only:

1. its lead at place 0;
2. then its members in reserve that stand with no status, in party order.

| Point | Rule |
|---|---|
| The other trainer's battler on the field | Never strikes |
| Strikes and draws | As in a single battle |
| Target falls | Not chosen again |

The explainer: `~/pt-explainer/out/beatup-doubles.txt`.

`confirmed` by `battle_doubles.py`'s forest-beatup cases: in Eterna Forest's multi, foe 1 (trainer 201, three Pokémon)
and foe 3 (trainer 204, one), each with Beat Up beside Tackle: 10 cases, 60 of 60 turns the same.

| Model that does not match | Turns the same |
|---|---|
| Foe 1 strikes alone | 46 of 60 |
| Foe 3 strikes with foe 1's party | 57 of 60 |

By the player it is the same: its own second member strikes, and the partner's Pokémon do not (`confirmed`, the forest-beatup-own
and forest-beatup-partner cases, 6 cases, 30 of 30 turns the same). Flag 2 has no term for it, as those cases of the partner show.

**Beat Up in the double battle of one trainer a side** reads the side's one party: both battlers out strike, each at its own place,
a partner that is down or has a status does not, and the user does whatever its status. `confirmed`: the beatup cases, by
each of the four, beside a burned partner and a fallen one: 18 cases, 71 of 72 turns the same; with the user alone, 23.
The one that differs is a case's first turn: the burn was written to the battler, and the game reads the party, which a battler's
own changes reach.

**Toxic Spikes** (390, effect 249) in a double battle:

1. makes one draw first, the foe it is aimed at, as Stealth Rock;
2. then lays its layer as in a single battle.

`confirmed` by `battle_doubles.py`'s tspikes-player cases, player battler 0's Toxic Spikes beside Tackle, so the third
use fails: 6 cases, 36 of 36 turns the same; without the draw, 4 of 36.

A member sent in onto the layers in a double battle is refused, and the trainer AI's use in a double battle has no
record.

**Storm Drain** (114) draws a Water move the same way. `confirmed` by `battle_doubles.py`'s drain-player cases, player
battler 0's Water Gun beside Tackle with Storm Drain on Magnemite, on Ralts and on player battler 2: 12 cases, 72 of 72
turns the same; with no redirect, 24 of them. Flag 7 with a Water move beside a Storm Drain holder on either side is
refused: no record measures its terms.

**Bounce and Dig.** In a double battle each plays as in a single battle (battle-moves.md, Bounce; Dig), and:

| Point | Rule |
|---|---|
| Second turn's target | The target chosen on the first; the AI is not asked for a battler between the turns, so it makes no draw for it |
| A move at both foes or at every other battler | Reaches a battler up or underground only if it is on the side the move aims at: a foe's Growl does not test the user's own partner |
| A stat-lowering move (Growl, Leer) at a battler up or underground | Makes its accuracy draw and misses it, as a damaging move does |
| Full paralysis between the turns | Brings the battler back: the lock goes with Bide's bit, the move-effect word's 0x40 or 0x80 is cleared, and there is one more pass |

`confirmed` by `battle_doubles.py`'s hide cases, six turns: 20 cases, 120 of 120 turns the same.

| User | Moves | The other battlers |
|---|---|---|
| Player battler 0 | Dig and Bounce beside Tackle | The foes' Tackle and Growl or Leer |
| Magnemite | Dig and Bounce | Ralts' Tackle and Growl beside it |

| Model that does not match | Turns the same |
|---|---|
| Second turn aimed anew | 75 of 120 |
| Growl hits the battler underground | 112 of 120 |
| No pass after full paralysis | 118 of 120 |

**Not measured, refused by the engine:** as in a single battle; and the second turn's target down before it strikes.

**Pressure.** In a double battle Pressure's PP cost (battle.md, Pressure) reads the battler a move aims at:

| Move | PP cost |
|---|---|
| At one battler, its target a foe with Pressure | One more |
| At one battler, the user's partner with Pressure | Nothing more |
| At both foes | One more for a foe with it |

`confirmed` by `battle_doubles.py`'s pressure cases: Pressure on Magnemite, on Ralts or on player battler 2, player
battler 0 with Tackle or Growl first beside Tackle, the foes with Tackle and Growl, six turns: 18 cases, 108 of 108
turns the same, PP included.

| Model that does not match | Turns the same |
|---|---|
| Pressure not read in a double battle | 27 of 108 |
| The battler across read in place of the target | 45 of 108 |

**Not measured, refused by the engine:** two battlers with Pressure in a double battle.

**Blizzard.** In a double battle Blizzard (battle-moves.md, Thunder and Blizzard) strikes both foes as a spread move:

| Point | Rule |
|---|---|
| Draws for each foe | Those of a single battle: accuracy, critical hit, roll, the freeze chance |
| In hail | Hits both whatever the accuracy draw gave |

`confirmed` by `battle_doubles.py`'s blizz cases: player battler 0's beside Tackle with player battler 2 using Hail or
Tackle, and Magnemite's beside Tackle with Ralts' Tackle and Growl, six turns: 10 cases, 60 of 60 turns the same.
Without the sure hit in hail, 50 of 60.

**Power Swap and Guard Swap.** In a double battle they act as in a single battle (battle-moves.md, Power Swap and
Guard Swap) on the battler chosen as the target. `confirmed` by `battle_doubles.py`'s swap cases: player battler 0's
beside Tackle against the foes' Growl and Leer, and Magnemite's with the player battlers' Growl and Leer, six turns:
12 cases, 72 of 72 turns the same, Magnemite choosing each move 18 times. With the stages not swapped, 26 of 72.

**Heal Bell.** In a double battle Heal Bell (battle-moves-3.md, Heal Bell) clears the partner's status word too, if
the partner is on the field. The trainer AI has no block for it under flags 0, 1 and 7. `confirmed` by
`battle_doubles.py`'s healbell cases: Magnemite's beside Tackle, burned or well, with Ralts poisoned beside Tackle and
Growl, six turns: 8 cases, 48 of 48 turns the same, Heal Bell chosen 10 times. With the partner not cured, 42 of 48.

By the player's partner in a multi battle, with no status on its side or in its party, it plays the same two passes
(`likely`: one turn, `veilstone0`'s third). With a status to cure, by the player's own battlers, and against two trainers it is
refused.

**Not measured, refused by the engine:**

- the player's side;
- a multi battle;
- a Soundproof user or partner;
- the AI under flag 2.

**Counter and Mirror Coat.** In a double battle Counter and Mirror Coat (battle-moves-3.md, Counter and Mirror Coat):

| Point | Rule |
|---|---|
| Battler struck | The last foe that hit the user this turn with a move of their class, whatever target was chosen |
| Damage | Twice that hit's damage |
| A hit from the partner | Does not count (`likely`; the explainer: `~/pt-explainer/out/vr-doubles-items.txt`) |

`confirmed` by `battle_doubles.py`'s mcoat and counter cases, six turns: 16 cases, 96 of 96 turns the same. With the
damage not doubled, 68 of 96.

| User | Move | Against |
|---|---|---|
| Ralts | Mirror Coat beside Tackle | The player battlers' Ember and Confusion |
| Ralts | Counter beside Tackle | Tackle |
| Player battler 0 | Counter or Mirror Coat beside Tackle | Magnemite's Thunder Shock and Ralts' Confusion |

**Not measured, refused by the engine:** Metal Burst in a double battle, and either move beside Follow Me.

**Horn Drill.** In a double battle the one-hit knock-outs (battle-moves.md, Horn Drill) act as in a single battle at
the chosen target, its level included.

| Outcome | Passes |
|---|---|
| hit | two, as any damaging move's hit: the hit's and the one at the end |
| miss | one |

A single battle never showed the hit's pass, as the knock-out ended it.

`confirmed` by `battle_doubles.py`'s drill cases (below), six turns: 20 cases, 112 of 112 turns the same, with 9 faints.

- Player battler 0's knock-out beside Tackle, at foes of level 10.
- Magnemite's beside Tackle, or Ralts' too, against the player battlers' Tackle.

| Control | Turns the same |
|---|---|
| without the level test | 103 of 112 |
| without the hit's pass | 107 of 112 |

A knock-out by the player gives a level, and the battler's HP then comes from its stats, not the case's 300: those
turns cannot be compared, so the player's cases are at higher foes.

### Moves that play as in a single battle

SolarBeam, Present, Conversion 2, Pain Split, Destiny Bond, Role Play, Belly Drum, Assurance, Perish Song, and Magic
Coat where it bounces nothing, act in a double battle as their own sections say, at the one chosen target. What a double
battle adds:

| Move | Rule | Confidence |
|---|---|---|
| Perish Song | Every battler counts down, and those at 0 fall one at a time at that turn's end, where the side that is out first loses (A side out at the turn's end, above). With one of a side still standing the battle goes on | `confirmed` |
| Destiny Bond | The one that knocks the holder out falls, not its partner. The pass after the hit still counts that one as standing; the move's last pass does not | `confirmed` |
| Assurance | Doubled at a target the user's partner has hit this turn | `confirmed` |
| Assurance at a target hit this turn and then healed to above what it began the turn with | Still doubled | `confirmed` |
| SolarBeam, its target down by its second turn | One draw and the other foe, as for any move at one foe | `confirmed` |
| Conversion 2 | Reads the last move aimed at the user, whichever foe's | `likely` (the foes' moves were all Normal) |
| A wild one's choice of a move at the field, or of Magic Coat | records the user itself | `confirmed` |

The `alone-` and `perish-end-` cases of `battle_doubles.py` (interpreter, 2027-01-01): each move for both of the
player's, for battler 2 alone, and for a wild one beside a companion; Destiny Bond by a holder at 1 HP; Perish Song to its
end with all four, one side or one battler falling.
SolarBeam's target knocked out between its turns, and Assurance after a partner's hit and a heal: 88 cases, 378 of 387 turns
the same. The other 9 are refused: Magic Coat bounces Growl or Leer in them.

| Engine changed to | Turns the same |
|---|---|
| Destiny Bond's fallen not counted as standing in the hit's pass | 376 |
| Assurance never doubled | 351 |
| Assurance reading only the HP below the turn's start | 371 |
| the turn's end going on past a side Perish Song put out | 372 |
| a wild one's move at the field recording battler 2 | 368 |
| no record of the last move aimed at a battler | 359 |

**Not measured, refused by the engine:** a move that Magic Coat bounces; the trainer's switch as Perish Song is about to
end. Perish Song's end with a member left to come in plays as a poison faint's (`likely`).

## Multi battles

Command 672 (Jubilife's script 4) starts a battle of type 0x4B: the player and a partner trainer against two
trainers. The explainer read it (`~/pt-explainer/out/multi-battle.txt`, `likely`).

`battle_doubles.py --multi` saves `multi-trainer-interp.dst`: command 672 with partner 613 against trainers 414 and 415
(one Pokémon each), the player's party of two. Its `multi-` cases record 28 battles (with the 10 multi-real and
multi-jubilife cases). Each record holds the player's money at the start and after the battle.

| Case | Set-up |
|---|---|
| `plain` | Tackle and Growl or Leer each side, 300 HP, 5 turns |
| `win` | both foes at 14 HP |
| `partner` | the partner at 9 HP against foes of Attack 60 |
| `replace` | battler 0 at 9 HP: the second member comes in, by touch on the party screen |
| `lose` | the second member at 0 HP |

Every row is `confirmed`.

| Rule | What happens | Evidence |
|---|---|---|
| The battlers | battler 0 is the player's, 1 foe 1's, 2 the partner's and 3 foe 2's | the recorded battlers |
| The battlers: parties | each battler has its own party and trainer record | the recorded battlers |
| The AI | battlers 1, 2 and 3 each choose with the double battle's AI (Double battles: the AI) | 63 recorded turns replay with choices and generator the same |
| The AI: flags | each its own trainer's (trainer record +0xC: 0x1 for 414 and 415, 0x7 for 613), with 0x80 ORed in | the 63 turns |
| The AI: the partner's aim | at the foes, as an enemy battler aims at the player's side | the 63 turns |
| The AI: order | the choices come in the order 1, 2, 3, after the player's for battler 0 | the 63 turns |
| Experience | only battler 0 gains, and it does not share with the standing partner: a foe's experience goes to battler 0 whole. The partner's own experience is not read. | the `win` cases' level-ups replay |
| A faint: partner or foe | not replaced (each has one Pokémon); the battle goes on | the `partner` and `replace` cases |
| A faint: battler 0 with a member left | the turn ends as usual and the game waits for the player's pick; the member comes in as battler 0 | the `partner` and `replace` cases |
| The end: loss | as soon as battler 0 is down with no member left, the partner standing or not; the game draws nothing more that turn; the loss costs money as any loss (48 here) | the `lose`, `replace` and `win` cases' money and draws |
| The end: win | when both foes are down; it pays foe 1's prize and foe 2's (880 here) | the `lose`, `replace` and `win` cases' money and draws |

**A fallen ally.** Flag 7's strongest-move step still counts the moves of the AI battler's fallen ally: with the
ally down and its Tackle stronger, foe 1's Tackle gets no bonus draw. `confirmed` by `multi-win1`, turn 2. The engine
keeps the fallen ally's battler for the estimate.

**The engine.**

- `BattleState::multi` with `partnerFlags` and `secondFlags`.
- `battle::step` asks the AI for battler 2 and leaves the input's second choice unread; `Turn::partner` holds the
  partner's choice.
- `sim::wild::beginTrainer` with a partner and a second enemy begins one (`State::partner` and `secondTrainer` keep the
  trainers): the party's first member able to fight as battler 0, the rest its reserves.
- `chooseDouble` plays it; a win pays both prizes and a loss comes with battler 0's side out.
- `battle_doubles_test` replays the 28 records: **147 of 147 turns the same**, prizes included; 3 replacements the
  records do not hold are not compared.

**A foe's replacement.** A foe whose trainer has members left is replaced at the turn's end, after the end-of-turn
effects and before the second sort:

1. One draw (from 0x0225705B). Its low bit picks the opponent the AI scores against: battler 0 for an odd draw, 2 for
   an even one.
2. The single battle's pick of the next Pokémon (battle.md, The trainer's next Pokémon) from that trainer's own party.
3. The closing pass, as on any turn.

No question whether the player switches comes. Foe 1 comes in before foe 2. The foes are out only when both are down
with no member left.

| Claim | Confidence | Evidence |
|---|---|---|
| the order and the pick | `likely` | the explainer's reading (`~/pt-explainer/out/doubles-replacement-O84.txt`, `multi-replacement-end-O84.txt`) |
| the draws and the bit's sense | `confirmed` | the `forest-` cases: all 60 of their turns replay the same, among them each turn in which 201's Wurmple fell and its Silcoon came in |

`battle_doubles.py state --forest` saves `multi-forest-interp.dst`: Eterna Forest's 201 and 204 beside Cheryl. The
sense of the bit is seen only through the draws: Silcoon was the pick either way.

**The partner's replacement.** A partner with members left is replaced the same way, after foe 1 and before foe 2,
from its own party. Its one draw's low bit picks the foe the pick scores against: foe 1 (battler 1) for an odd draw,
foe 2 (battler 3) for an even one, the other when that one is down.

- For every AI battler an odd draw picks the lower-numbered opponent.
- The newcomer counts as coming in on the next turn, as a player's member sent in after a faint (Pursuit's flag 2
  draw, "came in this turn", is taken on that turn).

`battle_doubles.py state --barry` saves `multi-barry-interp.dst`: command 672 with Spear Pillar's Barry 607 and his
six Pokémon beside the player, against the Jubilife pair 414 and 415 (Stunky and Glameow). Its 14 barry cases put
Barry's Munchlax at 1 HP (faint, two) or let it fall to the foes' own moves (own).

`confirmed`: Barry's pick is Heracross after each even draw (11 cases) and Floatzel after each odd one (3), as the
byte-wide estimate gives (battle.md, The trainer's next Pokémon). 38 of 48 turns replay the same; the other 10 differ
only in battler 0's friendship, which the game raises at a level-up and the engine does not.

| Control, on the same records | Turns the same |
|---|---|
| the sense of the bit reversed | 25 of 48 |
| the replacements after the second sort | 30 of 48 |
| the estimate not cut to a byte | 35 of 48 |
| the newcomer counted from its own turn | 37 of 48 |

**The switch-out check.** Before the first AI battler's choice, each of battlers 1, 2 and 3 in that order asks whether
it switches out (0x022241A4). The tests are the single battle's (battle.md, The trainer's switch-out test), with these
differences:

1. No draw while the battler's trainer has no member left to send, or the battler is held.
2. The super-effective moves are counted against each standing opponent, the one across (battler 0 for foe 1, 2 for
   foe 3) and then its partner. With any, one draw (0x02223CA7): 1 in 3 goes on to the absorbing-ability test.
3. Then each such move draws once (0x02223BC1) and keeps the battler in 9 times in 10. Stages raised by 4 or more
   keep it in.
4. Test h reads the last move used on the battler since its own last action, and looks for a reserve with a move super
   effective against the one that used it.

A battler that switches makes no choice. It goes out before any move, in the turn's order, and the newcomer's ability
pass follows, as at the player's switch (A switch by choice). The one that left waits among its trainer's members with the
HP, PP and status it had.

Without the rule, the engine differs in more of the 194 turns of the `spear` and `barry-out` cases, in which a battler
switches 17 times:

| Left out or changed | Turns more that differ |
|---|---|
| the switch, its draws kept | 17 |
| test h | 24 |
| the last move forgotten after the battler's own action | 34 |
| test h against the one across, not the one that used the move | 4 |
| a move that missed not counted | 0: `likely`, from the single battle's rule |

**Not measured:** a switch to a reserve that absorbs the last move, or two switches in one turn, or a
switch beside the player's Pursuit (played, `likely`).

| Claim | Confidence | Evidence |
|---|---|---|
| Silcoon, with Poison Sting against Turtwig and 201's third member left, draws twice before each of its choices; Wurmple, whose only such move is String Shot, draws none | `confirmed` | by count in the `forest-` cases |
| the type calculation (0x02254FA8) gives a move of power 0 no effectiveness | `guess` | `~/pt-explainer/out/ai-switch-draws-2.txt` |
| which opponent is "across" | `guess` | none |
| Test c draws nothing for a partner with only Psychic moves, foe 1 Dark and foe 3 down | `confirmed` | five turns of the `veilstone` cases. The explainer reads why: the test asks about battlers 0 and 2, its own side here, and counts one that is down as touched (`likely`: the records do not part the two) |
| Hidden Power counts by the type its IVs give | `confirmed` | 36 turns with a foe's Hidden Power and a member left: all the same, and none with it as the Normal of its record |
| every check comes before the first choice | `confirmed` | the barry cases: Barry's Heracross, with Close Combat super effective against Glameow, draws its two before foe 1's choice; with each check just before its own battler's choice, 33 of the 48 turns replay the same instead of 38 |

**Command 229 under the companion.** While Eterna Forest's companion walks with the player (flag 0x961 set, its
trainer in variable 0x403F, Cheryl 608), 229 puts that trainer in the parameter block as the partner.

| Enemies | Flag 0x961 | Battle |
|---|---|---|
| two | set | this one, type 0x4B: `229 204 205` gave the player's Turtwig, 204's Pachirisu, Cheryl's Chansey (level 20) and 205's Abra as battlers 0-3 |
| two | clear | the same command is type 0x13, a double battle beside nobody |
| one | set | the partner is in the block but the battle stays a single one, type 1, two battlers |

`confirmed` by `battle_doubles.py companion` (the parameter block as the trainer loader 0x02079170 starts, and the
battlers at the first enemy choice). The engine plays a partner with one enemy as the single battle
(`sim::wild::beginTrainer`).

In the field, `confirmed` by `tools/harness/field_sight_companion.py`:

| Field | Seen | Battle |
|---|---|---|
| the player at (38, 67) between 201 and 204 | both | 229 gives type 0x4B with trainers (201, Cheryl, 204) |
| 204 beaten | 201 alone | type 1, with Cheryl in the block |

Play does the same: both are seen and the multi battle beside Cheryl is played to its end, and with 204 beaten 201
fights a single battle (`tests/play_companion_test.cpp`). `confirmed`: the `forest-own` cases, the two foes and Cheryl
with their own moves (Pachirisu's Bide, Quick Attack, Charm and Spark; Chansey's Soft-Boiled, Refresh and Egg Bomb):
8 cases, 48 of 48 turns and 144 enemy choices the same.

**Ground moves.** Beside a battler that floats, by Levitate or as a Flying type:

| Case | Rule |
|---|---|
| Levitate or a Flying type, no Gravity | the move makes its usual draws at that battler and does nothing to it; the others are hit as usual. A Levitate is then known to the AI |
| Gravity | the move hits Levitate, and the Flying type counts as if it were not there |
| The AI's readings of a move's effect | 0 at a target whose Levitate holds the move off, seen or not; under Gravity as the hit's |

`confirmed` by the old records below: the 120 turns beside Levitate, 15 under Gravity and 15 of `ground-bone-foe-`, which
differed or were refused before, are the game's. So are the 24 with an Electric move at a Ground holder of Lightning Rod,
and Earthquake at a Flying type in five, one of them in every field.

The other four (`barry-out-ally` 1, 4, 5 and 7, turn 3) differ in battler 0's HP alone, and that is the case, not the rule:
battler 0 gains a level on that turn, and the case has written 300 as its highest HP where its party entry has 23. The new
highest HP is 28. The game adds the 5 the entry gains (294 to 299); the engine adds the difference to the battler's own
highest HP, 28 - 300 (294 to 22). With no HP written the two are one. In ally1, and in ally0 turn 4, the game then has 28, the
new highest HP: the next loss cuts it to that ([The old records](#the-old-records-what-still-differs)).

**Not measured, refused by the engine:** a user with Mold Breaker beside Levitate; a Ground move of several strikes at a
battler that Gravity brings down.

## Two wild Pokémon beside a companion

With a companion along (flag 0x961, its trainer in variable 0x403F) a step that meets wild Pokémon meets two: a multi
battle against battlers 1 and 3, with the companion's first Pokémon as battler 2. How they are drawn is in
[encounters.md](encounters.md#beside-a-companion). Measured beside trainer 608 with `field_wild_pair.py` and the `wild-`
cases of `battle_doubles.py` (interpreter, 2026-12-26).

| What | Rule | Confidence |
|---|---|---|
| A wild one's choice | As in a single battle one draw takes the slot among the usable moves. Only a move at one chosen battler draws again, if both of the player's side stand: even is battler 2, odd 0. A move at itself aims at itself; a move at several records battler 2, or 0 once 2 is down | `confirmed` |
| Order of the choices | Battler 1, the companion's by its trainer's AI (Multi battles), battler 3. One that is down draws nothing | `confirmed` |
| Experience | A wild battle's, with no half more; a win pays nothing | `likely` |
| The player's Pokémon down | The battle is lost though the companion's stands, with the money of any loss | `likely` |
| Running | At its place before every move, after the four opening draws. Only battler 1's speed counts: not slower than it gets away with no draw, else battle.md's draw (Running). After a failure four pass draws, and the others act | `confirmed` |
| Running, battler 1 down | Its speed still counts: at 50 against its 150 and battler 3's 9 a draw was made | `likely` |
| A ball, both standing | The bag refuses its Use with a line of its own; no turn, no ball and no draw is spent | `confirmed` |
| A ball, one standing | It is thrown at that one: after the opening draws one draw as for a foe's pick, then a draw a shake; after a failure two pass draws, then the others act | `likely` |

The replay: 65 of 65 turns of 14 `wild-` cases the same, with these rules (the run and the ball are not in it).

| Engine changed to | Turns the same |
|---|---|
| the second draw's even is battler 0 | 12 |
| no second draw | 15 |
| a move at several records battler 0 | 25 |

## Items from the bag

The `pair-item-` and `wild-ball-` cases of `battle_doubles.py` (interpreter, 2026-12-26): a Potion for a battler of the
player's at 100 of 200 HP.

| What | Rule | Confidence |
|---|---|---|
| When the item plays | As it is chosen, before the next battler is asked: its line, the HP bar and the HP line, about 500 frames. The other battler's menu then shows the new HP | `confirmed` |
| What the foes know | They have chosen by then, from the HP before it | `confirmed` |
| Its place in the turn | Before every move. The faster of the two that used one first (measured both ways round, 60 against 50). For each a foe-pick draw, then one pass | `confirmed` |
| The draw with one foe left | made all the same: `confirmed` for a ball, `likely` for an item, a trainer's too: the same picker | |
| A ball | At the last wild Pokémon standing (above); a trainer's battle refuses it, as a single one does | `likely` |

The replay: 55 of 55 turns the same, 36 in the item cases (in the later turns the recorder's A chose the bag again, and the
first member got every Potion) and 19 in the ball cases, their shakes and catches with them. With no pick where one foe
stands, 47; with no pick at all, 14. In the turns with a ball the game records place 0, not 2, for a move at both foes; it
changes nothing seen, and why is not known.

The engine takes both choices and then plays the items; the screen shows the first one's HP while it asks for the second.
The draws and the HP after the turn are the game's. An item on a battler under Embargo is refused (not measured).

## The old records: what still differs

`battle_doubles_record_test` over the 11,258 turns of the kept records, the old files under the names their cases have
now: 11,203 the same, 55 differ, none is refused. All 55 are the records' own faults; what they were to show is recorded anew. Four turns of the `torment-foes` cases are left out: the recorder
stood at a move Torment bars, and they hold no opening draws.

| Cause of a difference | Turns | Needs |
|---|---|---|
| `rollout-foes`: the record holds several turns in one, 4 or 5 PP gone in each | 24 | nothing: the twelve `rollout-foe1-` and `rollout-foe3-` cases, one user each, replay |
| a level gained under the case's forced highest HP | 25 | nothing: the case's own HP (below) |
| a record without the friendship field, its lines one word short | 6 | nothing: the 14 `friend-` cases recorded again, 28 of 28 turns the same |

**A level gained under a forced highest HP.** Those cases write a highest HP of 300 or 999 into the battle, where the party's
is 23 at level 6. The game adds what the party's highest HP rose by (2 to level 7, 5 to level 8); the engine takes the
battle's own old one away, which in play is the party's. HP above the highest stays so until the battler's next loss, which
cuts it to the highest. By these two rules every HP that differs in the 25 turns comes out, 38 of 38, `barry-out-ally0`
turn 4 and `barry-out-ally1` turn 3 with them. No battle in play has HP above its highest.

The other Spear Pillar turns are all the same. The cases write battler 0's speed after the opening, and the first choice
still reads the speed stored there for Gyro Ball (battle-moves.md, Gyro Ball), 9 in the party's entry: with the written 120
in its place the first turn of all six `spear` cases differs, by one draw of foe 3's.

All 70 Veilstone turns replay the same. Seven differed until the engine kept the AI's memory of the partner's shown Cute
Charm (battle.md, The AI's memory of an ability). `veilstone-weak1` turn 2 has the partner's next Pokémon by a score kept
in a byte (battle.md, The trainer's next Pokémon).

| Rule played since | On the Veilstone records |
|---|---|
| flag 1's draw for a status move four times effective (battle.md, Flag 1's type reading) | without the draw 21 turns fewer are the same |
| Metronome under Gravity (battle-moves.md, Metronome) | the game's pick, from its draws, is the engine's in 11 turns; none meets a barred move |
| moves that touch no opponent (battle.md, The trainer's switch-out test) | five turns, no draw in the game's |
| flag 2 beside infatuation (battle.md, Infatuation) | four turns meet it |

The record holds the target of the move the partner's Metronome called, and the replay compares that one.

| Once refused, now the same | Turns |
|---|---|
| the estimate of the next Pokémon at Levitate (battle.md, The trainer's next Pokémon) | 4, and 7 after them |
| the touch abilities at a move of several strikes (battle.md) | 2, and 2 after them |
| a move whose last PP Spite took (battle-moves.md, Spite) | 2 |
| the partner's Heal Bell (above) | 1 |

## Two single trainers

Two trainers of battle kind 0 who see the player at once, or a script's 229 with two enemies, fight together when no
companion walks along: battle type 0x13.

| Battler | Who |
|---|---|
| 0 and 2 | the player's first two able members |
| 1 | the first trainer's Pokémon |
| 3 | the second trainer's Pokémon |

`battle_doubles.py state --pair` saves `pair-forest-interp.dst`: `229 201 204` with flag 0x961 clear and three
Turtwigs in the party. Its `pair-` cases:

- plain turns;
- a foe down on either side;
- a player's battler down alone or beside foe 1;
- foe 1's trainer sending its second and third members;
- wins.

| Rule | What happens |
|---|---|
| A turn | the double battle's: both player battlers are asked, and foes 1 and 3 choose with the double battle's AI |
| Each foe is its own trainer's | as in a multi battle: its flags with 0x80, its party and its replacement (Multi battles: a foe's replacement) |
| A trainer's last Pokémon down | its place stays empty beside the other's |
| A move with both foes down | when a trainer's last is down and the other's falls with a member left, a player's move aimed at one foe later in the turn takes its PP and draws for the retarget once, then makes only its closing pass (the `pair-win` cases, turn 3) |
| Experience | the double battle's: each standing player battler takes its share as a foe falls |
| The end | won when both foes are down with no member left on either side; a win pays both trainers' prizes |

**A player's replacement:**

1. The turn's first closing sort, made with the battler down.
2. The foes' replacements' draws.
3. The wait for the pick.
4. The second sort, the closing pass and the last sort with the newcomer in.

The one trainer's double battle does the same (Double battles: a replacement).

`confirmed`: 167 of 167 turns of the 28 `pair-` cases replay the same in `battle_doubles_test`, prizes and experience
included.

**The engine.**

- `BattleState::twoTrainers`; `twoFoes` is true for this battle and a multi battle.
- `sim::wild::beginTrainer` begins it for two different enemies with no partner, and refuses fewer than two able
  members.
- The sight test (trainer-sight.md) gives both trainers when the player has two able members.
- Play fights Route 207's trainers 34 and 35 so (`tests/play_field_test.cpp`, `twoTrainersTogether`) and Spear
  Pillar's grunts 521 and 527 by their script (`spearPillarGrunts`).

### The foes' bag items

**Two single trainers** each have their own bag, count and party, in the AI's work area:

| Trainer of | Items at | Count at |
|---|---|---|
| battler 1 | + 0x39C | + 0x3CD |
| battler 3 | + 0x3A4 | + 0x3CE |

- A foe looks at its own by the single battle's rules ([battle.md](battle.md#the-trainers-items)) as it comes to
  choose, and one that uses an item makes no draw for a move. Both may use one in a turn.
- **The turn.** The foes that use an item act before every move, whatever the moves' priorities.
- The first sort compares them with each other by speed and the others with each other, a tie drawing as always, but
  never one of them with one of the others.
- Each one's action then heals its battler, picks one of the player's battlers with a draw (none when only one
  stands), which nothing reads, and makes one pass.
- **A multi battle's foes have no bags.** Trainers 261 and 319, and 542 and 892, whose records have items, begin beside
  a partner (command 672) with both bags and counts at 0. The partner has no place for a bag.
- **Battle kind 2.** No trainer of the ROM has both it and a bag item, so the engine refuses the pair.

`confirmed`: the bags and counts by `battle_doubles.py bags`, and the turns by its `pair-items-` cases, which write the
bags: 204 of 204 turns replay the same. Multi battles are two battles read at the first choice, with nothing run on.
