"""Command 517, Geonet's registration and its save (script-commands/500-599.md, Command 517; saves.md, Section 30),
from the house state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to
517 and a cry. Checked, each from a fresh load:
- no place saved: A through the greeting, Down and A on the menu's second row (REGISTER), then A through the texts,
  the yes/no, the country list (its first row) and the last yes/no: section 30 (block 0 + its offset in the game's
  table of sections) gets the country 1 at + 5, the region 0 at + 6 and the place's 2-bit mark 3 in the low bits of
  + 7; the screen stays (the globe) until B, after which the cry comes;
- country 1 written at + 5 before 517: B alone, after the greeting, brings the cry (the screen opens on the globe).
Presses hold a key 3 frames and wait kWait frames, the text's printing and the screen's fades included.
About 3 min. usage: run.sh menu_geonet_register.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GEONET, CRY, SECTION = 517, 76, 30
BLOCK0 = 0x0227E1B0
SAVE = BLOCK0 - 0x14
COUNTRY, REGION, MARKS = 5, 6, 7
OPENED, WAIT, PRESS = 250, 150, 3
REGISTER = ["a", "down"] + ["a"] * 17
LEAVE_AFTER = ["b"] * 3


def section(nds: Nds) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION)


def ran(nds: Nds, keys: list, country: int = 0) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, done = {}, []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(GEONET, CRY, 1, 0, 2))
            if country:
                nds.write(section(nds) + COUNTRY, bytes([country]))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", sc.CRY, lambda a, s: got.setdefault("cry", True))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(OPENED)
    for k in keys:
        nds.hold(k)
        nds.run(PRESS)
        nds.hold()
        nds.run(WAIT)
        if "registered" not in got and k == "a" and nds.u8(section(nds) + COUNTRY):
            got["registered"] = True
        if "cry" in got:
            break
    got["section"] = nds.read(section(nds), 8)
    nds.hook("exec", sc.handler(nds, 73), None)
    nds.hook("exec", sc.CRY, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    got = ran(nds, REGISTER)
    s = got["section"]
    check("registering the first country: + 5 = 1, + 6 = 0, + 7's low bits = 3, the screen still open",
          s[COUNTRY] == 1 and s[REGION] == 0 and s[MARKS] & 3 == 3 and "cry" not in got, got)
    got = ran(nds, REGISTER + LEAVE_AFTER)
    check("B on the globe with a place saved: the cry", "cry" in got, got)
    got = ran(nds, LEAVE_AFTER, country=1)
    check("country 1 saved before 517: B after the greeting leaves", "cry" in got, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
