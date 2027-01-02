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
