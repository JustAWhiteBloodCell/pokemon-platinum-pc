# Battles: move effects, continued

More move effects the engine plays, as measured: [battle-moves.md](battle-moves.md) holds the rest and its
conventions. The battle states, the battler layout, the generator and the terms are in [battle.md](battle.md).

## Miracle Eye

**Effect 216** (Miracle Eye 357) makes no draw and never fails, a second use too: it sets bit 0x00400000 of the
target's move-effect word, with a pass for its message and one at its end, as Foresight. Against a marked target a
raised evasion counts as neutral in the accuracy draw; a lowered one still counts. The trainer's AI under flag 0
scores it −10 at a target already marked. Under flag 2: at a Dark target (either type) a draw at 80, and past it a
second at 80 for +2; at a target with its evasion at +3 or more one draw at 80 for +2; at any other target −2.
`confirmed`: `battle_turns.py`'s eye cases, the player's Miracle Eye every turn against the trainer's Tackle, and the
trainer's beside Tackle under flags 0x01, 0x05 and 0x07 at the player's Pokémon as it is, made Dark, or with its
evasion at +3: 40 cases, 200 of 200 turns the same. Without flag 2's block, 84 of 108; with the evasion counted, 164
of 175; without flag 0's −10, 112 of 137; with one draw at a Dark target, 163 of 171. A Psychic move at a marked Dark
target (the explainer reads that the chart's Dark row of 0 is skipped, `likely`) and a double battle are refused.

## Worry Seed

**Effect 247** (Worry Seed 388, Grass, status, accuracy 100, at one chosen battler) makes the target's ability
Insomnia. After the accuracy draw it fails at Truant, Multitype or a target holding the Griseous Orb (item 112); a
target that already has Insomnia takes it again. A pass if it takes, and one at the end; no draw
(`~/pt-explainer/out/effect-247.txt`). The ability stays until the battler leaves (`guess`).

Flag 0, `likely` from the explainer (no record's choice turns on it): it loads the target's ability, and Truant,
Insomnia, Vital Spirit or Multitype give -10; so does a sleeping target not seen using Sleep Talk or Snore
(battle.md, The AI's seen moves).

`confirmed`: `battle_doubles.py`'s worryseed cases, the same shape as Payback's: 72 of 72 turns the same. Without the
ability change, 61 of them are the same.

Flag 2 (`~/pt-explainer/out/flag2-batch-247.txt`): at its own HP of 50% or more a draw at 128 for +1, then a draw at
64 for +1; nothing ends it early. `confirmed`: `battle_turns.py`'s worry cases, the trainer's Worry Seed beside Tackle
under flags 0x05 and 0x07 at 200, 100 and 40 of its 200 HP: 23 cases, 138 of 138 turns the same. Its +1 first at a
target seen using Rest is refused: Rest leaves the target asleep, where Worry Seed itself is refused.

**Not measured:** a sleeping target (refused: whether and when it wakes); a substitute.
