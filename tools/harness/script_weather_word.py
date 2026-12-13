"""Commands 789 and 694 (script-commands/700-799.md, Command 789; script-commands/600-699.md, Command 694), from the
house state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to the case's
command, a cry and 2. Checked, each from a fresh load:
- `789 0x4080` sets 0x4080 to block 0's u16 at + 0x12E6 (the location block + 0x66, the zone's weather by the
  explainer's reading): 0 as found, 0x1234 when written there first;
- `694 0 0` sets bit 0x40000 of the status word of person 0 (the mother, object record 1) and changes no other bit;
  `694 0 1` after it clears it; `694 255 0` sets the player's; each in its frame.
About 30 s. usage: run.sh script_weather_word.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
WEATHER_AT = BLOCK0 + 0x12E6
TARGET_AT = BLOCK0 + 0xDAC + 2 * (0x4080 - 0x4000)
RECORD = 0x128
HELD_BIT = 0x40000


def ran(nds: Nds, patch: bytes, weather=None) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        if weather is not None:
            nds.w16(WEATHER_AT, weather)
        got["status"] = [nds.u32(sc.PLAYER_RECORD + RECORD * i) for i in range(2)]
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0) + words(2))

    def cry(addr, size):
        got.setdefault("cry", (frame[0], nds.u16(TARGET_AT), [nds.u32(sc.PLAYER_RECORD + RECORD * i) for i in range(2)]))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: cry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(12):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got.get("status"), got.get("cry")


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, shown):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {shown}", flush=True)

    for weather in (None, 0x1234):
        before, cry = ran(nds, words(789, 0x4080), weather)
        check(f"789, + 0x66 {weather}", cry is not None and cry[0] == 1 and cry[1] == (weather or 0), cry)
    for name, patch, who, on in (("694 0 0", words(694, 0) + b"\0", 1, True),
                                 ("694 0 0, 694 0 1", words(694, 0) + b"\0" + words(694, 0) + b"\1", 1, False),
                                 ("694 255 0", words(694, 255) + b"\0", 0, True)):
        before, cry = ran(nds, patch)
        want = [s | HELD_BIT if i == who and on else s for i, s in enumerate(before)]
        check(name, cry is not None and cry[0] == 1 and cry[2] == want,
              (cry and [hex(s) for s in cry[2]], [hex(s) for s in before]))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
