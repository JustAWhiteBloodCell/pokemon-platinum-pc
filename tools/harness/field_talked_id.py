"""The talked-to person's id in variable 0x800D (talking.md, The person talked to), with script_commands.py's test
bed in the rival's house: her local id (her record's +0x08) is written before A is pressed, and command 73's operand
is 0x800D, so the sound routine is asked for 0x800D's value. With her id written as 0, 5 and 37, the routine gets
0, 5 and 37: a talk puts the id of the person talked to in 0x800D. Cut's and Rock Smash's scripts remove that person
with 101 on 0x800D.
About 20 s. usage: run.sh field_talked_id.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

LOCAL_ID, TALKED = 0x08, 0x800D
IDS = (0, 5, 37)


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	failed = 0
	for i in IDS:
		log = sc.talk(nds, before=lambda n, i=i: n.w32(sc.HER_RECORD + LOCAL_ID, i), operand=TALKED)
		got = [e[1] for e in log if e[0] == "sound"]
		ok = got[:1] == [i]
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} her id {i}: 0x800D read {got[:3]}", flush=True)
	nds.close()
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
