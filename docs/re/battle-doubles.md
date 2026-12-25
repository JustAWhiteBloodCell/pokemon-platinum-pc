# Battles: double and multi battles

Double and multi battles, as measured. The battle states, the battler layout, the generator and the terms are
in [battle.md](battle.md); the move effects are in [battle-moves.md](battle-moves.md).

## Double battles

**The runs.** `tools/harness/battle_doubles.py state ROM` starts trainer 368 (battle kind 2, AI flags 1: flag 0
alone; trainers.md) from the house state with command 229, after copying `two-wild-interp.dst`'s party of two
Turtwigs (387, level 6) into the save in RAM, and saves `doubles-trainer-interp.dst` five frames before the first
draw of the first enemy choice. The trainer's Magnemite (81) and Ralts (280) are level 6 too. `record ROM` plays 80
cases from that state (interpreter, the battle generator pinned, a write hook on it reading `r14`, exec hooks on the
three callers of the passes below), pressing A every second, and touching Magnemite's box once Ralts is down (the
target menu's cursor rests on the empty box, where A does nothing): 4 with the moves as they come, 8 with the enemies'
moves set to Tackle and Growl (Magnemite) and Tackle and Leer (Ralts) and the players' to Tackle in both slots, and 4
of those with every battler at 200 HP; 24 more for the battle's end and the stat-stage moves, and 6 for a
replacement (below); then the Quick Attack, paralysis, confusion, drain, flinch, sure, burn, poison, stomp, swift, wrap, drop, bide and other cases (their sections).
1454 turns compared, the
natural cases not. The players aim at Ralts (battler 3), or Magnemite once Ralts is down. A level-up rebuilds a player battler's
moves and HP from its party entry, so `record` copies the case's moves, PP and HP (within the entry's maximum) into
the battle's copy of the party too.

**Battlers.** Four records at the same stride, 0xC0 from 0x022C5754: 0 and 2 the player's, 1 and 3 the trainer's
(`confirmed`: species 387, 81, 387 and 280 read there, and every HP, PP and stage change below lands on them). Battler
b's foes are b XOR 1 and b XOR 3. The trainer has no third Pokémon: a battler that faints stays down,
and the battle goes on three against two.

**A whole turn.** In every recorded turn (`confirmed`, 107 turns), the battle generator draws in this order:

1. Battler 1's choice, then battler 3's, each standing one (The AI, below).
2. A sort by speed (below). Its order is the turn's order.
3. Four draws from 0x0224C6D5, three battlers standing or four.
4. For each of the four places in the turn's order: a sort, then that battler's move. A battler down by then makes no
   move and draws only the move's closing pass (from 0x02250618, below): it is at the end of the order when it was
   down as the turn began, and keeps its place when it fell during the turn.
5. A sort, the end-of-turn effects (Future Sight's accuracy draw), a sort, the closing pass from 0x0224BAAE, and a
   sort.

**Sorting by speed.** From the list 0, 1, 2, 3, every pair of places i < j in turn: the later battler goes before the
earlier when it is faster or the earlier is down; when both stand at the same speed, one draw from 0x022535C7, and
the later goes first on an odd draw. A battler that is down draws no tie with one that stands, but two down at the
same speed draw as two standing do (`confirmed` for battlers 0 and 3, both at speed 9, in the 41 compared turns that
began with one down on each side; that two down are ordered by speed at all is a `guess`). The same pair can be compared twice, as
the list changes. `confirmed`: with speeds 9, 10, 9 and 9 every sort drew three times, and once Ralts was down once;
the rule gives the order and the draws of all 83 turns the engine's replay below compares. A paralysed
battler's speed is quartered in the sort (`likely`: a paralysed Turtwig, status 0x40 at battler +0x6C, moved last and
its tie draws stopped). **Priority**: the sort after the choices, which gives the turn's order, puts a standing
battler with a higher priority first and draws a tie only between equal priorities; the other sorts are by speed
alone (`confirmed`: the quick cases, both player battlers with Quick Attack, 48 turns the same, generator and all).
With Quick Attack beside Tackle, Ralts' choices follow Flag 7 and Quick Attack (below).

**Passes.** A pass from 0x0225B88F is Trace's pick of a foe to copy, made for every battler whether it has Trace
or not: a battler, standing or down, draws once when both its foes stand and neither has Trace, Forecast or Multitype
(abilities 36, 59 and 121). So 4 while all four stand, 2 once one is down, 0 with one down on each side or both of
one side. In a single battle the one foe is both, so 2 with both up; the single-battle records draw none once a
battler is down, where the rule gives 1 (why is not known). The reading is the explainer's
(`~/pt-explainer/out/pass-draws.txt`, `likely` for the abilities, which no case gives a foe). After a move, one pass
from 0x0224FFA2 for each target hit, then one from 0x02250618; a miss gives only the second. `confirmed` in every
recorded turn, each pass marked by its caller: 2516 double and 147 multi turns, with battler 0, battler 3, battlers 2
and 3, and 0 and 3 down.

**Moves.** A damaging move at one foe draws as in a single battle: critical hit, random factor, accuracy. When its
target is down, one draw from 0x0225705B comes first and the move goes to the foe still standing (`confirmed`, 5
times; with one foe standing the draw decides nothing that can be seen). Growl and Leer (target field 0x04, both
foes) draw for accuracy once for each standing foe, in the order of the sort before the move, with a pass after each
hit and one at the end, for one PP (`confirmed`, 18 targets in the compared turns). **Stat-stage moves** (Stat-stage
moves) draw the same way at their targets: one aimed at one foe, Metal Sound, draws for accuracy at it (with the
retarget when it is down), a pass if it lands and one at the end; one on the user, Withdraw, draws no accuracy, a pass
and one at the end. At the limit the stage stays and the draws are the same (`confirmed`: the metal and guard cases
below, Withdraw to 12 and 20 turns past it, and Ralts' Withdraw). **Spread moves.** A damaging move aimed at both
foes (target field 0x04, Swift) hits each standing foe in the order of the sort before the move, each with its own
critical-hit and random-factor draws (and accuracy, for a move that has it), a pass after each hit and one at the end.
Its damage is 3/4 of the base, after a burn's half and before the 2 is added, while the target's partner stands at
that hit. `confirmed`: `battle_doubles.py`'s swift cases, Swift for both player battlers and for the foes beside
Tackle, 12 cases, 60 of 60 turns the same, the foes' Swift under flag 7 too. **Discharge.** A move aimed at every
battler but the user (0x08: Discharge, Earthquake, Surf) hits each standing one in the same order, the user's ally
included, with the same draws per target (for Discharge, its 30% paralysis chance last). A battler that fell earlier
in the move is skipped. Its 3/4 applies at a hit while at least 2 battlers other than the target stand, the user
counted, so with the ally and one foe down the last foe takes full damage. Flag 7 adds a term for Discharge (move 435
only) after its strongest-move step, with no draw, from the AI's partner: Motor Drive or Volt Absorb +3, else a Water
or Flying type -10, else a Ground type +3, else -3. `confirmed`: `battle_doubles.py`'s discharge cases: both player
battlers' Discharge against the foes with Tackle and Growl or Leer; the foes' Discharge beside Tackle, with Ralts as
it is (-3) or made Water (-10 for Magnemite's Discharge); and the players' Discharge at foes of 8 HP, so a foe falls
mid-move: 24 cases, 102 of 102 turns the same. Ralts' ability was made Run Away in every case. The order, the 3/4
rule and the partner term are the explainer's reading (`likely`), which these cases agree with. Earthquake and Surf
are `likely` the same: no case used them. In earlier runs with Ralts' own ability, its Synchronize passed paralysis
back to the user in two turns and not in two others (in both, the user's ally was already paralysed). That is open,
so a spread move with a status chance at a target with Synchronize is refused, the ally included. An Electric move at
Volt Absorb or Motor Drive is refused in the battle and in the AI. So is flag 7's Discharge with no partner standing. **PP**: the players picked their Tackle in slot 1 (with a touch on the move menu), and
the game took the PP from slot 0 every time: the PP comes off the first slot holding the move (`confirmed` in every
such turn; with two different moves the two are the same slot). **Other moves at one foe** play as in a single
battle, with the retarget: Hypnosis (sleep), Supersonic (confusion) and Thunder Wave draw for accuracy, then the
status's own draws, a pass when the status takes and one at the end; Night Shade (the user's level) draws for
accuracy, a pass after the hit and one at the end; Fury Attack (multi-hit) draws its count, then each strike's
critical-hit and random-factor draws (accuracy at the first), a pass after each strike and one at the end. A sleeping
battler counts down and passes once, as a flinch. `confirmed`: `battle_doubles.py`'s other cases, Hypnosis, Fury
Attack, Supersonic and Night Shade for the player battlers against the foes with Tackle and Growl or Leer, and
Supersonic for Magnemite beside Tackle (flags 0x81), 18 cases, 90 of 90 turns the same, 17 turns asleep, 70 strikes.
**Each foe's flags.** Only the first foe (battler 1) scores with the trainer's flags; the second (battler 3) has
none of them, and the double battle's flag 7 is added for both. The explainer reads the flags as taken from a word per
battler (battle + 0xB8 + 0x34 × battler), which a one-trainer double fills for battler 1 alone (`likely` for the
address). `confirmed`: Ralts (battler 3) with Hypnosis beside Tackle or Night Shade and Magnemite with Thunder Wave
(other-foes cases, both records, 180 turns): with battler 3 under flag 7 alone every turn is the game's, among them two
where Ralts chose Hypnosis at a battler with a status, which flag 0 would take 10 from; with battler 1 under flag 7
alone too, 10 turns differ; the 1454 turns before keep matching. A target whose best move scores below 0 is refused:
the explainer reads each target's best as an unsigned byte, so such a target would win.

**The AI.** Each enemy's choice draws: one value from 0x0225705B, four from 0x0221FC97; then, for each other standing
battler in index order, four values from 0x0221FC97 and, for a foe, the flag scripts' chance draws (here flag 7's from
0x022201A9: the double battle adds flag 7, bit 0x80, to the trainer's flags) and the move tie-break from 0x0221FF5D
among the slots with the highest score; for the ally, the four values and the tie-break only. Then one tie-break from
0x0221FFE9 among the foes with the highest best score, in index order, and the move is that foe's best slot. The scores
are those of a single battle (battle.md, The enemy's choice), against that foe. `confirmed`: from each turn's pinned
generator this predicts every enemy choice, slot and target, of the 83 turns of the cases with set moves (a Python model
over the records, then the engine below); with the ally a candidate at a score of 100 it mispredicts 17 turns. The ally
is a candidate only with a best of 100 or more, which among the moves played only Helping Hand and Acupressure reach
(battle-moves.md, Helping Hand; battle-moves.md, Acupressure); flag 7 gives every other move -30 at the ally.

**Stat-stage moves in the AI.** With Metal Sound (effect 62) beside Tackle, flag 7 draws only for the strongest
damaging move, as with Growl: the status move gets no chance draw (`confirmed`, 9 picks of Metal Sound and every
other choice of the metal cases), and flag 0 takes 10 from it once the target's special defence is at 0, as in a single
battle (seen once). Flag 7 with no damaging move beside a stat move is refused (O90).

**Flag 7 and Quick Attack.** The explainer reads flag 7's strongest-move step (AI command 105, 0x02222648; its
answer in `~/pt-explainer/out/ai-flag7-effect103.txt`) as: a move whose estimate is at least that of each of the
attacker's moves and, in a double battle, each of its partner's, gets +1 on a chance draw, low byte 50 or more for
effect 103 and 128 or more for the rest (none for effect 7); a failed draw goes on to a super-effective chance. Flag 1
adds 2 more to the knock-out bonus of a move of effect 103 (+6). The engine plays this, with the partner's moves
counted while it stands. `confirmed`: the quick-ai cases,
Ralts with Tackle and Quick Attack beside Magnemite, 100 turns the same, 200 enemy choices; and `battle_turns.py`'s
quick-ko cases, the trainer's Mega Punch (80) and Quick Attack both knocking the player out at 1 HP: Quick Attack
chosen 4 times of 4, as only the +6 predicts. That a partner's stronger move takes the bonus away is `likely` (not
set up).

**Flag 7 and resisted moves.** Before the strongest-move step, flag 7 reads the move's effectiveness on the target as
40 × the chart's factors. At 20 (a half) a chance draw takes 1 off when its low byte is 64 or more, unless the estimate
knocks the target out or the target's ally is at 0% of its HP (HP × 100 / maximum, rounded down: AI command 7 with
battler selector 2, as the explainer reads it). At 10 (a quarter) the same draw takes 2 off (`confirmed`:
`battle_doubles.py`'s quarter cases, Tackle at a Rock and Steel player, 12 cases, 72 of 72 turns the same). The
explainer reads a super-effective chance after the strongest-move step when it gave nothing (not the strongest, or its
draw failed): at 80, +1 on 100 or more; at 160, on 64 or more. `confirmed` for the half step with both foes standing:
the doubles para-foes cases, Thunder Shock (Electric) against the Turtwigs (Grass), 60 turns, 120 enemy choices the
same; for the double step: the doubles burn-foes cases, Ember (Fire) against the Turtwigs, 30 turns, 60 enemy choices
the same. The four-times step is `likely`. The ally at 0% is `likely` (no case has a fallen player battler then).

**The ROM's trainers.** `battle_doubles_test` (with PT_ROM) lists, for each of the 28 trainers of battle kind 2, the
moves a double battle does not play and the AI's refusals on its first choice, from the speeds the opening sorts
store. All 28 have none; the last to play was 687, whose Gravity needed flag 7's block (see battle-moves.md, Gravity).
`tests/play_test.cpp` (doublesThrough) plays trainer 112's battle from a script's request through `apps::Game`, as
pt_play does, against three level 30 Turtwigs, the first at 1 HP: a win in 3 turns, the third Turtwig sent in for
the first, the result given to the scripts. Synthetic members and a pinned seed: the game's own run of it is not
compared.

**The end.** A battler that faints has its stat stages set back to 6 (`confirmed`: the record shows its stages
neutral at the turn's end, in the win, loss and one-each cases). When both battlers of a side are down the battle
ends after that move and nobody else moves (the win and loss cases: each foe at 8 HP and defence 5, or each foe's
attack at 60 and the players at 12 HP). Turns with one battler down on each side (one-each: battlers 0 and 3 at 1 HP,
Magnemite at 200) play by the rules above, with no passes while neither standing battler faces another.
A battler that falls to poison or a burn at the turn's end faints there as one that falls to a move, and a strike
of a multi-hit move that knocks its target out ends the strikes, with no pass after it, then the move's end pass.
`confirmed`: the multi records (Multi battles), where the partner falls to poison and Stunky's Fury Swipes knocks a
battler out: every such turn the same.

**A side out at the turn's end.** Each battler's own losses are checked one battler at a time, in the order of the turn's
end: the battle ends as soon as a side is out, and the losses still to come do not happen. So when both sides would
fall to poison, the side that is out first loses. The weather is not checked so: it hurts all four first, and with both
sides out after it the battle is lost. In a multi battle the player's side is out as the player's own battler falls with
no member left, the partner standing or not (Multi battles). Each foe that falls gives its experience there, before the
end. Nothing draws after the turn's end's first sort: no second sort, no pass, and nobody comes in. A win pays the prize
(both in a multi battle) and a loss costs money as after a hit.

`confirmed`: `battle_doubles.py`'s `out-` cases (poison) and `hailed-` cases (hail), each side at 10 of 300 HP and Growl
alone: the foes out, the player's side, or both, in a double battle and a multi battle, and the player's side against
two single trainers. The record keeps the money and the HP left in the party: 76 cases, 77 of 77 turns the same. With
the losses going on past a side out 59, with hail judged battler by battler 62, and with the second sort made 1. Not
measured: the foes out against two single trainers. The engine plays a burn and sand as poison and hail (`likely`: the
same steps), and refuses this end by Perish Song or Future Sight; Leech Seed, a curse or a hold is refused for any faint
in a double battle.

After a hit that ends the battle in the middle of a turn the game goes on drawing for a moment (seen in one `out-mixed`
case, a pass over the foes that began); what it draws is not measured, and the engine draws nothing there (open-items.md,
O285).

**A replacement.** `state --three ROM` saves `doubles-three-interp.dst` the same way with a third Turtwig, a copy of
the second, in the party (party count 3). In its replace cases battler 0 or 2 starts at 1 HP; once it falls `record`
stops pressing A (on the party screen A picks the fainted member), waits for 600 frames with no draw, and touches the
third member's panel and Shift. The game asks for the member after the turn's two closing sorts: it sorts twice more
(one draw each here, the fainted battler still down), waits, puts the member in, and then makes the turn's closing
pass from 0x0224BAAE (with all four standing) and its sort. The member's share of a foe's experience after that is
as for any standing battler. `confirmed`: 6 replacements, and every turn of the 6 cases the same in the engine's
replay. Two player battlers down together with a member left is not run.

**A switch by choice.** The player's battler 0 or 2 changes for the third member in turn 1 of the 16 `pair-swap-` cases
(two single trainers with a third Turtwig; `quick` ones give a foe's lead Quick Attack). The turn opens and sorts as
any; the switch comes before every move, one of priority 1 too, and before a faster foe's. It draws nothing of its own:
the member takes the place, the closing pass of an action follows (4 draws with all four standing), then the other three
act by speed. A foe that aimed at the place hits the newcomer. The one that left keeps its HP. `confirmed`: all 48 turns
of the cases, 16 with a switch, come out the same (`battle_doubles_test` on the record of
`tools/harness/battle_doubles.py`). With the switch after the moves 32 do, with one draw more 31, and with the foes'
moves at the one that left 34. The engine (`TurnInput::swaps`, `comeIn`; `Choice::switchTo` in
`sim::wild::chooseDouble`) refuses, as not measured: both battlers switching in one turn, Pursuit at a switch, a battler
that is rooted, held or locked in a move or faces Shadow Tag, Arena Trap or Magnet Pull, and spikes or rocks on the
player's side. In a multi battle the partner's battler takes no choice.

**Experience.** When an enemy faints, each standing player battler gets its share at once, before the next move: the
foe's yield × its level / 7, split between them, × 3 / 2 for a trainer battle, as in a single battle (battle.md,
Experience, and Switching for the share). Ralts (yield 70, level 6) gave each Turtwig 60 / 2 × 3 / 2 = 45, and Magnemite
57; both rose to level 7 as Ralts fell, and a later Tackle on Magnemite did 2 HP instead of 1 (`confirmed`: the
experience read from the battle's copy of the player's party at 0x022C9A48 as it was won, and the engine's replay below,
levels and all). Effort values are given as in a single battle (`likely`: the replay's battlers match, effort included,
but a gain that crosses a limit is not tried).

**Other effects seen.** Thunder Shock and Confusion draw once more after damage, from 0x022538B3 (their effect's
chance), and a paralysed battler draws from 0x0224EC8F before its move (`likely`, 14 and 3 draws in the cases with the
moves as they come). Not played.

**The engine.** `src/sim/battle/turn.cpp` plays a turn of 4 battlers by these rules (the design: docs/design/battle-engine.md): both enemies' choices, the sorts, the
passes, damage at one foe with the retarget, the stat-stage moves at the user, one foe or both, the stages reset at
a faint, the end when a side is down, a player's replacement (`battle::replace`, after step leaves the battler
`replacing`), and the experience of each foe as it falls (`battle::gain`). It refuses, by
name, any other move effect or target field, a held item, an aim at the ally,
three battlers down, both player battlers down with a member left, and a move with no effect on its target; a
refused turn changes nothing. `tests/battle_doubles_record_test.cpp` plays each recorded
turn of the 42 cases with set moves from the recorded battlers and generator (`PT_BATTLE_DOUBLES`, the file `record`
writes) and compares the enemies' choices, every field of the four battlers (level, stats, HP, PP, stages,
experience and effort values among them), and the generator after the turn; after the last faint, only that the
battle ended; a battler the turn left `replacing` gets the record's member first. Last run: **280 of 280 turns the
same**, none refused; 457 enemy choices, 19 retargets, 132 status-move targets, 46 misses, 58 critical hits, 46 levels
gained, 47 faints, 6 replacements; 84 turns began with a battler down.

**From a script.** `sim::wild::beginTrainer` begins a double battle for a trainer whose record says battle kind 2: its
first two Pokémon against the party's first two able to fight, the trainer's AI flags, the critical-hit draw on (as
in trainer 368's), the first turn drawing from the battle seed (the draws as a double battle opens are not measured;
the seed is the game's only when pinned, O43). `sim::wild::chooseDouble` plays its turns; at the end the members out
take back their HP, PP, level, stats, moves, experience and effort values, and a win pays the prize, a loss costs
money, as in a single battle. After a turn that leaves a player battler `replacing`, `sim::wild::replaceDouble`
brings in a member able to fight that is not out, and the fainted one takes back its fields; chooseDouble waits for
it. Refused: a second trainer without a partner or the other way round (multi battles below), a trainer of
kind 2 with other than two Pokémon, and a party with fewer than two able to fight. `tests/wild_kinds_test.cpp` plays one to
a win on synthetic data. Before a turn, `chooseDouble` also refuses a standing member's choice aimed at a fainted foe
or the ally (`battle::aimed`): the game retargets only a foe that falls during the turn, and play offers only
standing foes. `battle::played` says whether a move is one the engine plays, so a menu can leave out the rest.

**The explainer's checks** (`~/pt-explainer/out/doubles.txt`): (c) the retarget draw, `confirmed` with one foe
standing (the replay's 4 retargets); (e) the per-target order, `confirmed` for Growl and Leer; (f) the AI's draws, `confirmed`; (g) the ally
rule, `confirmed` for these moves; (a) positions, (b) send-outs with a fainted member, (d) the 3/4 damage and the
trainer's replacements in (h) (trainer 368 has none) are not run; the player's are, above.

**Lightning Rod.** In a double battle an Electric move aimed at one battler (target kind 0) goes to the first
battler in turn order, other than its user, that stands with Lightning Rod, the user's own partner too; the user's
Normalize or Mold Breaker stops it, and so does Follow Me up on the other side. No draw. In a single battle the only
other battler is the target, so the ability does nothing (no immunity, no raise in this game). The trainer's AI,
flag 7, gives an Electric move but Discharge -10 when its own partner has Lightning Rod; it gives nothing for the
target's partner with it (the explainer read -1 there, and -8 more for a Ground partner). The explainer:
`~/pt-explainer/out/lightningrod-stormdrain-single.txt`, `doubles-ai-2.txt`.

`confirmed` by `battle_doubles.py`'s rod cases: player battler 0's Thunder Shock beside Tackle with Lightning Rod on
Magnemite, on Ralts and on player battler 2, and Magnemite's Thunder Shock beside Tackle with it on player battler 2
and on Ralts: 20 cases, 120 of 120 turns the same, the foes' choices included. With no redirect, 70 of 120; with
only foes drawing the move, 96 of 120; without the -10, 115 of 120; with the -1 at the target's partner, 119 of 120.

**Not measured, refused by the engine:** Lightning Rod beside Follow Me, beside an Electric move at a random foe
(target kind 2) or at a fallen target, and the AI's Electric move beside a Ground target's partner with it.

**Beat Up** (251, effect 154) in a multi battle strikes with the user's own trainer's party only: its lead at
place 0, then its members in reserve that stand with no status, in party order. The other trainer's battler on the
field never strikes. The strikes and draws are as in a single battle, and the target is not chosen again when it
falls. The explainer: `~/pt-explainer/out/beatup-doubles.txt`. `confirmed` by `battle_doubles.py`'s forest-beatup
cases: in Eterna Forest's multi, foe 1 (trainer 201, three Pokémon) and foe 3 (trainer 204, one), each with Beat
Up beside Tackle: 10 cases, 60 of 60 turns the same. With foe 1 striking alone, 46 of 60; with foe 3 striking with
foe 1's party, 57 of 60. Refused: Beat Up by the player's side, in a double battle that is not a multi battle (a
side's shared party, `likely`), and by a foe sent in after a faint, whose place in its party is not kept.

**Toxic Spikes** (390, effect 249) in a double battle makes one draw first, the foe it is aimed at, as Stealth
Rock; then it lays its layer as in a single battle. `confirmed` by `battle_doubles.py`'s tspikes-player cases,
player battler 0's Toxic Spikes beside Tackle, so the third use fails: 6 cases, 36 of 36 turns the same; without
the draw, 4 of 36. A member sent in onto the layers in a double battle is refused, and the trainer AI's use in a
double battle has no record.

**Storm Drain** (114) draws a Water move the same way. `confirmed` by `battle_doubles.py`'s drain-player cases,
player battler 0's Water Gun beside Tackle with Storm Drain on Magnemite, on Ralts and on player battler 2: 12 cases,
72 of 72 turns the same; with no redirect, 24 of them. Flag 7 with a Water move beside a Storm Drain holder on
either side is refused: no record measures its terms.

**Bounce and Dig.** In a double battle each plays as in a single battle (battle-moves.md, Bounce; Dig), and:

- the second turn strikes the target chosen on the first; the AI is not asked for a battler between the turns, so it
  makes no draw for it;
- a move at both foes or at every other battler reaches a battler up or underground only if it is on the side the
  move aims at: a foe's Growl does not test the user's own partner;
- a stat-lowering move (Growl, Leer) at a battler up or underground makes its accuracy draw and misses it, as a
  damaging move does;
- full paralysis between the turns brings the battler back: the lock goes with Bide's bit, the move-effect word's
  0x40 or 0x80 is cleared, and there is one more pass.

`confirmed` by `battle_doubles.py`'s hide cases: Dig and Bounce beside Tackle for player battler 0 against Tackle and
Growl or Leer, and for Magnemite beside Ralts' Tackle and Growl, six turns: 20 cases, 120 of 120 turns the same. With
the second turn aimed anew, 75 of 120; with Growl hitting the battler underground, 112 of 120; without the pass
after full paralysis, 118 of 120.

**Not measured, refused by the engine:** as in a single battle; and the second turn's target down before it strikes.

**Pressure.** In a double battle Pressure's PP cost (battle.md, Pressure) reads the battler a move aims at: a move
at one battler costs one more when its target, a foe, has Pressure, and nothing more at the user's partner; a move
at both foes costs one more for a foe with it. `confirmed` by `battle_doubles.py`'s pressure cases, Pressure on
Magnemite, on Ralts or on player battler 2, player battler 0 with Tackle or Growl first beside Tackle, the foes with
Tackle and Growl, six turns: 18 cases, 108 of 108 turns the same, PP included. With Pressure not read in a double
battle, 27 of 108; with the battler across read in place of the target, 45 of 108.

**Not measured, refused by the engine:** two battlers with Pressure in a double battle.

**Blizzard.** In a double battle Blizzard (battle-moves.md, Thunder and Blizzard) strikes both foes as a spread
move: for each foe the draws of a single battle (accuracy, critical hit, roll, the freeze chance), and in hail it hits
both whatever the accuracy draw gave. `confirmed` by `battle_doubles.py`'s blizz cases: player battler 0's beside
Tackle with player battler 2 using Hail or Tackle, and Magnemite's beside Tackle with Ralts' Tackle and Growl, six
turns: 10 cases, 60 of 60 turns the same. Without the sure hit in hail, 50 of 60.

**Power Swap and Guard Swap.** In a double battle they act as in a single battle (battle-moves.md, Power Swap and
Guard Swap) on the battler chosen as the target. `confirmed` by `battle_doubles.py`'s swap cases: player battler 0's
beside Tackle against the foes' Growl and Leer, and Magnemite's with the player battlers' Growl and Leer, six turns: 12
cases, 72 of 72 turns the same, Magnemite choosing each move 18 times. With the stages not swapped, 26 of 72.

**Heal Bell.** In a double battle Heal Bell (battle-moves.md, Heal Bell) clears the partner's status word too, if
the partner is on the field. The trainer AI has no block for it under flags 0, 1 and 7. `confirmed` by
`battle_doubles.py`'s healbell cases: Magnemite's beside Tackle, burned or well, with Ralts poisoned beside Tackle and
Growl, six turns: 8 cases, 48 of 48 turns the same, Heal Bell chosen 10 times. With the partner not cured, 42 of 48.

**Not measured, refused by the engine:** the player's side, a multi battle, a Soundproof user or partner, and the AI
under flag 2.

**Counter and Mirror Coat.** In a double battle Counter and Mirror Coat (battle-moves.md, Counter and Mirror Coat)
strike the last foe that hit the user this turn with a move of their class, for twice that hit's damage, whatever
target was chosen. A hit from the partner does not count (`likely`; the explainer:
`~/pt-explainer/out/vr-doubles-items.txt`). `confirmed` by `battle_doubles.py`'s mcoat and counter cases: Ralts'
Mirror Coat beside Tackle against the player battlers' Ember and Confusion, its Counter against Tackle, and player
battler 0's Counter or Mirror Coat beside Tackle against Magnemite's Thunder Shock and Ralts' Confusion, six turns:
16 cases, 96 of 96 turns the same. With the damage not doubled, 68 of 96.

**Not measured, refused by the engine:** Metal Burst in a double battle, and either move beside Follow Me.

**Horn Drill.** In a double battle the one-hit knock-outs (battle-moves.md, Horn Drill) act as in a single battle at
the chosen target, its level included. A hit makes two passes, as any damaging move's hit: the hit's and the one at
the end; a miss makes the one. A single battle never showed the hit's pass, as the knock-out ended it. `confirmed` by
`battle_doubles.py`'s drill cases: player battler 0's beside Tackle at foes of level 10, and Magnemite's beside
Tackle, or Ralts' too, against the player battlers' Tackle, six turns: 20 cases, 112 of 112 turns the same, with 9
faints. Without the level test, 103 of 112; without the hit's pass, 107 of 112.

A knock-out by the player gives a level, and the battler's HP then comes from its stats, not the case's 300: those
turns cannot be compared, so the player's cases are at higher foes.

## Multi battles

Command 672 (Jubilife's script 4) starts a battle of type 0x4B: the player and a partner trainer against two
trainers. The explainer read it (`~/pt-explainer/out/multi-battle.txt`, `likely`); `battle_doubles.py --multi` saves
`multi-trainer-interp.dst` from command 672 with partner 613 against trainers 414 and 415 (one Pokémon each), the
player's party of two. Its `multi-` cases record 28 battles (with the 10 multi-real and multi-jubilife cases): `plain` (Tackle and Growl or Leer each side, 300 HP, 5
turns), `win` (both foes at 14 HP), `partner` (the partner at 9 HP against foes of Attack 60), `replace` (battler 0
at 9 HP: the second member comes in, by touch on the party screen) and `lose` (the second member at 0 HP). Each
record holds the player's money at the start and after the battle.

- **The battlers.** Battler 0 is the player's, 1 foe 1's, 2 the partner's and 3 foe 2's. Each has its own party and
  trainer record. `confirmed`: the recorded battlers.
- **The AI.** Battlers 1, 2 and 3 each choose with the double battle's AI (Double battles: the AI), each with its
  own trainer's flags (trainer record +0xC: 0x1 for 414 and 415, 0x7 for 613) with 0x80 ORed in. The partner aims at
  the foes as an enemy battler aims at the player's side. The choices come in the order 1, 2, 3, after the player's
  for battler 0. `confirmed`: 63 recorded turns replay with choices and generator the same.
- **Experience.** Only battler 0 gains, and it does not share with the standing partner: a foe's experience goes to
  battler 0 whole. `confirmed`: the `win` cases' level-ups replay. The partner's own experience is not read.
- **A faint.** A fallen partner or foe is not replaced (each has one Pokémon); the battle goes on. When battler 0
  falls with a member left, the turn ends as usual and the game waits for the player's pick, without the double
  battle's two extra sorts; the member comes in as battler 0. `confirmed`: the `partner` and `replace` cases.
- **The end.** The battle is lost as soon as battler 0 is down with no member left, the partner standing or not:
  the game draws nothing more that turn, and the loss costs money as any loss (48 here). It is won when both foes are
  down, and a win pays foe 1's prize and foe 2's (880 here). `confirmed`: the `lose`, `replace` and `win` cases'
  money and draws.

**A fallen ally.** Flag 7's strongest-move step still counts the moves of the AI battler's fallen ally: with the
ally down and its Tackle stronger, foe 1's Tackle gets no bonus draw (`multi-win1`, turn 2). `confirmed` by that
turn; the engine keeps the fallen ally's battler for the estimate.

**The engine.** `BattleState::multi` with `partnerFlags` and `secondFlags`; `battle::step` asks the AI for battler
2 and leaves the input's second choice unread, and `Turn::partner` holds the partner's choice.
`sim::wild::beginTrainer` with a partner and a second enemy begins one (`State::partner` and `secondTrainer` keep the
trainers): the party's first member able to fight as battler 0, the rest its reserves; `chooseDouble` plays it, a
win pays both prizes and a loss comes with battler 0's side out. `battle_doubles_test` replays the 28 records:
**147 of 147 turns the same**, prizes included; 3 replacements the records do not hold are not compared.

**A foe's replacement.** A foe whose trainer has members left is replaced at the turn's end, after the end-of-turn
effects and before the second sort: one draw (from 0x0225705B) whose low bit picks the opponent the AI scores against,
battler 0 for an odd draw and 2 for an even one, then the single battle's pick of the next Pokémon (battle.md, The
trainer's next Pokémon) from that trainer's own party, then the closing pass as on any turn. No "will you switch?"
question comes. Foe 1 comes in before foe 2. The foes are out only when both are down with no member left. The
explainer read the order and the pick (`~/pt-explainer/out/doubles-replacement-O84.txt`,
`multi-replacement-end-O84.txt`, `likely`); the draws and the bit's sense are `confirmed` by the `forest-` cases
(`battle_doubles.py state --forest` saves `multi-forest-interp.dst`, Eterna Forest's 201 and 204 beside Cheryl): all
60 of their turns replay the same, among them each turn in which 201's Wurmple fell and its Silcoon came in. The
sense of the bit is seen only through the draws: Silcoon was the pick either way.

**The partner's replacement.** A partner with members left is replaced the same way, after foe 1 and before foe 2,
from its own party: one draw whose low bit picks the foe the pick scores against, foe 1 (battler 1) for an odd draw and
foe 2 (battler 3) for an even one, the other when that one is down. So for every AI battler an odd draw picks the
lower-numbered opponent. The newcomer counts as coming in on the next turn, as a player's member sent in after a faint
(Pursuit's flag 2 draw, "came in this turn", is taken on that turn). `battle_doubles.py state --barry` saves
`multi-barry-interp.dst`: command 672 with Spear Pillar's Barry 607 and his six Pokémon beside the player, against
the Jubilife pair 414 and 415 (Stunky and Glameow). Its barry cases put Barry's Munchlax at 1 HP (faint, two) or let it fall to the foes' own moves (own), 14
cases. `confirmed`: Barry's pick is Heracross after each even draw (11 cases) and Floatzel after each odd one (3),
as the byte-wide estimate gives (battle.md, The trainer's next Pokémon); 38 of 48 turns replay the same, and the other
10 differ only in battler 0's friendship, which the game raises at a level-up and the engine does not. Controls, each
on the same records: the sense of the bit reversed, 25 of 48; the replacements after the second sort, 30; the
estimate not cut to a byte, 35; the newcomer counted from its own turn, 37.

**The switch-out check.** Before the first AI battler's choice, each of battlers 1, 2 and 3 in that order asks whether
it switches out (0x022241A4; the explainer's
reading, `~/pt-explainer/out/ai-switch-draws.txt`, `likely`). It draws nothing while the foe's trainer has no member
left to send or the foe is held. Otherwise, when the foe has a damaging move super effective against the opponent
across (battler 0 for foe 1, 2 for foe 3) or that opponent's partner, standing ones only, it draws once
(0x02223CA7): 1 in 3 goes on to the absorbing-ability test, which switches only to a reserve whose ability absorbs
the type of the last damaging move that struck the foe. Then each such move draws once (0x02223BC1) and keeps the
foe in 9 times in 10. Stages raised by 4 or more keep it in, then test h of the single battle (battle.md, The
trainer's switch-out test) against the last move that struck it. `confirmed` by count in the `forest-` cases:
Silcoon, with Poison Sting against Turtwig and 201's third member left, draws twice before each of its choices, and
Wurmple, whose only such move is String Shot, draws none (`guess`: the type calculation, 0x02254FA8, gives a move of
power 0 no effectiveness; `~/pt-explainer/out/ai-switch-draws-2.txt`). The record files these draws under the turn
they open. The engine refuses a switch to an absorbing reserve and a test h that would draw; which opponent is
"across" is a `guess`. That every check comes before the first choice is `confirmed` by the barry cases: Barry's
Heracross, with Close Combat super effective against Glameow, draws its two before foe 1's choice; with each check
just before its own battler's choice, 33 of the 48 turns replay the same instead of 38.

**Command 229 under the companion.** While Eterna Forest's companion walks with the player (flag 0x961 set, its
trainer in variable 0x403F, Cheryl 608), 229 puts that trainer in the parameter block as the partner. With two
enemies the battle is then this one, type 0x4B: `229 204 205` gave the player's Turtwig, 204's Pachirisu, Cheryl's
Chansey (level 20) and 205's Abra as battlers 0-3; with the flag clear the same command is type 0x13, a double
battle beside nobody. With one enemy the partner is in the block but the battle stays a single one, type 1, two
battlers. `confirmed` by `battle_doubles.py companion` (the parameter block as the trainer loader 0x02079170 starts,
and the battlers at the first enemy choice). The engine plays a partner with one enemy as the single battle
(`sim::wild::beginTrainer`). In the field, with the player at (38, 67) between 201 and 204, both see the player and
229 gives type 0x4B with trainers (201, Cheryl, 204); with 204 beaten, 201 alone is seen and the battle is type 1
with Cheryl in the block. `confirmed` by `tools/harness/field_sight_companion.py`. Play does the same: both are seen
and the multi battle beside Cheryl is played to its end, and with 204 beaten 201 fights a single battle
(`tests/play_companion_test.cpp`). `confirmed`: the `forest-own` cases, the two foes and Cheryl with their own moves
(Pachirisu's Bide, Quick Attack, Charm and Spark; Chansey's Soft-Boiled, Refresh and Egg Bomb): 8 cases, 48 of 48
turns and 144 enemy choices the same.

## Two single trainers

Two trainers of battle kind 0 who see the player at once, or a script's 229 with two enemies, fight together when no
companion walks along: battle type 0x13, the player's first two able members as battlers 0 and 2, the first trainer's
Pokémon as battler 1 and the second's as 3. `battle_doubles.py state --pair` saves `pair-forest-interp.dst`: `229 201
204` with flag 0x961 clear and three Turtwigs in the party. Its `pair-` cases are plain turns, a foe down on either
side, a player's battler down alone or beside foe 1, foe 1's trainer sending its second and third members, and wins.

- **A turn** is the double battle's: both player battlers are asked, and foes 1 and 3 choose with the double battle's
  AI.
- **Each foe is its own trainer's**, as in a multi battle: its flags with 0x80, its party and its replacement (Multi
  battles: a foe's replacement). When a trainer's last Pokémon is down its place stays empty beside the other's.
- **A player's replacement.** The turn's first closing sort is made with the battler down; then the foes' replacements'
  draws, the wait for the pick, and the second sort, the closing pass and the last sort with the newcomer in. The one
  trainer's double battle makes both sorts and two more before the wait (Double battles: a replacement).
- **A move with both foes down.** When a trainer's last is down and the other's falls with a member left, a player's move
  aimed at one foe later in the turn takes its PP and draws for the retarget once, then makes only its closing pass
  (the `pair-win` cases, turn 3).
- **Experience** is the double battle's: each standing player battler takes its share as a foe falls.
- **The end.** The battle is won when both foes are down with no member left on either side. A win pays both trainers'
  prizes.

`confirmed`: 167 of 167 turns of the 28 `pair-` cases replay the same in `battle_doubles_test`, prizes and experience
included.

**The engine.** `BattleState::twoTrainers`; `twoFoes` is true for this battle and a multi battle. `sim::wild::
beginTrainer` begins it for two different enemies with no partner, and refuses fewer than two able members. The sight
test (trainer-sight.md) gives both trainers when the player has two able members, and play fights Route 207's trainers
34 and 35 so (`tests/play_field_test.cpp`, `twoTrainersTogether`) and Spear Pillar's grunts 521 and 527 by their script
(`spearPillarGrunts`).

### The foes' bag items

- **Two single trainers** each have their own bag, count and party: battler 1's trainer's items are in the AI's work area
  at + 0x39C with the count at + 0x3CD, battler 3's at + 0x3A4 and + 0x3CE. A foe looks at its own by the single
  battle's rules ([battle.md](battle.md#the-trainers-items)) as it comes to choose, and one that uses an item makes no
  draw for a move. Both may use one in a turn.
- **The turn.** The foes that use an item act before every move, whatever the moves' priorities. The first sort compares
  them with each other by speed and the others with each other, a tie drawing as always, but never one of them with one
  of the others. Each one's action then heals its battler, picks one of the player's battlers with a draw (none when
  only one stands), which nothing reads, and makes one pass.
- **A multi battle's foes have no bags.** Trainers 261 and 319, and 542 and 892, whose records have items, begin beside a
  partner (command 672) with both bags and counts at 0. The partner has no place for a bag.
- **Battle kind 2.** No trainer of the ROM has both it and a bag item, so the engine refuses the pair.

`confirmed`: the bags and counts by `battle_doubles.py bags`, and the turns by its `pair-items-` cases, which write the
bags: 204 of 204 turns replay the same. Multi battles are two battles read at the first choice, with nothing run on.
