# Audio in play

`pt_play` plays the field's music and the sounds the game asks for through `src/audio`'s player
([sound.md](../re/sound.md)), on the default audio device (SDL3). `--mute` plays none. The module is
`src/apps/game_audio.*`; like drawing, it reads what the simulation leaves and changes nothing in it.

## The kinds of sound

The README counts these 27 kinds of sound the game plays: all are played (2026-12-24).

| | Kind | Where |
|---|---|---|
| 1 | The zones' music by day | The field's music |
| 2 | Its fades between zones | The field's music |
| 3 | A wild battle's music | The battles' music |
| 4 | A trainer battle's music, by class | The battles' music |
| 5 | The victories' music | The battles' music |
| 6 | The scripts' sound effects | Cues |
| 7 | The scripts' jingles | Cues |
| 8 | The scripts' cries | Cries |
| 9 | A bump, and its repeats | What the game plays |
| 10 | Ledges and slopes | re/field-movement.md |
| 11 | The menus' and screens' sounds | What the game plays |
| 12 | The opening's talk | intro.md |
| 13 | The starter screen | starter-screen.md |
| 14 | Battle cries, by mode and side | Cries |
| 15 | The hits | Hits |
| 16 | The ball's throw, shakes and catch | battle-view.md |
| 17 | The moves' sounds | Move sounds |
| 18 | The options' MONO | Mono |
| 19 | The scripts' menus (YES/NO, choices, lists) | field-menus.md, Script menus |
| 20 | A trainer's music as they see the player (command 234) | The trainers' music |
| 21 | The zones' music by night | The field's music |
| 22 | The bicycle's music, which ends at a zone | The field's music |
| 23 | The surfing music | The field's music |
| 24 | The special battles' music (legendary Pokémon) | The battles' music |
| 25 | A move's stopped, repeated and delayed sounds, and those whose pan moves | Move sounds |
| 26 | The forms' cries | Cries |
| 27 | Chatot's recorded cry | Cries |

## Cues

After each step, `apps::AudioCues::next` reads the game and what it showed the step before:

- the field's music and the frames the one before fades out over first (The field's music, below);
- the battle's music while a battle is on or its screen shown, single or double, then the victory's (The battles' music,
  below);
- the sounds of the step: those the game asked for (`Game::heard`: the scripts' command 73, the page sound), 1537 as
  each bump begins, the hops' and the bicycle's, and the menus' (`FieldMenus::sounds`);
- the cries of the step (`Game::heard().cries`: the scripts' cry commands), each `audio::loadCry`: sequence 2 with the
  species' bank, on that sequence's player ([sound.md](../re/sound.md), Cries). A note of length 0 on a wave that
  plays once holds its track until the wave ends, so a cry plays out whole.

A cue's `fadeOut` fades the field's music out over its frames and then stops it, with no music after (the intro's
end, [intro.md](intro.md)).

`apps::GameAudio::hear` takes the cue. The field's music and the battle's have a voice each; while the battle's plays,
the field's is held where it is and goes on after the battle. It is held the same way while `ScriptState::musicPaused`
is set (78 until 79 lets its script go on; script-commands/000-099.md, Commands 75, 78 and 79), and the jingle plays on its own
player. While `ScriptState::musicStopped` is set (81, until play sees the player in another zone;
script-commands/000-099.md,
Command 81) the cue has no music and says `stopped`: the field's voice is dropped, and the next zone's music starts
from its beginning. When the scripts' `musicStarts` changes (82; script-commands/000-099.md, Command 82) the cue says `restart`: the field's voice is
dropped and the zone's music starts from its beginning. The cue's `volume` is `script::volumeNow` of the scripts'
fade (84 and 85; script-commands/000-099.md,
Commands 84 and 85), and the field's voice is scaled by it over 127; it plays on beneath, even at 0 (O72). Any other sequence starts on the sound player its
archive record names (the INFO record's player byte), in place of what that player plays. A sound command 74 stopped
(`ScriptState::soundsStopped`, which play moves into the step's `Game::heard()` and clears) comes in the cue's
`stoppedSounds`: whatever voice plays that sequence is dropped before the cue's sounds start
(script-commands/000-099.md,
Command 74). Music asked again while it
plays goes on. Each sequence is read once and kept. A sequence that cannot be read or played is reported once by
`pt_play` and play goes on.

### Volume

When the scripts' `sequenceVolume` (643; script-commands/600-699.md, Command 643) changes, the cue carries it once. `hear` gives
it to the voice on the sequence's player (its archive record's): the sound on that player, else the field's music if
it is on that player; with nothing there it is dropped, as the game writes nothing without a handle. The voice is
then scaled by (volume / the sequence's own volume) squared, which is what the player gives a sequence at that
volume (it squares its volumes); a new voice on the player starts at its own volume again. `game_audio_test` checks
the scale on Route 201's music. Not checked: the bedroom's TV in play against the game's samples, and a 643 that
repeats the last one asked for, which the cue does not carry again.

### Command 87

A sequence 87 plays (player 7) becomes the current music while the field's plays on beneath it (`confirmed` by
`tools/harness/audio_seventh.py`, from the test-bed script: the sequence players, their fade levels and the current
music, 0x021BEB04, each frame, with 1200 over the house's 1004):

- 84 and 85 fade it and not the field's. The level moves in a straight line: 16, 33, 49, 66, 82 and 100% of full at
  10 to 60 frames of an 85 whose count is 30.
- 81 stops it, and the field's plays on. All five in the ROM (file 211) are stopped this way.
- 80 and 82 start the field's music and leave it playing, no longer the current music; but an 82 after an 81 that
  stopped the field's, which loads its data again, ends 87's too.
- 74 stops it, though it stays the current music.
- A warp to a zone with other music fades it out over about 78 frames and then ends both.

`ScriptState::musicOver` keeps it, and `AudioCue::over` its volume. In play another zone stops it at once, with no
fade; no script in the ROM leaves the zone while it plays. Not copied: an 84 in the same frame as the 87 silences it at
once (`confirmed` by the same run), which no script does either.

## What the game plays

`tools/harness/audio_play.py` logs the game's sequence players frame by frame: 16 of 0x44 bytes from 0x021CAF90,
word +0x00 bit 0 set while one plays, +0x0C its sequence number (`confirmed`: the numbers match the sounds started in
each run below, and the field's music matches the zone's record).

- Battles: stepping into Route 201's grass starts 1116 while 1021 stays in its player (held), as in every
  battle.
- Field: a bump plays 1537 as it begins, so a player who keeps pushing hears it again after 33 frames, then every 34
  (`confirmed` by `tools/harness/audio_bump.py`, two walls, 400 frames each). The engine's bumps begin every 34 frames,
  the first gap too, and each plays it (`game_audio_play_test`).
- Boulders: a push plays 1575 (0x627) as it begins, and a boulder that lands in a pit or fills a hole 1571 (0x623)
  ([boulder-holes.md](../re/boulder-holes.md)).
- Menus: X opens the field menu with 1533; moving its cursor plays 1504; choosing an entry (Exit too) plays 1500; in
  the party screen, moving the cursor and going back play 1500; B closing the field menu plays none.

### The field's music

`confirmed` by `tools/harness/audio_field_music.py`, from the house, by a script of its own for each case. A change
fades the old music out to its end and then starts the new; the same music goes on.

| What | The music | The old one's end, in frames |
|---|---|---|
| Walking into a zone | the zone's | 122 after the zone changes |
| A warp | the zone's | 68 after the zone changes, the new one 6 later: the fade begins with the warp |
| 80 (script-commands/000-099.md, Command 80) | its sequence, until the zone changes | at once |
| Getting on the bicycle, by 200 or Y | 1560 (a sound) at once, then 1152 until the zone changes, though the player rides on | 120 |
| Surfing (192) | 1151 as the hop begins, across borders too, until a warp or the shore | about 122, from the command |
| Off the bicycle or the water | the zone's | about 120, off the water from the landing |

- A zone's music is the word at +0x0A of its record, or the one at +0x0C from 20:00 to 3:59. The hour of the entry
  picks it: 20:00 coming while the player stays in the zone changes nothing. 3:00, 4:00, 19:00 and 20:00 were run into
  Route 201.
- The hops on and off the water play 1547 as they begin and 1607 as they land, as a ledge's do.
- The engine has one length of fade for each: `kBorderFade`, `kWarpFade` (a fade of 74 from the entry; the
  game's begins with the way out) and `kRideFade`.

### The story's music

While a flag is set, these zones have the story's music in place of their own. `confirmed` by
`tools/harness/audio_story_music.py`, a warp into each zone with its flag set and clear; that no other zone has one is
the explainer's reading (`likely`).

| Zones | Flag | By day | By night |
|---|---|---|---|
| 72-75 | 0x987 | 1013 | 1042 |
| 185 | 0x98B | 1001 | 1001 |
| 201 | 0x988 | 1023 | 1052 |
| 251 | 0x995 | 1069 | 1069 |
| 256 | 0x989 | 1006 | 1035 |
| 305-310, 494, 497 | 0x985 | 1016 | 1045 |
| 305, with 0x985 clear | 0x986 | 1067 | 1067 |
| 312 | 0x98E | 1070 | 1070 |
| 314 | 0x984 | 1070 | 1070 |
| 316 | 0x984 | 1065 | 1065 |
| 318 | 0x98F | 1070 | 1070 |
| 399 | 0x98A | 1006 | 1035 |
| 422 | 0x993 | 1098 | 1098 |

- A flag or an hour that changes while the player stays changes nothing. The music is chosen again as 82 starts it and
  as a battle ends (`confirmed` by the same tool), and as the player gets off the bicycle or the water, but not after
  the start menu's bag, trainer card, save question or options (`confirmed` by `tools/harness/audio_choose.py`, night
  coming in Twinleaf), nor the party screen (the same tool, Route 201). `apps::AudioCues` does the same, by `apps::storyMusic`.
- Walked in from either gate house, the Cycling Road (zone 350) plays 1189 from the first, not the zone's own 1024:
  its field start runs 703 16 frames before the warp's music starts (`confirmed` by the same tool). Play does the same.

### The Spear Pillar scene

763's scene (script-commands/700-799.md, Command 763) has music and sounds of its own. `confirmed` by
`tools/harness/audio_legend_scene.py`, run with two rhythms of the A key: in both, each comes on the same frame of the
same state of the scene, and a third time after the story's own `80 1144` and 93. A place below is one of the engine's 27 parts of the scene (`src/sim/legend_scene.cpp`, from 0)
and a frame of it.

| Place | Heard |
|---|---|
| 3 + 156 to 4 + 116 | 1746, 1747, then 1749 and 1748 in turn three times, 1750, 1751; all but 1748 and 1749 twice, at pan -70 and then 70 |
| 10 + 0 | the field's music fades out over 10 frames |
| 10 + 18 | music 1065 |
| 11 + 202, 12 + 40, 13 + 38 | 1479, before each figure's cry |
| 18 + 1 | the music fades out over 10 frames, and none plays through the next two messages |
| 21 + 180 | music 1214 |
| 21 + 210 to 470 | 1477, seven times |
| 21 + 726 | 1478 |
| 24 + 0 | music 1215, at once in place of 1214 |
| 25 + 481 | the music stops with the last message |
| 26 + 58 | the zone's music from its beginning, not the one 80 set before the scene |

`sim::legendSounds` and `sim::legendMusic` read both off the scene's saved state, so nothing more is saved, and a loaded
scene plays its own music. The pages' sound (1500) is the message box's, and the cries are the timeline's.
`legend_scene_test` checks every frame of the two runs, `game_audio_play_test` the cues.

### The trainers' music

234, which a trainer's script runs as they see the player, starts the music of the trainer's class at once: 79 pairs
of class and music at ARM9 offset 0xEC3E0 (`kSightMusicTable`; RAM 0x020EC3E0), and 1101 for any other class. The
field's stays held in its player. It ends 10 frames after 229 starts the battle, whose own music starts 6 later.
`confirmed` by `tools/harness/audio_sight_music.py`: the first trainer of each class, and one battle.

`AudioCues` plays it as a battle's until the battle takes its place, at once, as play has no transition's fade
(`ScriptState::trainerMusic`, cleared as the battle ends). `game_audio_play_test` checks it.

### The low HP alarm

While a Pokémon on the player's side of a battle shows a red HP bar (1 to 9 of its 48 pixels), sequence 1796 sounds
again and again: a start every 32 to 35 frames, 6 or 7 after the last frame its player plays. 10 pixels are silent. It
ends within 10 frames of the victory's music and stays off. `confirmed` by `tools/harness/audio_low_hp.py`, a wild
battle.

`apps::lowHp` reads the bar as drawn, so the alarm comes as the drain reaches red; `GameAudio` starts the sound again
`kLowHpGap` steps after it ends. `game_audio_test` holds its starts to the game's, `battle_screen_test` the bar's
limit. Not run: a double battle, and the alarm's end by healing, a switch or a faint; the explainer reads that it stops
at once, and that the alarm is off in two kinds of battle, the Great Marsh's maybe (`likely`). Not compared: when in the
battle's opening it first sounds.

### The battles' music

`confirmed` by `tools/harness/audio_battle_music.py`, which starts each battle from a script: every species by 701, and
the first trainer of each class by 229.

| The foe | Music |
|---|---|
| Articuno, Zapdos, Moltres (144-146), Rotom (479), Heatran (485), Regigigas (486), Darkrai (491) | 1126 |
| Regirock, Regice, Registeel (377-379) | 1204 |
| Uxie, Mesprit, Azelf (480-482) | 1118 |
| Dialga, Palkia (483, 484) | 1121 |
| Giratina (487), 793's Origin form too | 1201 |
| Arceus (493) | 1125 |
| Any other wild Pokémon | 1116 |
| A trainer | by class, `apps::trainerBattleMusic` |
| Two trainers, beside a partner or not | by the first one's class, `apps::twoTrainersMusic`: classes 0x48, 0x49, 0x4F and 0x56-0x59 keep theirs, any other plays 1119 |

Once the last foe falls the victory's music starts in its place: 1127 for every wild Pokémon, a caught one too,
`apps::trainerVictory` by class for a trainer; the field's music goes on after it, from where it was held. It starts as
the line of the last foe's faint is closed, before the experience's line for a wild Pokémon and after it for a trainer,
and 3 frames after the catch's line is asked for (`confirmed` by `tools/harness/audio_victory.py`: a wild Pokémon and a
trainer, each with and without experience to give, a double battle with it, and a Master Ball's catch). The battle screen's Victory beat stands there, for a battle is over in the game before its last lines are shown
(`apps::BattleShown`). The run of `audio_battle_music.py` beat a wild Pokémon of each
music above but 1201's Origin form, and one trainer of each victory. The victory of two trainers is the
first one's class's too (run for classes 2, 0x3E, 0x48 and 0x49).

### Cries

A cue's cry (`apps::Cry`) is a species, a mode and the game's pan, -127 (left) to 127 (right); a species alone is the
field's plain cry from the centre. `GameAudio` plays the pan as half of it from the centre, and the mode by
`kCryModes`: a pitch, 64 units a semitone (`audio::Player::tune`), and the frames after which the cry is cut off, at
the end of the render that passes them. The mode's values are the explainer's reading of the game's table (`likely`;
`guess` for 64 units a semitone). Modes 4 and 9 (a wave form of their own) and the second copy of modes 2, 3, 6 and
13 play as mode 0 here. `game_audio_test` checks that Starly's cry lasts longer in mode 5 (79 frames against 65),
stops after 20 frames in mode 1, and is louder on the right at pan 117.

In a wild battle (`confirmed` by `tools/harness/audio_battle.py`, from grass-jit.dst, an exec hook on the cry routine
0x020059D0 and on the sequence start 0x02005748):

- the Starly appears with mode 0 at pan 117, or mode 11 at half its HP or less (8 of 16 and 1 give mode 11, 9 gives
  mode 0); the Turtwig is sent out with mode 0 at pan -117, 44 frames after sequence 1798 (the ball);
- the fainting Starly cries in mode 5 at pan 117, 63 frames after the hit's 1790;
- Tackle's animation plays 1833 and the hit 1790 comes 65 frames later from outside the animations; Growl plays the
  attacker's cry in mode 9 at its volume 100, then a cry in mode 10 28 frames later, and 2058 from its animation.

A Pokémon cries as its species, but Shaymin's Sky form as number 494 (`formats::sound::cryNumber`;
[sound.md](../re/sound.md), Cries). Shaymin in its Sky form in other screens than the battle's cries as its Land form.

The recorded cry of a save's Chatot (`ScriptState::chatter`, from save section 22; [sound.md](../re/sound.md), Cries) plays
in place of its ordinary one, by `audio::Recording`: for 76, which draws its rate from the field generator, and for the
player's Chatot in a battle (`AudioCues::addBattleCries`), as recorded, without the game's draw. Not done: recording one,
which needs a microphone (O269), and the other screens' cries.

The battle screen asks for them with Cry beats, which take no frame (battle-view.md): a single battle's foe as it
opens (mode 11 at half its HP or less, else 0), the fighter after "Go!" as it opens and as it is switched in, and a
fainting battler (mode 5) before the faint's wait; `BattlePlay::cries` gives them to the cue. Where each falls among
the screen's beats is ours, not measured against the game's frames. A double battle asks for its foes' cries as it
opens (`cryFoes`: battler 3's ball opens 25 frames after battler 1's, battle-view.md), a replacement's after "Go!", and a
fainting battler's; a cry's pan is by the battler's side.
`battle_screen_test` checks the beats.

### Move sounds

A move's animation asks for its sounds through its script ([move-animations.md](../re/move-animations.md)).
`readMoveSounds` reads every script for both sides and both forms of a two-turn move as the battle screen is made, and
`playTurn` splits the move's line where they come: from the line's letters being out, the wait before the script's
first command (by the openings it begins with: [move-pictures.md](move-pictures.md#when-each-shows)), then each sound
at its frame, a sequence as a Sound beat and a cry as the attacker's Cry beat; a cry wait (66) stands for 28 frames,
Starly's cry in mode 9 (`guess` for others). A Stop beat ends its sequence, and a sweep goes with its sound to
`GameAudio`, which moves the pan as it renders. The line stays 25 frames or more after its last sound (`guess`). With
the battle scene OFF, and for a move that misses or does nothing, there is no animation and no sound
([battle-view.md](battle-view.md), A move that does nothing). Not done: the waits for an animation's task, after which
a script's sounds come early, and the line's own timing against the game's. A double battle's moves ask for theirs the
same way, the script of the attacker's side. `battle_screen_test` checks the split on a synthetic script, and in play
that Tackle's line asks for its sound with the scene on and none with it off.

Rowan's talk is heard through `talkCue` ([intro.md](intro.md)), and the starter screen's cry joins the field's cue.

### Hits

A hit plays 1790, or 1789 when not very effective, or 1788 when super effective, at the side of the battler hit
(`confirmed` by `tools/harness/audio_battle.py`: the player's Tackle on the Starly plays 1790 at pan 117, 65 frames
after Tackle's 1833; with the Starly made Rock, 1789; Rock Throw on it, 1788; an exec hook on 0x02005728, the
sound with a pan). The battle screen asks for the hit's sound as the target's HP starts to drain, in single and
double battles; its frame is ours (the drain follows the move's line).
`battle_screen_test` checks the sounds of a plain and a super-effective hit.

### Pans

A hit's sound and a move's sequences carry the game's pan: a hit's at the place of the battler hit (117 for the foe's
side, -117 for the player's; `confirmed` for the foe's by `audio_battle.py`), a move's as its script gives it, turned
for the foe's side ([move-animations.md](../re/move-animations.md)). The cue's `panned` sounds start like the others
and are played at half the game's pan from the centre, as a cry's (`guess`: the harness cannot read the sound
processor's pan). `game_audio_test` checks that a sound at 117 sounds on the right, `battle_screen_test` the beats'
pans. The menus' and the ball's sounds stay unpanned.

## Mono

The options' sound row (options.md, bits 4-5 of the word) set to MONO puts every voice at the centre: the cue carries
`mono` from the options word, and `GameAudio` tells each player (`audio::Player::setMono`), whose every channel then
takes pan 64 from its next update, whatever its own; the levels stay, so a sound panned to one side keeps about half
its loudness on that side. Going back to STEREO gives each channel its own pan again.

`confirmed` by `tools/harness/audio_mono.py` (the OPTIONS screen from grass-jit.dst, an exec hook on 0x02004FB8):
each change of the row calls that routine at once with the new value (Right MONO 1, Left STEREO 0), and the mode it
keeps (0x021BEB80) follows; the word holds MONO only after YES. What the routine does on the sound processor is the
explainer's reading (`likely`; the harness cannot read the ARM7's registers): it sets a master pan of 64 that every
channel's pan register takes, live, until STEREO clears it; the sequences' own pans and volumes are not changed, and
L and R are not summed. A saved MONO applies from boot (`likely`).

The engine applies the word, so the options screen's row is heard only after YES, not as the cursor changes it as in
the game. `audio_test` checks that a hard-left channel sounds about equally on both sides in mono, and
`game_audio_test` the foe's cry at the centre.

## Speed

Audio is skipped, not pitched (pc.md R1). The device takes samples at 1x on its own clock, on SDL's audio thread
(The device), so music plays at its own pace whatever the speed or the pictures take, and the steps only change what
should play. At speed N the cues of N steps arrive within one picture: music changes are
taken in order, and each effect starts on its player and cuts the one before, so at high speeds most effects are cut
short. Pitching was not chosen: music ten times faster is noise, and keeping it in step with the simulation would
mean rendering ten times as many samples a second. Not a setting yet.

## The device

`play::Speaker` (`src/apps/game_audio_speaker.*`) opens the default playback device through SDL. SDL's audio thread
calls it for each buffer, which it renders with the stream locked; a step's cue takes the same lock. So a picture that
takes long does not stop the sound, which goes on as it was. It
starts SDL's audio subsystem itself and quits it when it goes, which closes the device and joins SDL's audio threads,
so none runs while the process exits. `pt_play`'s runs without a window (`--bench`, `--picture`) make a muted speaker
and open no device. Why: a `pt_play --bench` once hung for an hour in the speed gate, its main thread waiting on a
lock with its PipeWire threads up, and it ignored SIGTERM (`likely`: SDL, once started, turns SIGTERM into a quit
event, which a bench never reads). 120 short OpenGL benches, 12 at a time under load, did not hang again, so the lock was not found; this removes
the audio threads from those runs and from every exit.

## Tests

`tests/game_audio_test.cpp`: the classes' music and victories; with `PT_ROM`, the zones' music read; Route 201's
music renders sound; asking for it again gives the same samples as never asking again; the page sound plays on its
own player (4, the music's is 1), ends, and the music goes on; a border's fade keeps the old music for a second and
a half and then plays the new; a battle, and a jingle with the cue's pause, hold the field's music, which then goes on as if there had been none; an
unknown sequence is an error; the speaker plays a sound to its end by itself and quits SDL's audio as it goes, and a muted one starts none (SDL's
dummy driver). `tests/game_audio_play_test.cpp` steps a game from the ROM and checks the cues it gives:
the bumps, the music by the hour, a border's fade, surfing on and off a pond, a wild and a double battle's music, and the Spear Pillar scene's. `field_menu_test` checks the menus' sounds. Not heard by a person.
