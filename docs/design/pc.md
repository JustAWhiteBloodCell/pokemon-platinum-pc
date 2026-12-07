# What changes for the PC

The game's rules stay the game's. What the player sees and touches is made for a PC.

## R1: 10x speed, drawn

At speed N the simulation runs N fixed steps for each frame shown, up to 10x (600 steps a second), and **every step
is drawn**, so fast-forward looks like the game played fast, not a slideshow. Speed never changes the size of a step.

- Budget at 10x: under 1.6 ms a step for simulation and drawing together, on the machine `docs/harness.md` names. The DS
  draws a few thousand triangles a frame, so drawing is cheap; the simulation must not do work per step that the game
  does once.
- Audio at speed: music and effects are pitched or skipped, never allowed to slow the simulation ([O7](../open-items.md)).
- The gate (`tools/check.py`) judges Vulkan only for now and reports OpenGL without a verdict ([O36](../open-items.md)).
- Measured by `tools/bench.py --play N`, which runs `pt_play`: the field's step and the zone around the player drawn
  each step; `tools/check.py` runs it and fails below 10x when the player's ROM is given ([play.md](play.md#r1)).

## R2: one screen

The DS's two screens are not shown. One window shows the main picture, at any aspect ratio.

- What the game puts on the lower screen is redrawn as PC interface where the player needs it: battle commands become a
  menu over the battle, the Pokétch becomes a panel shown on a key, the party, bag and other touch menus become windows
  driven by keyboard, mouse or gamepad.
- Which screen shows the 3D view changes during play (for example in some menus); the engine always shows the
  one that matters, decided per scene in the spec, not by mirroring the DS.
- A **dual-screen** render setting, off by default, shows both screens as the DS has them, for comparing with the harness.

## R3: controls for a PC

Keyboard and mouse, or a gamepad, rebindable. Every touch-only action of the game gets a key or click. The DS
buttons have no fixed meaning for the player; the engine maps actions (move, confirm, cancel, menu, run) to keys.
The actions, default bindings, bindings file and an outline of the interface that replaces the lower screen:
[controls.md](controls.md).

## R4: renderers

Vulkan 1.3 or OpenGL 3.3, one renderer with two settings: **Accurate** (the DS's 256x192, nearest filtering, its
blending and toon/edge features) and **Enhanced** (higher resolution, antialiasing, filtering). Widescreen is an open
question: the game culls and places things for a 4:3 view ([O6](../open-items.md)).
