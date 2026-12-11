"""Commands 208, 215 and 448 (script-commands/200-299.md, Commands 208, 215 and 448), from the house state as
script_firstnotegg.py: the test-bed script after 73 is rewritten to give a level-5 Turtwig (387) and a level-5 Chimchar
(390) with 150, then each case's commands and a cry. The routine that puts a string in a message buffer (PUT, as in
script_rivalstarter.py) is watched. Checked, each case in its own process:
- `208 3 1` puts species 390's name (message bank 412, entry 390) in buffer 3, and `208 1 0x8000` with 0x8000 at 0
  species 387's in buffer 1;
- `215 2 5` puts entry 5 of message bank 457 in buffer 2, and `215 4 0x8000` with 0x8000 at 7 entry 7 in buffer 4;
- `448 0x4000 390` gives 1 and `448 0x4000 393` 0; with slot 1 made an egg (as script_firstnotegg.py), 390 gives 0;
- each in the script's frame (the cry comes in the frame the command runs).
About 1 min. usage: run.sh script_partynames.py ROM [case]
"""
import pathlib
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import check_text as ct  # noqa: E402
import script_commands as sc  # noqa: E402
import script_firstnotegg as fe  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PUT, SPECIES, APPS, OUT = 0x0200B448, 412, 457, 0x4000
GIVE = words(150, 387, 5, 0, 0x800C) + words(150, 390, 5, 0, 0x800C)


def buffered(command: int, buffer: int, value: int) -> bytes:
    """`command buffer value`: the buffer a byte, the value a u16 (a variable works in its place)."""
    return words(command) + bytes([buffer]) + words(value)


# case: (commands, egg in slot 1, the buffers expected as (buffer, bank, entry), 448's answer)
CASES = {
    "208": (buffered(208, 3, 1) + words(40, 0x8000, 0) + buffered(208, 1, 0x8000), False,
            [(3, SPECIES, 390), (1, SPECIES, 387)], None),
    "215": (buffered(215, 2, 5) + words(40, 0x8000, 7) + buffered(215, 4, 0x8000), False,
            [(2, APPS, 5), (4, APPS, 7)], None),
    "448-has": (words(448, OUT, 390), False, [], 1),
    "448-not": (words(448, OUT, 393), False, [], 0),
    "448-egg": (words(448, OUT, 390), True, [], 0),
}


def case(rom: str, name: str) -> bool:
    patch, egg, want, answer = CASES[name]
    r = Rom(pathlib.Path(rom).read_bytes())
    ids = {p: i for i, p in r.names.items()}
    messages = Narc(r.file(ids["msgdata/pl_msg.narc"]))
    banks = {b: ct.read_bank(messages.member(b))[1] for b in {w[1] for w in want}}
    nds = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    nds.write(sc.variable(OUT), words(0x1234))
    frame, puts, log = [0], [], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, GIVE + patch + words(76, 25, 0, 2))

    def put(addr, size):
        s = nds.register("r2")
        n = nds.u16(s + 2)
        puts.append((nds.register("r1"), list(struct.unpack(f"<{n}H", nds.read(s + 8, 2 * n)))))

    def before(addr, size):
        log["cmd"] = frame[0]
        if egg and "egg" not in log:
            log["egg"] = True
            fe.make_egg(nds, 1)

    command = int(name[:3])
    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): before, sc.CRY: lambda a, n: log.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f >= 4 and "cry" not in log and "cmd" in log:
            nds.hook("exec", PUT, put)
        nds.run(1)
        if "cry" in log:
            break
    got = nds.u16(sc.variable(OUT))
    nds.close()
    expected = [(b, banks[k][e][:banks[k][e].index(0xFFFF)]) for b, k, e in want]
    ok = puts == expected and (answer is None or got == answer) and log.get("cry") == log.get("cmd")
    print(f"{'ok  ' if ok else 'FAIL'} {name}: buffers {[p[0] for p in puts]} {'match' if puts == expected else puts}, "
          f"answer {got}, frames {log}", flush=True)
    return ok


def main() -> int:
    if len(sys.argv) == 3:
        return 0 if case(sys.argv[1], sys.argv[2]) else 1
    failed = 0
    for name in CASES:
        failed += subprocess.run([sys.executable, "-I", __file__, sys.argv[1], name]).returncode != 0
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
