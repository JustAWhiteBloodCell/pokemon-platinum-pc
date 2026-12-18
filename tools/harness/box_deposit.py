"""The box app's deposit and withdraw (docs/re/boxes.md), from the house state of script_commands.py: the test-bed
script after 73 is rewritten to give Pokémon with 150 (387 and 390, then, for the full party, four more 390s), then
`171 0` (deposit) and `171 1` (withdraw). The keys follow the app: the deposit opens on party slot 0 (two columns,
Right is slot 1); A, then A on STORE, then A on the box chooser's first box; B asks "Continue Box operations?", and
Down and A on No closes it. The withdraw opens on box slot 0; A, then A on WITHDRAW. After each step the party's
personalities (save section 2) and box 1 slot 0's (section 37 + 4) are read. Checked:
a. depositing party member 1 of 2 puts it in box 1 slot 0, as the store's A is pressed, before the app closes;
b. the last member is refused (the party stays; the game shows "That's your last Pokémon!");
c. withdrawing box 1 slot 0 puts it at the party's end and empties the slot;
d. with six in the party (box 1 slot 0 given the first member's boxed form as 171 starts), the withdrawal is refused
   and both stay.
About 1 min. usage: run.sh box_deposit.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
PARTY, BOXES = 2, 37  # save sections
PARTY_COUNT, PARTY_FIRST, PARTY_ENTRY, BOX_FIRST, BOXED = 4, 8, 0xEC, 4, 0x88
GIVE, BOXES_COMMAND, END = 150, 171, 2
DEPOSIT, WITHDRAW = 0, 1
TAKEN = 0x800D
OPENED = 240  # frames from the press that runs the script until the app reads the pad


def section(nds: Nds, n: int) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n)


def state(nds: Nds) -> tuple[list[int], int]:
    party = section(nds, PARTY)
    count = nds.u32(party + PARTY_COUNT)
    return ([nds.u32(party + PARTY_FIRST + PARTY_ENTRY * i) for i in range(count)],
            nds.u32(section(nds, BOXES) + BOX_FIRST))


def keys(nds: Nds, plan: str) -> None:
    for part in plan.split(","):
        key, frames = part.split(":")
        if key != "none":
            nds.hold(key)
            nds.run(4)
            nds.hold()
            nds.run(int(frames) - 4)
        else:
            nds.run(int(frames))


def start(nds: Nds, species: list[int], modes: list[int]) -> None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    script = b"".join(words(GIVE, s, 5, 0, TAKEN) for s in species)
    script += b"".join(words(BOXES_COMMAND) + bytes([m]) for m in modes) + words(END)

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    nds.hook("exec", sc.handler(nds, 73), on73)
    keys(nds, f"a:{OPENED}")
    nds.hook("exec", sc.handler(nds, 73), None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    start(nds, [387, 390], [DEPOSIT, WITHDRAW])
    (first, second), _ = state(nds)
    keys(nds, "right:30,a:40,a:40,a:60")
    party, box = state(nds)
    check("a. deposit member 1", party == [first] and box == second, (party, hex(box)))
    keys(nds, "left:30,a:40,a:40,none:60,a:60")
    party, box = state(nds)
    check("b. the last member refused", party == [first] and box == second, (party, hex(box)))
    keys(nds, f"b:60,down:20,a:60,none:{OPENED},a:40,a:60")
    party, box = state(nds)
    check("c. withdraw box 1 slot 0", party == [first, second] and box == 0, (party, hex(box)))

    # Six in the party, and box 1 slot 0 given the party's first entry's boxed form as 171 starts.
    def on171(addr, size):
        nds.write(section(nds, BOXES) + BOX_FIRST, nds.read(section(nds, PARTY) + PARTY_FIRST, BOXED))

    nds.hook("exec", sc.handler(nds, BOXES_COMMAND), on171)
    start(nds, [387, 390, 390, 390, 390, 390], [WITHDRAW])
    nds.hook("exec", sc.handler(nds, BOXES_COMMAND), None)
    full, boxed = state(nds)
    keys(nds, "a:40,a:60,none:60")
    party, box = state(nds)
    refused = party == full and box == boxed and len(party) == 6
    check("d. a withdrawal into six refused", refused, (len(party), hex(box)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
