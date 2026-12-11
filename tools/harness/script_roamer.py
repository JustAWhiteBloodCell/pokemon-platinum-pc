"""Command 540, starting a roaming Pokémon (script-commands/500-599.md, Command 540), from the house state of
script_commands.py:
as the test-bed script's 73 starts, the script after 73 is rewritten to `540 S` (S a byte) and a cry, and save section
25's record S (+ 0xD0 + 0x14 x S, 20 bytes) is read as the cry comes. Section n lies at the save (block 0 - 0x14) +
0x14 + the word at save + 0x2002C + 16 x n. Checked, each from a fresh load, for S 0 to 5:
- the record holds S's species (+ 0xC) and level (+ 0x10): 481 and 50, 488 and 50, 491 and 40, 146, 145 and 144 at
  60; byte + 0x11 is 0 and + 0x12 is 1; the personality (+ 8) is not 0;
- its zone (+ 0) is one of the 29 of the ARM9's table at 0x020EFB44, and not the player's;
- no other record changes;
- the cry comes 3 frames after 73's.
The explainer named the routines and the tables. About 1 min. usage: run.sh script_roamer.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SECTION, RECORDS, RECORD, RECORD_SIZE = 25, 0xD0, 6, 0x14
ROAM, CRY = 540, 76
ZONE_TABLE, ZONES = 0x020EFB44, 29
LIVE_ZONE = 0x0227F430
KINDS = [(481, 50), (488, 50), (491, 40), (146, 60), (145, 60), (144, 60)]
FRAMES_AFTER = 3


def ran(nds: Nds, s: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done, base = {}, [0], [], [0]

    def records() -> list[bytes]:
        return [nds.read(base[0] + RECORDS + RECORD_SIZE * k, RECORD_SIZE) for k in range(RECORD)]

    def on73(addr, size):
        if not done:
            done.append(1)
            base[0] = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION)
            got["at"], got["before"], got["zone"] = frame[0], records(), nds.u32(LIVE_ZONE)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, struct.pack("<HB", ROAM, s) + words(CRY, 1, 0, 2))

    def on_cry(addr, size):
        if "cry" not in got:
            got["cry"], got["after"] = frame[0], records()

    hooks = {sc.handler(nds, 73): on73, sc.CRY: on_cry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        if "cry" in got:
            break
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    zones = {nds.u16(ZONE_TABLE + 2 * k) for k in range(ZONES)}
    failed = 0
    for s, (species, level) in enumerate(KINDS):
        got = ran(nds, s)
        if "cry" not in got:
            failed += 1
            print(f"FAIL 540 {s}: no cry: {got}", flush=True)
            continue
        rec = got["after"][s]
        zone, personality = struct.unpack_from("<II", rec)
        kind = struct.unpack_from("<HH", rec, 0xC)[0], rec[0x10]
        others = all(got["after"][k] == got["before"][k] for k in range(RECORD) if k != s)
        ok = (kind == (species, level) and rec[0x11:0x13] == bytes([0, 1]) and personality != 0 and zone in zones
              and zone != got["zone"] and others and got["cry"] - got["at"] == FRAMES_AFTER)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 540 {s}: species {species}, level {level}, zone {zone} of the table"
              + ("" if ok else f": {rec.hex()} {got['cry'] - got['at']} {others}"), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
