# What changes for the PC

The game's rules stay the game's. What the player sees and touches is made for a PC.

## R1: 10x speed, drawn

At speed N the simulation runs N fixed steps for each frame shown, up to 10x (600 steps a second), and **every step
is drawn**, so fast-forward looks like the game played fast, not a slideshow. Speed never changes the size of a step.

- Budget at 10x: under 1.6 ms a step for simulation and drawing together, on the machine `docs/harness.md` names. The DS
  draws a few thousand triangles a frame, so drawing is cheap; the simulation must not do work per step that the game
  does once.
- Audio at speed: skipped, not pitched ([play-audio.md](play-audio.md#speed)). Music plays at 1x on the audio
  device's clock whatever the speed, and the steps only say what should play; an effect a step asks for starts at once
  on its player, cutting the one before, so at 10x most effects are cut short. Audio never slows the simulation.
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
The options' button mode (START = X, L = A) does nothing on a PC: every action is rebindable, so the player binds
what they want; the options screen still keeps the mode in the save. The actions, default bindings, bindings file and
an outline of the interface that replaces the lower screen:
[controls.md](controls.md).

## R4: renderers

Vulkan 1.3 or OpenGL 3.3, one renderer with two settings: **Accurate** (the DS's 256x192, nearest filtering, its
blending and toon/edge features) and **Enhanced** (higher resolution, antialiasing, filtering). Widescreen is an open
question: the game culls and places things for a 4:3 view ([O6](../open-items.md)).

## R5: fast HP bars

The DS drains an HP bar at a fixed rate a frame, so a big hit takes seconds, and the game feels slow. The player can
choose **HP drain: Game** (the DS's rate, frame by frame, as the harness measures it) or **Fast** (the default): the
bar moves from the old value to the new one in a fixed time, about a quarter of a second whatever the amount,
interpolated with the wall clock at the display's rate, not stepped by DS frames. The time is a setting.

- The drain is drawing only. The battle simulation sets HP at once; the battle view animates the bar. Game and Fast
  therefore give the same simulation state, as Accurate and Enhanced do. The wall clock is allowed here because it
  is drawing, never simulation (AGENTS.md, Determinism).
- The battle view gates input, not the simulation: the next choice is taken once the bar and its message are done.
  The HP digits follow the bar.
- At speed N (R1), Game's drain takes 1/N of the time, as every DS frame does; Fast stays a fixed time.
- Other waits in a battle (messages, the experience bar) may get the same choice later; HP comes first.

## R6: no second cartridge

The game moves Pokémon from a DS game in the second slot into save section 32, and Pal Park's desk opens the catching
game only when six wait there (script-commands/500-599.md, Command 596). A PC has no second slot, so section 32 stays
empty, the desk ends there, and the park's own commands (597, 598) are never reached ([story order: Pal
Park](../re/story-order.md)).

## R7: a damaged newest save is told

When the newest copy of a block in the save file is damaged and an older whole save remains, the game loads the older one
and says nothing ([saves.md](../re/saves.md#which-copy-loads)). The engine loads the same copies, but tells the player
before the main menu, in our own words. This message is our change; the one for an older save made of unmatched
copies is the game's own, in its own words ([title screen](title-screen.md#the-saves-notice)). The file is not changed until the
player saves, and that save goes over the damaged copy, never over the good one.
