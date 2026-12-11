"""Command 524, the talked-to person's own message (script-commands/500-599.md, Command 524), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `524` (or `44 n`) and a
cry, and the text routine (overlay 5, 0x021DD444) is hooked. The test-bed person is object record 1 (records of 0x128
bytes from 0x022A1A18). A is pressed for 2 frames every 30 frames from frame 60. Checked, each from a fresh load:
- the record's words from +0x08 are her template's fields in order (id, the zone, look, movement, template +6, flag,
  script, facing), each as a u32;
- 524 calls the text routine once in its frame with r2 the record's u32 at +0x18 (0, her template's +6) and r3 1, as
  44 does: with +0x18 written to 3 or 7 before 524, r2 is 3 or 7;
- with +0x18 at 0 or 3, the cry comes in the same frame after `524` as after `44 0` or `44 3` (A every 30 frames):
  524 waits for its message as 44 does.
The explainer named the routines. About 30 s. usage: run.sh script_talker_message.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORDS, RECORD_SIZE, HER = 0x022A1A18, 0x128, 1
TALKER_MESSAGE, MESSAGE, CRY = 524, 44, 76
PRINT, SPEECH = 0x021DD444, 0x18
HER_TEMPLATE = [0, 412, 16, 0, 0, 0, 1, 1]  # id, zone, look, movement, template +6, flag, script, facing
FIRST_PRESS, EVERY, HELD, FRAMES = 60, 30, 2, 700


def ran(nds: Nds, run: bytes, speech: int | None = None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {"print": []}, [0], []
    r = nds.register
    record = RECORDS + RECORD_SIZE * HER

    def on73(addr, size):
        if not done:
            done.append(1)
            got["record"] = [nds.u32(record + 0x08 + 4 * k) for k in range(len(HER_TEMPLATE))]
            if speech is not None:
                nds.write(record + SPEECH, struct.pack("<I", speech))
            got["at"] = frame[0]
            nds.write(nds.u32(r("r0") + 8) + 2, run + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, PRINT: lambda a, s: got["print"].append((frame[0], r("r2"), r("r3"))),
             sc.CRY: lambda a, s: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f >= FIRST_PRESS and (f - FIRST_PRESS) % EVERY == 0:
            nds.hold("a")
        if f >= FIRST_PRESS and (f - FIRST_PRESS) % EVERY == HELD:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    got = ran(nds, words(TALKER_MESSAGE))
    check(f"her record's words from +0x08 are her template's {HER_TEMPLATE}", got.get("record") == HER_TEMPLATE, got)
    check("524 prints entry 0 (her +0x18) in its frame, r3 1", got["print"] == [(got.get("at"), 0, 1)], got)
    for speech in (3, 7):
        got = ran(nds, words(TALKER_MESSAGE), speech)
        check(f"524 with +0x18 at {speech} prints entry {speech}", got["print"] == [(got.get("at"), speech, 1)], got)
    for entry in (0, 3):
        told, said = ran(nds, words(TALKER_MESSAGE), entry), ran(nds, struct.pack("<HB", MESSAGE, entry))
        check(f"524 with +0x18 at {entry}: the cry in frame {told.get('cry')}, as after 44 {entry}",
              told.get("cry") is not None and told.get("cry") == said.get("cry")
              and said["print"] == [(said.get("at"), entry, 1)], (told, said))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
