#!/usr/bin/env python3
"""Make the save states of key points of a new game, from boot, with the fixed clock and a fresh battery.

    tools/harness/run.sh tools/harness/make_states.py ROM [--from STAGE] [--shots]

Stages, each saved as .harness/states/<stage>-jit.dst and each starting where the one before ended:

    title     the title screen, waiting for a button
    newgame   a new game: through the professor's introduction to first control of the player, in the bedroom
    battle    the first battle (against the rival), at the first choice of a move
    grass     the player on Route 201, standing on the path next to its first tall grass, facing it, with a
              Pokémon: a step to the right enters the grass where wild encounters happen

A run from boot gives the same states every time (JIT, the clock at nds.DEFAULT_RTC, an empty battery folder).
--from STAGE starts from the state the stage before saved, to redo the later stages only. --shots writes a picture
of each stage's end to .harness/shots/ (never committed) to look at.

The inputs are a fixed script: presses with set waits, and walks that hold a direction until the player's tile
changes. Walks check the tile they reach and stop the run with an error if it is not the expected one, so a change
in the game's behaviour fails loudly instead of saving a wrong state. About 66,000 frames from boot: about three
minutes with the JIT, as walks run a frame at a time.
"""
from __future__ import annotations

import argparse
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402

STATES = ROOT / ".harness/states"
SHOTS = ROOT / ".harness/shots"
BATTERY = ROOT / ".harness/battery/make_states"

# The player's tile, x and y as 16-bit words, in this game from this script's boot (CPUE rev 0, JIT, fixed clock).
# Observed: both follow every step, in rooms (small numbers) and outdoors (the map's global tile), and read
# (0, 65535) or (0, 0) during a map change or a full-screen scene. Likely, not confirmed: nothing was written there.
TILE_X, TILE_Y = 0x021C5CE6, 0x021C5CEE

STAGES = ["title", "newgame", "battle", "grass"]


class Driver:
	def __init__(self, nds: Nds, shots: bool = False):
		self.n = nds
		self.shots = shots
		self.shot_no = 0

	def look(self, name: str) -> None:
		"""With --shots, a picture of now, drawn from a copy so that the run itself is not changed."""
		if not self.shots:
			return
		tmp = STATES / "make_states-look.dst"
		self.n.save(tmp)
		self.n.run(8, render=8)
		self.n.screenshot(SHOTS / f"look-{self.shot_no:02}-{name}.png", "both")
		self.n.load(tmp)
		tmp.unlink()
		self.shot_no += 1

	def tile(self) -> tuple[int, int]:
		return self.n.u16(TILE_X), self.n.u16(TILE_Y)

	def wait(self, frames: int) -> None:
		self.n.run(frames)

	def press(self, key: str, hold: int = 6, release: int = 30, times: int = 1) -> None:
		for _ in range(times):
			self.n.press(key, frames=hold, release=release)

	def touch(self, x: int, y: int, hold: int = 12, release: int = 12) -> None:
		self.n.touch(x, y)
		self.n.run(hold)
		self.n.touch(None)
		self.n.run(release)

	def walk(self, direction: str, tiles: int, expect: tuple[int, int] | None = None) -> None:
		"""Walk `tiles` tiles one at a time: hold until the tile changes, release, let the step finish."""
		for _ in range(tiles):
			start = self.tile()
			self.n.hold(direction)
			for _ in range(40):
				self.n.run(1)
				if self.tile() != start:
					break
			self.n.hold()
			self.n.run(16)
		if expect is not None and self.tile() != expect:
			raise RuntimeError(f"walk {direction} {tiles}: at {self.tile()}, expected {expect} (frame {self.n.frame})")

	def talk_then_walk(self, key: str, direction: str, limit: int = 60) -> None:
		"""Press `key` to move a scene's text on until a step in `direction` is possible, then take that step.
		For the end of a scene whose length is not known exactly; extra presses would start new talks."""
		for _ in range(limit):
			start = self.tile()
			self.walk(direction, 1)
			if self.tile() != start:
				return
			self.press(key)
		raise RuntimeError(f"still held by a scene after {limit} presses of {key} (frame {self.n.frame})")

	def expect(self, where: tuple[int, int], what: str) -> None:
		if self.tile() != where:
			raise RuntimeError(f"{what}: at {self.tile()}, expected {where} (frame {self.n.frame})")


def title(d: Driver) -> None:
	d.wait(2000)                       # the opening movie; A skips the rest of it
	d.press("a", hold=10, release=0)
	d.wait(400)


def newgame(d: Driver) -> None:
	d.press("a", hold=10, release=400)  # no battery save: straight into a new game
	d.press("a", 6, 20, times=96)       # the professor's first lines, up to a yes/no on the touch screen
	d.wait(120)                         # a touch is ignored while the question is still being written
	d.look("prompt1")
	d.touch(120, 81)              # yes: hear about the controls
	d.wait(60)
	d.press("a", 6, 20, times=96)       # the controls, up to "do you understand?"
	d.wait(120)
	d.look("prompt2")
	d.touch(120, 81)              # yes
	d.wait(60)
	d.press("a", 6, 20, times=2)
	d.press("a", 6, 60)
	d.press("a", 8, 90)
	d.press("a", 8, 60)                 # a menu: more about controls, adventure, or nothing
	d.look("menu")
	d.press("down", 6, 10, times=2)
	d.press("a", 8, 60)                 # no more information
	d.press("a", 6, 20, times=48)       # up to "touch the button on the Poké Ball" (A is answered "not that one")
	d.wait(240)                         # until the professor's complaint is written out
	d.look("ball")
	d.touch(128, 96)                    # the button in the middle of the ball, bottom screen
	d.wait(150)
	d.press("a", 6, 20, times=40)       # boy (the default)
	d.look("boy")
	d.press("a", 6, 40, times=80)       # names typed as A until full, confirmed; the friend's the same
	d.look("names")
	d.press("a", 6, 60, times=45)       # the rest, the television, then control in the bedroom


def battle(d: Driver) -> None:
	# Bedroom: the first step brings the friend in; then down the stairs at the right edge.
	d.walk("left", 1)
	d.press("b", times=60)
	d.look("friend")
	d.expect((3, 6), "after the friend's visit")
	d.walk("right", 5, (8, 6))
	d.walk("up", 2, (8, 4))
	d.walk("right", 1)
	d.wait(120)
	d.expect((10, 3), "downstairs")
	d.walk("down", 1)                   # the player's mother calls
	d.press("b", times=20)
	d.walk("down", 7, (10, 10))
	d.walk("left", 4, (6, 10))
	d.walk("down", 1)                   # the player's mother again, at the door
	d.press("b", times=20)
	d.walk("down", 1)
	d.wait(120)
	d.expect((116, 886), "outside")
	# The way north is closed until the rival's house is visited.
	d.walk("down", 1, (116, 887))
	d.walk("left", 3, (113, 887))
	d.walk("up", 10, (113, 877))
	d.walk("left", 8, (105, 877))
	d.walk("up", 2)                     # to the friend's door, as he runs out of it
	d.press("b", times=30)
	d.expect((105, 877), "after the collision")
	d.walk("up", 2)
	d.wait(120)
	d.expect((6, 10), "in the rival's house")
	d.walk("left", 4, (2, 10))
	d.walk("up", 7, (2, 3))
	d.walk("right", 1)                  # the stairs
	d.wait(120)
	d.press("b", times=30)              # the friend, upstairs
	while d.tile()[1] > 4:
		d.walk("up", 1)
	d.expect((3, 4), "upstairs")
	d.walk("left", 1)                   # back down
	d.wait(120)
	d.expect((2, 3), "back downstairs")
	d.walk("down", 7, (2, 10))
	d.walk("right", 4, (6, 10))
	d.walk("down", 1)
	d.wait(120)
	d.expect((105, 876), "out of the rival's house")
	d.walk("down", 1, (105, 877))
	d.walk("right", 8, (113, 877))
	d.walk("up", 20)                    # onto Route 201: the friend, the professor, a choice of Pokémon
	d.press("a", times=270)
	d.talk_then_walk("a", "left")       # next to the briefcase
	d.expect((113, 854), "after the professor")
	d.press("a", 6, 90)                 # open it
	d.press("a", times=30)              # the first Pokémon offered; the friend picks his
	while d.tile() != (0, 0):           # the friend challenges: to the battle screen
		d.press("a", 6, 30)
		if d.n.frame > 60000:
			raise RuntimeError("no battle by frame 60000")
	d.press("a", times=4)               # the battle's opening lines


def grass(d: Driver) -> None:
	while d.tile() == (0, 0):           # fight with the first move until the battle ends
		d.press("a", 6, 30)
		if d.n.frame > 70000:
			raise RuntimeError("battle not over by frame 70000")
	d.press("b", times=90)
	if d.tile()[0] >= 100:
		raise RuntimeError(f"won the first battle (at {d.tile()}): this script knows only the way after losing it")
	# Lost: the player wakes at home; the test-bed person's lines, then out.
	d.talk_then_walk("b", "down")
	d.walk("down", 1, (6, 10))
	d.walk("down", 1)
	d.wait(120)
	d.expect((116, 886), "outside after losing")
	d.walk("down", 1, (116, 887))
	d.walk("left", 3, (113, 887))
	d.walk("up", 30)
	# The friend leads to the lake first; the way east is closed until then.
	d.press("b", times=130)
	d.walk("up", 3, (113, 854))
	d.walk("right", 2)                  # the friend calls the player back
	d.press("b", times=12)
	d.expect((114, 854), "called back")
	d.walk("left", 24, (90, 854))
	d.walk("up", 1, (90, 853))
	d.walk("left", 3, (87, 853))
	d.walk("up", 1, (87, 852))
	d.walk("left", 4, (83, 852))
	d.walk("up", 6, (83, 846))
	d.walk("left", 2, (81, 846))
	d.walk("up", 3)                     # into the lake: a stranger, a cry, the friend runs off
	d.wait(90)
	d.press("b", times=140)
	d.walk("down", 3)
	d.wait(90)
	d.expect((80, 844), "back from the lake")
	d.walk("down", 2, (80, 846))
	d.walk("right", 2, (82, 846))
	d.walk("down", 6, (82, 852))
	d.walk("right", 4, (86, 852))
	d.walk("down", 1, (86, 853))
	d.walk("right", 3, (89, 853))
	d.walk("down", 1, (89, 854))
	d.walk("right", 26, (115, 854))     # the grass starts at x 116 of this row
	d.wait(30)


def main() -> None:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("rom")
	ap.add_argument("--from", dest="start", choices=STAGES, default="title")
	ap.add_argument("--shots", action="store_true")
	a = ap.parse_args()
	shutil.rmtree(BATTERY, ignore_errors=True)
	d = Driver(Nds(a.rom, jit=True, battery=BATTERY), a.shots)
	first = STAGES.index(a.start)
	if first:
		d.n.load(STATES / f"{STAGES[first - 1]}-jit.dst")
	for stage in STAGES[first:]:
		globals()[stage](d)
		d.n.save(STATES / f"{stage}-jit.dst")
		# A loaded state does not continue exactly as the run that saved it (docs/harness.md); every later load
		# does. Going on from the loaded state makes a run from boot and a run --from a stage the same.
		d.n.load(STATES / f"{stage}-jit.dst")
		print(f"{stage}: frame {d.n.frame} tile {d.tile()} ram {d.n.ram_hash()[:16]}", flush=True)
		d.look(stage)


if __name__ == "__main__":
	main()
