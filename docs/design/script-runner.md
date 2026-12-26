# Script runner

Runs the game's own event scripts ([game-scripts.md](../re/game-scripts.md)) inside the simulation. Code:
`src/script/`. Tests: `tests/script_test.cpp`, and `tests/script_world_test.cpp` for sound waits, shops, the save
script, doors, the shoes and the Pokédex (their shared parts in `tests/script_fixture.h`).

## State

Everything a running script touches is one value, `script::ScriptState`, saved and loaded with a checksum like the
field state:

- **Contexts**, one per running script: the file and entry it came from, the position in the file, a call stack of
  return positions (at most 19, as the game's own, `likely`), the last comparison result, and a wait: frames left,
  then what else it waits for (nothing, the message to be out, a press of A or B, no one mid-step, a called script to end,
  or every movement to end).
- **Variables**: 288 saved variables (0x4000-0x411F) and 14 temporaries (0x8000-0x800D), shared by all contexts.
- **Sounds** asked for and not yet taken (command 73), and **cries** by species (command 76).
- **The message** last asked for (command 44): bank and index, for the message box to show.
- **Held**: whether the player and the people are held still (from 96 to 97), for the field to honour.
- **Turn to the player**: asked by 104, for the field to make (it knows who was talked to) and clear.
- **Message buffers**: what each of 8 buffers holds for the box to fill into a message (so far the player's name, 205, and the rival's, 206).
- **The player's gender**, from the profile, for 333: set by whoever starts or loads the game.
- **A call in progress**: 20 set it and no 21 has cleared it yet (`calling`), which the caller waits on.
- **Movements**: the lists 94 asked for and the field has not taken yet (`moves`, each a person and its actions), and
  how many are running (`moving`), which 95 waits on.
- **Trainer music**: the trainer whose encounter music 234 asked for last (`trainerMusic`).
- **The message window is open** (`windowOpen`): 44, 51 and 230 open it, 52 closes it.
- **A signboard** (`board`): its style, picture and posted request, and the frames since it was posted. The runner
  serves a close or open request `boardFrames` (6) steps after it is posted, and 55's build request at the next
  step, at the start of a step.
- **Settle the person talked to** (`settleTalker`): asked by 523, for the field to make and clear.
- **Turn the player** (`turnPlayer`, 0 up, 1 down, 2 left, 3 right): asked by 58 and 59 when the player leaves a sign
  with a direction, for the field to make and clear. Play does not give the keys yet (O48).
- **A battle**: the trainer battle 229, 239 or 672 asked for (`battle`: enemy 1, partner, enemy 2), until whoever runs
  battles clears it, and how the last one ended (`battleResult`), which 236 and 237 read.
- **The event's number**: what the running event was started with, for 228; set by whoever starts it (the field's
  talk sets the person's script number).
- **Flags**: saved flags 1-2911 (364 bytes) and 64 temporary flags (0x4000-0x403F). Flag 0 is no flag: it reads clear
  and cannot be set.

The sizes come from the bounds the game's lookups check (game-scripts.md, Variables and flags). Reaching outside them
is an error in the engine; the game itself calls what is likely an assertion.

## Running

`script::step` advances every context once, in order, as one frame: each runs commands until it ends, waits, or fails.
It takes a `script::Input` for the frame: whether the message box's text is all out, whether A was pressed, the keys newly
pressed (`pressed`, as the DS's key bits in `script::pad`), and whether anyone is mid-step. A
context waiting for one of them does nothing until it comes. The message box's printing (its speed, its pages, each
page waiting for A) is not modelled in the runner: whoever shows the message says when it is out.
A command limit per frame turns a script that never yields into an error rather than a hang. Commands are taken from
the bytes of the script file, read through bounds-checked operand readers; a jump or a call outside the file, a
return with nothing to return to, or a full call stack is an error naming the command and its offset.

A command without a known meaning **stops the context with an error naming its number**. Nothing is skipped.

## Where meanings live: C++ or Lua

The decision is by confidence.

- **C++** (`src/script/commands*.cpp`: one function per command, put in the table by id, `script::Command`, and one
  file per job: flow, sound, text, people, field, party, save, battle) for flow whose structure the data confirms (end, jump, call, return, jump-if,
  call-if), and for meanings read off the handler's code whose effect is exact arithmetic on the script state:
  comparisons, setting, adding and copying variables, setting, clearing and testing flags, and asking for a sound. Each entry names its
  evidence and confidence. These are small, never change shape, and run thousands of times per second at 10x speed.
- **Lua** (`scripts/events/`, D10, reloadable) is the recommended home for meanings that are still **guesses**: what a
  command does to the world (messages, movement, doors, items given) while it is being worked out against the harness.
  A guess changes as evidence comes in, so it belongs where it can be edited and reloaded with the game running.

Lua meanings are not wired yet, on purpose: no command with a guessed meaning is implemented, and the Lua sandbox
offers only integer functions that must not change state (`lua::HostFunction`). A Lua meaning needs to read
operands and change variables, flags and the world, so it needs a call into `lua::Rules` with writable state wider than
named fields. That is open item O26 ([open-items.md](../open-items.md)). `src/script` may not include `lua` (check.py), so the binding will live in `sim`,
which registers Lua meanings into the runner's table the same way the C++ ones are registered.

When a Lua meaning is confirmed by the harness and is plain state arithmetic, it may move to C++; one that drives the
world stays in Lua until the world it drives is C++.

## Coverage

The meanings in C++ today: commands 2, 17, 18, 22, 26-32, 34, 35-42, 44, 45, 48, 49, 52, 73, 75, 76, 77, 78, 79, 81, 82, 84, 85, 87, 96, 97, 100, 101, 104, 123, 124, 125, 126, 127, 128, 205, 206, 209, 210, 211, 679, 828, 51, 54, 55, 56, 3, 53, 57, 58, 59, 62, 64, 65, 66, 67, 105, 188, 189, 190, 203, 204, 228, 229, 230, 231, 232, 233, 234, 236, 237, 238, 239, 281, 302, 327, 328, 333, 334, 347, 354, 390, 391, 392, 393, 394, 410, 411, 438, 439, 445, 460, 461, 505, 513, 523, 566, 568, 571, 672, 674, 20, 21, 94, 95, 645, 685, 702, 754, 787, 812, 813, 814, 824, 825, 826, 827, 300, 301, 397, 398, 399, 400, 557, 360, 361, 362, 363, 364, 345, 346, 643, 600, 601, 705 and 706. Command 73 asks for a sound: the
number goes to `ScriptState::sounds`, saved with the state, for whoever plays sounds to take each frame. Command 44
sets `ScriptState::message` to message *n* of the context's bank and waits until the message is out; 48 and 49 wait for a
press of A or B; 52 closes the box (clears the message) and goes on. 96 sets `held` and waits until no one is mid-step: a
frame to clear the player's mark, then a poll each frame, and the poll that finds no one moving ends the scripts'
frame, so the next command runs the frame after (`confirmed` for a talk, open-items.md O34; for a 96 with people
walking, `likely`); 97 clears it. 76 puts a species in `ScriptState::cries`. 104 sets `turnToPlayer` and goes on; the field
makes the turn (`FieldWorld::follow`). 205 marks buffer *n* as the player's name and 206 as the rival's; 333 copies `gender` into a
variable; 228 puts `number` less 2999 (less 4999 from 5000) into a variable. 20 starts a common script (2000 or
more) in a new context, which runs in the same frame, sets `calling` and waits (`Until::Called`) until a 21 clears it;
the caller then goes on 4 frames after the 21, as in the game (script-commands/000-099.md, Commands 20 and 21). 685 asks `Input::movementOf` for the
movement code of the person with a local id (the field answers with `sim::movementOf`; 0 when no one has it); where
no field answers, 685 fails. 233 asks `Input::trainerKind` for the word at +0x10 of the trainer the event's number
names and puts whether it is non-zero into a variable; 234 keeps the trainer whose encounter music it asks for in
`trainerMusic`, for whoever plays music; 238 puts whether `Input::fighters` (the party's Pokémon able to fight) is 2
or more into a variable, and fails where no party is given; 229, 672 and 239 set `battle` (229's partner from
`travellingPartner`, as it runs) and wait (`Until::Battle`) until it is cleared, which they leave to whoever runs battles (O42); 236
and 237 put whether `battleResult` is not 2 or 3, and not 1 or 4, into a variable; 51 opens the window; 230 asks
`Input::trainerText` for the entry of the trainers' bank (0x269) holding the trainer's line of that kind
(`formats::trainerLine` reads the tables), shows it as 44 does and waits; a trainer without such a line gets an empty
text (`kNoLine`; O45); 523 sets `settleTalker`, and the field gives the person talked to the movement code 14 + their facing; 54 builds `board` and shows its message as 44 does; 55 builds it with no message and posts a build (1); 56 posts a
request (4 removes the board and its message); 57 waits (`Until::Board`, the request in `answer`) while one is posted
and goes on 4 frames after an open or a close is served, at once after a build or when none is posted; 59 waits (`Until::Leave`) and 58 shows a page as 44 does and waits (`Until::Page`), keeping the variable
in the context's `answer`, until the input's keys or the page being out give the answer, which the runner writes;
203 gathers changes to the player's look in `playerChanges` and goes on two steps later, 204 makes them:
`handingOver`; 334 sets `heal`, for whoever holds the party; 347, 410 and 513 write a badge, the
party's count of non-eggs and the zone from `Input::badges`, `hatched` and `zone`, and fail without them; 571 sets
`healMachine`, whose `elapsed` the runner counts and whose balls it sounds, and waits 180 + 34 × balls steps; 3 sets its variable to the count and waits (`Until::Count`): the runner lowers the variable
every other step and lets the script go on at the next of them after it reaches 0; 188 sets `fade` (kind, black or white, steps, step frames), whose `elapsed` the runner counts each step, and goes
on; 189 waits (`Until::Fade`) until `elapsed` reaches `fadeFrames`, or `fadeTail` steps when no fade runs; 53 clears `windowOpen` and keeps `message`, as the box's picture stays on the screen; 105 writes the
player's tile from `Input::playerAt`, and fails without one; 62 sets `choice` (the YES/NO menu's cursor) and waits (`Until::Choice`) until A or B answers, the runner moving the
cursor by up and down meanwhile, then goes on in the next frame; 231 and 232 set three variables to the kinds for the event's trainer, through `Input::trainerKind`; with no trainer data, or past the archive, it fails. 94 reads the person (looked up) and the list at its offset, refuses an action with no measured meaning
and the special objects 0xF1 and 0xF2, puts the request in `moves` and adds 1 to `moving`; the field takes the
requests and lowers the count as each list ends (field-movement.md). 95 waits (`Until::Moved`) until `moving` is 0
and goes on 3 frames after it is back to 0, as in the game (game-scripts.md, Movement lists). The ROM pass of `script_test` has no field: it
counts each movement done at once. A zone's own number for 20 is an error: the
state does not know the zone's file.

101 asks `Input::flagOf` for the event flag of the person present with its id; when there is one it sets the flag
and adds the id to `ScriptState::removed`, which the field's `follow` takes, removing the first person present with
that id (script-commands/100-199.md, Command 101). Play answers from the field's people (`sim::flagOf`).

566 writes an entry of `ScriptState::group2` with `Input::date` (the game clock's) and `Input::place` (the zone
header's), as 567 writes group 1, and fails without them; play gives both (script-commands/500-599.md, Command 566). 445 writes `Input::facing` to its variable and fails without it; play gives the field's facing. 813, 814, 818 and 825 add to
`groundShows`, which the field takes, showing or hiding the people with no ground (script-commands/800-899.md,
Command 813). 824 sets `lift`, which the field takes, lifting person 0xF (script-commands/800-899.md, Command 824). 391 adds to
`placements`, which `FieldWorld::place` makes after `follow` (script-commands/300-399.md, Command 391). 390 adds to
`templateMoves`, which `FieldWorld::place` keeps in `FieldState::templates` until the zone changes
(script-commands/300-399.md,
Command 390). 190 sets `warpTo` and waits (`Until::Warp`) until `FieldWorld::place` makes the warp and clears it
(script-commands/100-199.md,
Command 190). 392 adds a movement change to `templateMoves`, kept by the field with 390's (script-commands/300-399.md, Command 392); 505 reads
its value and does nothing. 100 adds to `additions`, with the count of template changes asked before it, which `FieldWorld::place` places from the
zone's templates (script-commands/100-199.md, Command 100). 393 adds a facing change to `templateMoves`. 439 draws from the field generator as 645 does and goes on at the next
step; 45 shows a message as 44 does, by a value (script-commands/300-399.md, Command 393; 400-499.md, Command 439; 000-099.md, Command 45). 81 sets `musicStopped`, which play clears in another zone (script-commands/000-099.md, Command 81). `script::shopItems` (src/script/shop.h) gives the items a shop of 327 or 328 sells, 328's through `formats::item::readMartList` (script-commands/300-399.md, Commands 328 and 327). 82 clears `musicStopped`, sets the volume to full and counts `musicStarts` up (script-commands/000-099.md, Command 82). 84 and 85 start a fade of `musicVolume` unless one runs, and wait with `Until::Volume` until 2 steps after its last tick; ticks come on the steps `soundTick` marks (script-commands/000-099.md, Commands 84 and 85). 87 plays a sound as 73 does when the archive puts it on player 7, and nothing otherwise (script-commands/000-099.md, Command 87). 281 answers `Input::infected` and fails without it; 354 clears flag 0x961 (script-commands/200-299.md, Commands 281 and 354). 302 answers a bit of `Input::usedRecords` and goes on at the next step; 754 writes tag 9 to `specialSlot` (script-commands/300-399.md, Commands 302 and 754). 787 reads its value and does nothing else (script-commands/700-799.md, Command 787). 394 asks for a warp's new tile in `warpMoves`, which the field keeps for the zone (script-commands/300-399.md, Command 394). 411 counts the bits of `Input::fitSlots` but slot s, and fails without it (script-commands/400-499.md, Command 411). 438 writes the period of `Input::hour` and fails without it (script-commands/400-499.md, Command 438). 645 draws from `Input::fieldSeed`, or from `fieldSeed` when an earlier 645 of the step drew, writes the new state to
`fieldSeed` for play to put in the field generator, and adds to `warpChanges`, which `FieldWorld::place` keeps in
`FieldState::warps` until the zone changes (script-commands/600-699.md, Command 645). 702 counts flags 0x964 and 0x968-0x96C and adds `Input::savedStars`, which play counts, and fails without it. 64 and 65 set up
`menu` and write 0xEEEE to its variable, 66 adds options and 67 shows it and waits (`Until::Menu`): from `menuDeaf`
steps on, A, B, up and down answer or move the cursor, and the script goes on `kMenuAfter` steps after an answer on an
even step after 67, one more on an odd one, and one more for 65's and 69's menus (`Menu::own`; game-scripts.md, Choice
menus). 72 shows the menu as 67 in `Menu::columns` columns, filled down first, where left and right move the cursor a column's height (script-commands/000-099.md, Command 72). 826 and 827 set `Menu::fromRight` and `fromBottom`, for whoever draws the menu, and go on at the next step (script-commands/800-899.md, Commands 826 and 827). The SAVE script's commands (game-scripts.md, The SAVE script; O76): 300 writes `Input::saveStatus` to its
variable; 301 sets `saveAsked` and waits (`Until::Save`) until whoever saves clears it and sets `saveWritten`, then
writes 1 or 0; 705/706, 397/398 and 600/601 set and clear `saveInfo`, `saveClock` and `savingLook` for whoever
draws them; 399 writes `reply` when the starter gave one; 400 waits with `Until::Timer`. 557 sets or reads `section7Mark` (the national Pokédex) and sets `profileMark` (script-commands/500-599.md, Command 557; O78); 344 sets `dexGiven` and 343 reads it (script-commands/300-399.md, Commands 343 and 344). 360-364 keep doors in `doors` by tag, found through `Input::doorAt`, open and close them with their sound, and 361 waits `doorFrames` (`Until::Door`; script-commands/300-399.md, Commands 360-364; O79). 346 sets `runningShoes` and 345 reads it; 643 sets `sequenceVolume` (script-commands/300-399.md, Commands 345 and 346, Command 643; O80). 328 sets `shop` to its list (0-19), and 327 to the badge mart, and waits (`Until::Shop`) until whoever
runs the shop clears it; the shop changes the bag and money, and the script reads nothing back
(script-commands/300-399.md,
Command 328; [shop-screen.md](shop-screen.md)). 568 reads `group1` and, for six kinds, `kindBytes`; kind 6 reads
`watch`, and kind 9 `Input::usedRecords`, which play gives from the save (script-commands/500-599.md, Command 568;
O60).

The bag's commands ask the runner's input: 123 and 125 call `Input::itemRoom` (item, n) and 124 and 126
`Input::itemCount` (the count in the first slot of the item's own pocket, none if no slot holds it), and each writes 1
or 0 to its variable and goes on (script-commands/100-199.md, Commands 123 and 124, Commands 125 and 126). Without them all four
fail. 123 and 124 do not change the bag: when they succeed they add an `ItemChange` to `ScriptState::items`, and both
answers see those changes on top of the bag, so a later command in the same step sees them too. Play gives the answers
with `sim::bag`'s rules (`apps::giveBag`, which also answers 128's `Input::itemPocket` from the item table; 127
needs no input) and applies the changes to the bag after each step (`apps::applyItems`).

Sounds hold their player (docs/re/sound.md, Length). `ScriptState::playing` keeps the updates each of the 8 sound
players has left, and `soundCycles` the sound clock: each step adds a frame's 560,190 cycles and takes an update off
every player for each 174,592. 73 asks `Input::soundOf` for its sound's player and updates and starts it there
(`startSound`: the updates plus 2, as the sound starts 2 updates after its frame); 75 waits (`Until::Sound`, the player
in `answer`) until that player has none left and goes on 2 steps later, or 3 steps after itself when it is already
quiet; 78 starts its jingle on player 2, sets `jingleWait` to 15 and sets `musicPaused`; 79 waits the same way on player 2
(`Until::Jingle`), then 2 steps more for each count of `jingleWait`, which it clears (`Until::Resume`), and clears
`musicPaused` in the step it lets the script go on, for whoever plays music. Without `Input::soundOf`, 73 only asks for the
sound, and 75 and 78 fail. 76 asks `Input::cryOf` for the cry's updates and starts it on player 0, and 77 waits on
player 0 as 75 does; without `cryOf`, 77 fails. Play answers from the ROM's sound archive (`soundLengths`, each sequence and cry walked once when
first asked for) and starts the page sound (1500) on its player too. The game sees a player go quiet only on even
frames, so a script here can go on 2 frames before or after the game's (O54).


With `PT_ROM` set, `script_test` starts every entry of every script file on a fresh state and runs it until it ends or
stops. It reports how many end and, for those that stop on an unknown command, which commands block the most. That
list is the harness's question queue, most blocking first. A fresh state takes one branch of each jump-if; other
branches are not covered by this pass. Each frame of the pass says the message is out and A is pressed.
