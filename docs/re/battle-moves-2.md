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
