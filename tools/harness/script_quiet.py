"""Command 81, stopping the music (script-commands/000-099.md, Command 81), from the house state of
script_commands.py: as the
test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's commands and a cry. The sequences playing are the
bits of the word at [0x021CEB80] + 4 (script_sound.py); the music's bit is the one set as found, before 73 (the
sounds 73 and the cry play take others). Checked, each from a fresh load:
- as found, the field's music plays (its bit set) all along;
- `81 0` and `81 0x1234`: the music's bit is clear from 81's frame on, for the next 120 frames, and the cry comes in
  81's frame;
- `81 0`, then `190` to zone 411 (another music) at (5, 6): after the warp the music plays again;
- `81 0`, then `190` to the house's own zone 412: after the warp the music plays again.
About 2 min. usage: run.sh script_quiet.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

WORK = 0x021CEB80


def played(nds: Nds, patch: bytes | None, after: int = 120, music: int = 0) -> tuple:
    """The frames of 81 and of the cry, and for each frame from 81's (or 73's) on, whether the `music` bit is set
    (with `music` 0: the bits set on the first frame, as found)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, bits = [0], [], []

    def on73(addr, size):
        log.append(("73", frame[0]))
        if patch is not None:
            nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 81): lambda a, n: log.append(("81", frame[0])),
             sc.CRY: lambda a, n: log.append(("cry", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        word = nds.u32(nds.u32(WORK) + 4)
        if not music:
            music = word
        bits.append(word & music != 0)
        cry = next((g for k, g in log if k == "cry"), None)
        if cry is not None and f >= cry + after:
            break
        if patch is None and log and f >= log[0][1] + after:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((g for k, g in log if k == "81"), next((g for k, g in log if k == "73"), None))
    cry = next((g for k, g in log if k == "cry"), None)
    return start, cry, bits[start:] if start is not None else [], music


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    start, _, bits, music = played(nds, None)
    check("as found, the music plays", bool(bits) and all(bits) and music, (start, hex(music), len(bits)))
    for v in (0, 0x1234):
        start, cry, bits, _ = played(nds, words(81, v), music=music)
        check(f"81 {v:#x}", cry == start and bits and not any(bits), (start, cry, len(bits), bits.count(True)))
    for zone in (411, 412):
        start, cry, bits, _ = played(nds, words(81, 0) + words(190, zone, 0, 5, 6, 1), after=30, music=0xFFFF)
        at_cry = bits[cry - start:] if cry is not None else []
        check(f"81, then 190 to {zone}", cry is not None and not bits[0] and at_cry and all(at_cry[-10:]),
              (start, cry, len(bits), [i for i, b in enumerate(bits) if b][:1], bits.count(True)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
