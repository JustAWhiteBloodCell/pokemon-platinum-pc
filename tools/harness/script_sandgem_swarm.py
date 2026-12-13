"""Commands 226, 227 and 539, Sandgem Town's (script-commands/200-299.md, Commands 226 and 227; 500-599.md, Command
539), from the house state of script_commands.py: as the test-bed script's 73 starts, save section 0x19 (found by the
section table, as script_coins.py finds section 1) may be written, and the script after 73 is rewritten to the case's
commands, cries and 2. The routine that puts a string in a message buffer (PUT, as in script_thirdstarter.py) and the
cries are watched. Checked, each from a fresh load:
- `226 1 Z` puts entry P of message bank 433 in buffer 1, where P is zone Z's place (the zone header's + 0x12 byte),
  for Z 412 and 423;
- `227 0x8004 0x8005` with section 0x19 + 4 set to W gives 0x8004 = the zone and 0x8005 = the species of today's
  swarm, entry W mod 22 of overlay 6's table: cried as 0x8004 then 0x8005, for W 0, 23 and 43; the species is the
  u32 at + 0x64 of the zone's encounter record (the zone header's + 0x0E names it);
- `539` sets section 0x19 + 0x14E from 0 to 1 and changes no other byte of the section;
- each in the command's frame.
About 1 min. usage: run.sh script_sandgem_swarm.py ROM
"""
import pathlib
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import check_text as ct  # noqa: E402
import script_commands as sc  # noqa: E402
from check_events import ZONE_SIZE, ZONE_TABLE  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PUT = 0x0200B448
SAVE = 0x0227E1B0 - 0x14
SECTION = 0x19
SWARM_WORD, STARTED = 4, 0x14E
SECTION_SPAN = 0x150
PLACE_NAMES = 433
PLACE_AT = 0x12


def section(nds: Nds) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION)


def ran(nds: Nds, patch: bytes, command: int, word: int | None = None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"cries": []}
    at = section(nds)

    def on73(addr, size):
        if word is not None:
            nds.write(at + SWARM_WORD, struct.pack("<I", word))
        got["before"] = nds.read(at, SECTION_SPAN)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(2))

    def put(addr, size):
        s = nds.register("r2")
        n = nds.u16(s + 2)
        got.setdefault("put", (frame[0], nds.register("r1"), list(struct.unpack(f"<{n}H", nds.read(s + 8, 2 * n)))))

    def cry(addr, size):
        got["cries"].append((frame[0], nds.register("r0") & 0xFFFF))
        got["after"] = nds.read(at, SECTION_SPAN)

    hooks = {sc.handler(nds, 73): on73, PUT: put, sc.CRY: cry,
             sc.handler(nds, command): lambda a, n: got.setdefault("cmd", frame[0])}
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
    return got


def main() -> int:
    rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    names = ct.read_bank(Narc(rom.file(ids["msgdata/pl_msg.narc"])).member(PLACE_NAMES))[1]
    h = rom.header
    arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]

    def place(zone):
        return arm9[ZONE_TABLE - h.arm9[2] + ZONE_SIZE * zone + PLACE_AT]

    def name(p):
        e = names[p]
        return e[:e.index(0xFFFF)] if 0xFFFF in e else e

    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(label, ok, shown):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {label}: {shown}", flush=True)

    for zone in (412, 423):
        g = ran(nds, words(226) + bytes([1]) + words(zone) + words(76, 25, 0), 226)
        p = place(zone)
        check(f"226 1 {zone}: place {p}", "put" in g and g["put"][1:] == (1, name(p)) and g["put"][0] == g.get("cmd"),
              (g.get("put") and g["put"][:2], g.get("cmd")))
    records = Narc(rom.file(ids["fielddata/encountdata/pl_enc_data.narc"]))

    def swarm_species(zone):
        record = struct.unpack_from("<H", arm9, ZONE_TABLE - h.arm9[2] + ZONE_SIZE * zone + 0x0E)[0]
        return struct.unpack_from("<I", records.member(record), 0x64)[0]

    swarms = {}
    for word in (0, 23, 43):
        g = ran(nds, words(227, 0x8004, 0x8005) + words(76, 0x8004, 0) + words(76, 0x8005, 0), 227, word)
        cries = [s for _, s in g["cries"]]
        swarms[word % 22] = cries
        check(f"227 with word {word} (index {word % 22})", len(cries) == 2 and g["cries"][0][0] == g.get("cmd")
              and cries[1] == swarm_species(cries[0]),
              (cries, g.get("cmd")))
    check("227: index 1 is zone 343, as the explainer read", swarms.get(1, [0])[0] == 343, swarms)
    g = ran(nds, words(539) + words(76, 25, 0), 539)
    if "after" in g:
        changed = [hex(i) for i in range(SECTION_SPAN) if g["before"][i] != g["after"][i]]
        check("539: + 0x14E 0 to 1, nothing else", g["before"][STARTED] == 0 and g["after"][STARTED] == 1
              and changed == [hex(STARTED)] and g["cries"][0][0] == g.get("cmd"), (changed, g.get("cmd")))
    else:
        check("539", False, "no cry")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
