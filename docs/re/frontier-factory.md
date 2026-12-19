# The Battle Factory

The Battle Factory's rules as the Frontier engine runs them: its work block, its draws and its commands. The scene is
3 (fr_script.narc file 1, message bank 365; [frontier-scripts.md](frontier-scripts.md), Scenes), which zone 562's
script starts with 708. Where to look came from the explainer (`~/pt-explainer/out/factory-battle-setup.txt` and
`frontier-factory.txt`, `likely`); each claim below says how it was checked.

## The commands' numbers

Command 92 runs the work set-up (0x022339B4), 93 with 0 runs the new set (0x02233BAC), and 103 runs the switch of
sub-functions (0x02233510). `confirmed` by an exec hook on each routine while the scene ran from the house state of
`script_commands.py` (the trace logged 108, 92, the set-up, 103, 103, 93, the new set, in that order).

## A new set

What 93 0 writes to the work block W (its first argument), with every draw `rand` the field LCG's high half
(`confirmed` by `tools/harness/frontier_factory_set.py`, on Level 50, singles, no streak, no trade, with the LCG
pinned to three values as the routine starts; every part matched):

| Step | What | Where |
|---|---|---|
| 1 | 14 trainers, each lo + rand % (hi - lo), drawn again on a repeat: positions 6 and 13 from (100, 119), the others from (0, 99) | W + 0x18, u16 each |
| 2 | Six rental sets, each 150 - rand % 150 (sets 1-150), drawn again when the set's species or item (bytes 0 and 0xC of the set, [frontier-sets.md](frontier-sets.md)) is an earlier pick's | W + 0x254, u16 each |
| 3 | Their IVs: 0 | W + 0x260, a byte each |
| 4 | Their records, 0x38 bytes each: for each set, an OT (two draws, low half first) and a personality (two draws, again until its nature, personality % 25, is the set's and it is not shiny with that OT) | W + 0x280 |
| 5 | Slot 4, then slot 5, swaps places with slot rand % 6 (set and record) | |
| 6 | Three foe sets for the first trainer, drawn as in step 2, and also again on any rental's species or item | W + 0x3D2, u16 each |

The personality at record + 0x10 matched for every slot. The OT at record + 0xC matched for every slot but one, the
first pick, in each case moved by the step 5 swaps (`guess`: the swap does not move all of the record); it is not
checked.

The ranges for later rounds and for the Open Level, and the promotion of the last picks by the trade count, are the
explainer's reading and not run (factory-battle-setup.txt part 2): with no set cleared and no trade, every pick here
comes from the first row.
