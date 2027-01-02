# Battles: move effects, part 4

More move effects the engine plays, as measured: what the trainers past the League use. [battle-moves.md](battle-moves.md) holds
the conventions; the battle states, the battler layout, the generator and the terms are in [battle.md](battle.md).

## Spikes

**Effect 112** (Spikes 191, Ground, status, accuracy 0) lays a layer on the foes' side, as
[Toxic Spikes](battle-moves-3.md#toxic-spikes) does. Source: `~/pt-explainer/out/ai-effects-after-league.txt`, part 4.

| Rule | Value |
|---|---|
| Draws | none in a single battle; in a double battle the foe picker's one, as Stealth Rock, whether it takes or not |
| Passes | one if it takes and one at the end |
| Fails | at three layers |
| Its target down after a confused self-hit | as Toxic Spikes: it goes on, with one draw if it takes |
| Rapid Spin | clears every layer ([battle-moves.md](battle-moves.md#rapid-spin)) |

What a Pokémon that comes in onto the layers loses, with no draw and at least 1:

| Layers | Share of the maximum HP |
|---|---|
| 1 | 8 |
| 2 | 6 |
| 3 | 4 |

| Rule | Value |
|---|---|
| No loss | a Flying type, Levitate or Magic Guard: the `hazard-` cases ([battle-moves-3.md](battle-moves-3.md#onto-what-lies-on-a-side)) |
| Order with the others | Toxic Spikes, Spikes, Stealth Rock (`likely`: it changes no number) |
| Refused | Gravity, and a faint from it but by Healing Wish; in play the newcomer then stands unhurt (`guess`) |

The AI:

| Flag | Score |
|---|---|
| 0 | -10 with three layers on the target's side, or with no member there left to come in |
| 2 | as Stealth Rock: a draw at 128 for +1, and after a pass, when the AI knows Roar or Whirlwind, a draw at 64 for +1 (the lay-flag2 cases) |

`confirmed`:

| Cases | Tool | Setup | Turns the same |
|---|---|---|---|
| spikes- | `battle_turns.py` | each side laying four times and more, the trainer's choice of it with and without a member of the player's behind, and beside Roar | 243 of 243 |
| spikes-in | `battle_turns.py` | the player's Spikes at a trainer's lead confused at 3 HP, and its next onto the layers | 48 of 48 |
| spikes-foes | `battle_doubles.py` | Spikes beside Tackle for both foes, a player's battler falling and its next coming in | 48 of 48 |
| spikes-player | `battle_doubles.py` | the same for the player's battlers at whole foes | 32 of 32 |

| Engine changed | spikes- | spikes-foes | spikes-player |
|---|---|---|---|
| it fails at two layers | 174 of 194 | 47 of 48 | 28 of 32 |
| it never fails | 207 of 221 | 48 of 48 | 14 of 32 |
| no loss as one comes in | 206 of 213 | 46 of 48 | 32 of 32 |
| an eighth whatever the layers | 224 of 228 | 47 of 48 | 32 of 32 |
| without flag 0's -10 at three layers | 231 of 236 | 48 of 48 | 32 of 32 |
| without flag 0's -10 with no member behind | 153 of 168 | 46 of 48 | 32 of 32 |
| without the foe picker's draw | | 41 of 48 | 2 of 32 |

## Healing Wish

**Effect 220** (Healing Wish 361, Psychic, status, accuracy 0, on the user). Source: `~/pt-explainer/out/ai-effects-after-league.txt`, part 2.

| Rule | Value |
|---|---|
| Fails | with no member on the user's side to come in |
| Draws | none of its own |
| Effect | the user falls; its side sends its next in the same turn, as Baton Pass does: the player picks, the trainer's AI by its own rule |
| The newcomer | meets what lies on its side first; if it still stands its status goes and its HP is whole |
| The experience for a foe that falls by it | given as the foe falls, before the next comes in |
| Refused | in a double battle, a foe's and a multi battle's partner's; no trainer of battle kind 2 has the move |

The AI:

| Flag | Score |
|---|---|
| 0 | -20; -30 when no member could use it: none able to come in, or nobody fallen, hurt or, among those able to come in, with a status |
| 2, own HP of 80% or more, before the target | a draw at 192 for -5, and nothing more |
| 2, else above 50% | a draw at 50 for -1, and nothing more |
| 2, else | a draw at 192 for +1; after a pass, without a super-effective move of its own, a draw at 192 for +1, and with [a stronger member behind](battle-moves.md#u-turn) one at 128 for +1 |
| 2, at 30% or less, after that | a draw at 128 for +1 |

The member's estimate takes the same-type boost by the types of the battler that is out, not by its own: the hwgrid cases. Whether its level
or anything else is the other's too was not run (`guess`: its own).

`confirmed`, `battle_turns.py`:

| Cases | Setup | Turns the same |
|---|---|---|
| hwish- | the player's and the trainer's, first or second, a hurt, burnt or whole newcomer, onto each hazard, with nobody behind; the trainer's choice under flags 0x01 and 0x07 at three shares of its HP | 367 of 367 |
| hwrocks- | onto rocks and spikes before a foe that hits | 36 of 36 |
| hwlow- | the choice at 45% and 25% of its HP, with and without a super-effective move and a stronger member | 240 of 240 |
| hwstrong- | the choice beside six members of other strengths | 180 of 180 |
| hwgrid- | four moves of its own by five members, with moves of either one's type | 400 of 400 |

| Engine changed | Cases | Turns the same |
|---|---|---|
| the newcomer not healed | hwish- | 304 of 328 |
| without flag 2's term | hwish- | 214 of 253 |
| without the draw at 30% or less | hwlow- | 120 of 144 |
| a super-effective move does not matter | hwlow- | 193 of 206 |
| no member ever stronger | hwstrong- | 92 of 115 |
| the boost by the member's own types | hwgrid- | 357 of 369 |
| no boost for a member | hwgrid- | 379 of 385 |

**In a double battle** the player's plays the same, the newcomer in the place of the one that fell. `confirmed`: `battle_doubles.py`'s wish
cases, either battler with a hurt third member behind it, onto Stealth Rock, and with nobody behind: 22 cases, 62 of 62 turns the same.
With the newcomer not healed 44 of 62, and with a draw of the move's own 33 of 62.

## Gastro Acid

**Effect 239** (Gastro Acid 380, Poison, status, accuracy 100). Source: `~/pt-explainer/out/ai-effects-after-league.txt`.

| Rule | Value |
|---|---|
| Draws | the accuracy draw |
| Fails | at a miss, a substitute, Multitype, or a target under it already |
| Effect | bit 0x200000 of the target's move-effect word; while it is set the battler has no ability |
| The ability byte | keeps its value, and Role Play writes its copy there, but nothing reads it |
| Ends | as its battler switches out; Baton Pass hands it on |
| Passes | one if it takes and one at the end |

The AI:

| Flag | Score |
|---|---|
| 0 | -10 at a target under it already; -10 at the abilities Worry Seed's load is for (the gastro-ai cases have Insomnia and Truant) |
| 2 | a draw at 64 for +1; after a pass, at a target's HP of 70% or less, a draw at 128 for -1, then -1 at 50% or less and -1 at 30% or less |

`confirmed`: `battle_turns.py`'s gastro cases: between hits that Levitate, Thick Fat, Static, Speed Boost,
Pressure, Huge Power, Guts, Truant and Shed Skin change; at a substitute, Multitype and twice; beside Worry Seed and Role Play; through Baton
Pass and a switch; and a trainer's choice of it under flags 0x01 and 0x07 at four shares of the target's HP: 436 of 436 turns the same.

| Engine changed | Turns the same |
|---|---|
| the ability kept | 131 of 218 |
| it takes a second time | 337 of 375 |
| it takes at Multitype | 418 of 423 |
| Role Play's copy works | 406 of 414 |
| without flag 2's term | 318 of 348 |

## Snatch

**Effect 195** (Snatch 289, Dark, status, priority 4). Source: `~/pt-explainer/out/ai-effects-after-league.txt`.

| Rule | Value |
|---|---|
| Draws | none |
| Fails | when its user is the last to act this turn |
| Takes | the next move this turn with bit 0x08 of its flags: the moves a battler uses on itself or its side |
| The move taken | played as the snatcher's own; the one that used it spends the PP; no pass more than the move's own |
| A mover with Pressure | costs the snatcher one more PP of Snatch, and only when it takes a move |
| In a double battle | the same, from the other side's battlers and from its user's partner; a move taken can be taken from the taker by another that waits |

The AI has no term under flag 0. Flag 2, in order:

| Step | Score |
|---|---|
| its battler's first turn in | a draw at 150 for +2, and nothing more |
| else | a draw at 30 to go on |
| the target not first, its own HP whole and the target's 70% or more | a draw at 60 to go on |
| the target first, at 25% or less, seen healing itself | a draw at 150 for +2, and nothing more |
| the target first, at 25% or less, else | a draw at 230 for +1, and nothing more; else on |
| last | a draw at 30 for -2 |

`confirmed`: `battle_turns.py`'s snatch cases: a wild Pokémon's Snatch before 23 moves the player uses on itself and three it does not, the player's
before the same and before another Snatch, with Pressure on either side, and a trainer's choice of it under flags 0x01 and 0x07: 336 of 336
turns the same, and two with Conversion refused, which the engine does not play. It takes one move and no more.

`confirmed` in a double battle: `battle_doubles.py`'s snatch cases: one or both foes before the player's Swords Dance and Recover, the foes'
order turned, a move of the partner's on either side, Reflect, and movers with Pressure: 32 cases, 64 of 64 turns the same.
With a partner's move never taken 32 of 64, and with a taken move never taken again 48 of 64.

| Engine changed | Turns the same |
|---|---|
| a pass more for the move taken | 194 of 252 |
| it takes as the last to act | 330 of 334 |
| Pressure costs nothing more | 30 of 34, the player's cases |
| without flag 2's term for the first turn | 246 of 266 |

## Grudge

**Effect 194** (Grudge 288, Ghost, status, accuracy 0). Source: `~/pt-explainer/out/ai-effects-after-league.txt`.

| Rule | Value |
|---|---|
| Draws | none |
| Passes | one if it takes and one at the end |
| Effect | a mark on its user, which ends as the user acts again |
| A foe's move that fells the marked battler | its PP goes to 0 |
| Leaves the PP | a faint from a status; Struggle (`likely`: its slot is most often empty already) |
| The AI | no term under flags 0 to 2 |

`confirmed`: `battle_turns.py`'s grudge cases, the user felled by Tackle, Ember, Double Slap, Struggle and its burn, the player's user and the
trainer's with a next behind it, a second use, and the trainer's choice of it under flags 0x01 and 0x07: 68 of 68 turns the same.

| Engine changed | Turns the same |
|---|---|
| the PP kept | 51 of 61 |
| it fails each time | 12 of 38 |
| the mark stays as the user acts | 44 of 57 |

## Psycho Shift

**Effect 234** (Psycho Shift 375, Psychic, status, accuracy 90). Source: `~/pt-explainer/out/ai-effects-after-league.txt`.

| Rule | Value |
|---|---|
| Draws | the accuracy draw |
| Fails | at a miss, a substitute, a target with a status, or with none of the user's own |
| Kept off | as the status would be: by type, by ability, by Safeguard. The user then keeps its status |
| An ability that kept it off | is known to the AI from then on |
| Else | the target has the status, bad poison with its counter at 0, and the user has none |
| Synchronize on the target | gives the status back, bad poison as plain (`likely`), with no pass |
| Passes | one if it takes and one at the end |
| Refused | its user asleep |

The AI, flag 0: -10 with no status of its own, at a target with one or under Safeguard, or at a type or a known ability that keeps the status
off. Flag 2 (`likely`: no record): -10 with no status of its own, else a draw at 128, and after a pass +1 at a target's HP of 30% or more.

`confirmed`: `battle_turns.py`'s shift cases, the player's with each status but sleep, freeze and with none, at a target with a status, of a type or with
an ability that keeps it off, with Synchronize, under Safeguard and behind a substitute, and a trainer's choice of it under flag 0: 228 of
228 turns the same.

| Engine changed | Turns the same |
|---|---|
| the user keeps the status it gave | 177 of 199 |
| Synchronize gives nothing back | 223 of 226 |
| it passes Safeguard | 222 of 225 |
| the ability that kept it off not known after | 221 of 225 |
| without flag 0's term | 165 of 186 |

## Blaze Kick

**Effect 200** (Blaze Kick 299, Fire, physical, accuracy 90): a hit with its critical stage one higher, then the burn chance of its table's
byte, as Cross Poison's poison. Source: `~/pt-explainer/out/frontier-moves-1.txt`. `confirmed`: `battle_turns.py`'s blaze cases, by either
side, at Fire, Grass and Normal types and at a substitute, and the trainer's choices below: 192 of 192 turns the same.

The AI, flag 2: nothing at a target it hurts half or less; a draw at 128 for +1 at one it hurts double; at any other two such draws, the
second only if the first passes.

Without the higher critical stage 174 of 182; without flag 2's term 144 of 156.

## Triple Kick

**Effect 104** (Triple Kick 167, Fighting, physical, power 10, accuracy 90). Source: `~/pt-explainer/out/frontier-moves-2.txt`.

| Rule | Value |
|---|---|
| Strikes | three, with no draw for their number, at power 10, 20 and 30 |
| Each strike's draws | the critical hit, the random factor, the accuracy |
| A miss at the first | the move misses |
| A miss at a later one | ends the move; what the strikes before it took stays |
| No Guard | makes the first strike sure, not the later ones |
| Passes | one after each strike but at a fallen target, a later one that misses too, and one at the end |
| A type it cannot touch | the first strike's draws and no more, as for a multi-hit move |

The AI has no term of its own for it, and estimates it as one strike of power 10.

`confirmed`: `battle_turns.py`'s triple cases, by either side, at Rock and Ghost types, a substitute, Protect, Static, a lowered accuracy, No
Guard and a target it fells, and the trainer's choices: 274 of 274 turns the same.

| Engine changed | Turns the same |
|---|---|
| every strike at power 10 | 81 of 141 |
| No Guard for every strike | 262 of 266 |
| one accuracy draw | 70 of 131 |

## What the trainers past the League choose

The trainer AI's terms for moves whose play is on other pages, past those its flags have for every move. Source:
`~/pt-explainer/out/ai-effects-after-league.txt`; Haze's were found by the runs. "Draw N, +k" is a draw that adds k at N or more; "the AI
first" is the order test of [Payback](battle-moves.md#payback), with its draw at equal speeds, which then never puts the target first.

| Move (effect) | Flag 0 | Flag 2 |
|---|---|---|
| Tail Glow, Nasty Plot (53) | as any raise | as Growth, with Special Attack |
| Destiny Bond (98) | none | -1; then, the AI first: at 70% of its HP or less draw 128, +1; at 50% or less again; at 30% or less draw 100, +2. That it is bonded changes nothing |
| Encore (90) | -8 at a target encored | the AI first and the target's last move on the list below: draw 30, +3; else -2. At a target under Disable the draw, whatever the order (`likely`) |
| Roost (214) | -8 at full HP | as Recover |
| Recover, Roost at a target seen using Snatch | | before the last draw one more, which ends the block below 100 (`likely`: no case reached it) |
| Magnet Rise (252) | as under flag 0 alone | below 50% of its HP nothing; +1 at a target seen using Earthquake, Fissure or Earth Power (`likely`: the runs show only that this keeps no draw back); then +1 at a Ground type, else draw 128, +1 |
| Toxic, Leech Seed (33, 84) | their own | after their own terms: knowing Protect, Detect, Endure or a move of effect 14, draw 60, +2 |
| Eruption, Water Spout (190) | none, not even at a type it cannot touch | -1 at a target it hurts half or less, or whose HP is 50% or less, or 70% or less with the target first. No estimate under flag 1 |
| Super Fang (40) | -10 at a type it cannot touch | -1 at a target's HP of 50% or less. Nothing under flag 1 |
| Present (122) | -10 at a type it cannot touch | none. Nothing under flag 1 |
| Thief, Covet (105) | none | -2; at a target whose item the AI has seen and wants, draw 50, +1 |
| Haze (25) | -10 when no stage of its own is below 0 and none of the target's above | with a stage of its own at +3 or more, or one of the target's at -3 or less: draw 50, -3. Then, with a stage of its own at -3 or less, or one of the target's at +3 or more: draw 50, +3; else draw 50, -1 |

Encore's list, by effect: 8, 10 to 13, 25, 28, 30, 33, 35, 37, 40, 49, 50, 54, 66, 67, 84, 85, 90, 93, 94, 102, 106, 107, 111, 113 to 116, 118,
120, 124, 136, 137, 142, 143, 148, 158, 160 to 162, 164, 165, 167, 172, 174, 177, 178, 181, 184, 188, 191 to 194, 199, 201, 210, 212, 213, 215,
216, 220, 222, 223, 225, 226, 233, 234, 236, 238 to 240, 243, 244, 247, 250 to 252, 259 (`likely`; Swords Dance, Splash and Tackle run).

`confirmed`, but where a row says else, by `battle_turns.py`, a trainer's choice under flags 0x07 beside one other damaging move:

| Cases | Setup | Turns the same | Without the flag 2 term |
|---|---|---|---|
| plot-ai | four shares of its HP; Special Attack at +3, +6 | 140 of 140 | 20 of 53 |
| bond-ai | four shares, first and second | 160 of 160 | 18 of 58 |
| encore-ai | after Swords Dance, Splash, Recover and Tackle, first and second | 160 of 160 | 25 of 65 |
| roost-ai | three shares, first and second, and Roost before | 192 of 192 | 126 of 144 |
| rise-ai | two shares, a Ground type, Earthquake seen | 96 of 96 | 32 of 48 |
| stall-ai | beside Protect, with a damaging move or none, at two shares of either's HP | 144 of 144 | 0 of 48 |
| spout-ai | three shares of the target's HP, first and second, a Water type | 128 of 128 | 74 of 93 |
| haze-ai, haze-far | stages from -3 to +3 on either side | 192 of 192 | 0 of 120; with +2 for +3 81 of 96, with -2 for -3 82 of 96 |
| thief-ai | no item, a Choice Scarf or a berry not seen | 72 of 72 | 15 of 37 |
| fang-ai | two shares of the target's HP, a Ghost type | 104 of 104 | 87 of 92 without flag 0's |
| present-ai | a Ghost type, low HP | 80 of 80 | 64 of 69 without flag 0's |

**Refused:** Thief under flag 2 at a target that holds an item it wants, but a berry: with Leftovers that had healed it, the game drew once
more. What makes the AI see an item is not kept. Super Fang and Present at Wonder Guard.
