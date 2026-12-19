"""Command 511 (script-commands/500-599.md, Command 511), from the house state of script_commands.py: the Pokédex's
seen bits for the 18 species 511 lists are set for the ones a case names and cleared for the rest as 73 starts; then
`511 A 0x8004 0 0` and a cry. The test-bed script's bank has N entries: an entry past it calls the game's error
routine. Checked: with none seen, the first A that errors is N; with one seen, A = N - 1 errors too (entry A + n), and
with none it does not; with none seen and A = 0 the script waits for the message (no cry in 60 frames without a
press). The explainer read the command (sweep-refused-b1.txt). About 2 min.
usage: run.sh script_seen_legends.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dex_list as dl  # noqa: E402
import script_party_dex as pd  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LEGENDS = (150, 151, 249, 250, 251, 382, 383, 384, 385, 386, 483, 484, 487, 489, 490, 491, 492, 493)


def ran(nds: Nds, first: int, seen=()) -> dict:
    def at73(n: Nds) -> None:
        for s in LEGENDS:
            dl.bit(n, dl.SEEN, s, s in seen)

    log = pd.ran(nds, words(40, 0x8004, 7, 511) + bytes([first]) + words(0x8004, 0) + bytes([0]) +
                 words(76, 25, 0, 2), 511, at73=at73, frames=60)
    return {"error": any(e[0] == "error" for e in log), "cry": any(e[0] == "cry" for e in log)}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    first = next((a for a in range(1, 40) if ran(nds, a)["error"]), None)
    check("the bank's end: the first A that errors with none seen", first is not None, first)
    if first is None:
        return 1
    check(f"none seen, A = {first - 1}: no error", not ran(nds, first - 1)["error"], first - 1)
    for seen in ((150,), (493,), (151, 384)):
        got = ran(nds, first - len(seen), seen)
        check(f"{list(seen)} seen, A = {first - len(seen)}: entry {first} errors", got["error"], got)
    got = ran(nds, 0)
    check("A = 0: waits for the message", not got["error"] and not got["cry"], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
