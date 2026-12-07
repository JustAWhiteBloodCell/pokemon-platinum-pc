# Audio in play

`pt_play` plays the field's music and the sounds the game asks for through `src/audio`'s player
([sound.md](../re/sound.md)), on the default audio device (SDL3). `--mute` plays none. The module is
`src/apps/game_audio.*`; like drawing, it reads what the simulation leaves and changes nothing in it.

## Cues

After each step of the field, `apps::cueOf` reads the game:

- the music: the day music word of the zone's record in the zone table (+0x0A), while no battle is on;
- the sounds the step asked for (`Game::heard`): the scripts' command 73 and the message box's page sound.

`apps::GameAudio::hear` takes the cue. A sequence starts on the sound player its archive record names (the INFO
record's player byte), in place of what that player plays; music asked again while it plays goes on. Each sequence is
read once and kept. A sequence that cannot be read or played is reported once by `pt_play` and play goes on.

## Field music

`tools/harness/audio_zone.py` reads the zone the game is in and finds which sequences' files are in main RAM, the
sequence player playing from there. On Route 201 (zone 342) sequence 1021 is loaded, the record's +0x0A word, and the
+0x0C word (1050) is not; in the player's house (zones 412 and 415) 1004, the +0x0A word, and not 1033. So +0x0A is
the music of the zone by day (`likely`: the file being loaded shows it is read, not that it plays; not changed in
memory to see the music change). +0x0C is taken as the night's (`guess`); the engine's clock stays at noon, so only
the day's plays. In a Pokémon Center (zone 420) right after a white-out the game still has 1021 loaded, not the
record's 1085: when the game changes the music is not known.

Not done: how the game moves from one zone's music to the next (a fade, a cut, or going on where two zones share it),
battle music and the victory jingles, cries, the menus' sounds, the night. Until then the music cuts to the new zone's
at once, and battles keep the field's music.

## Speed

Audio is skipped, not pitched (pc.md R1). The device takes samples at 1x on its own clock: after each picture,
`pt_play` renders until about three pictures' worth is queued, so music plays at its own pace whatever the speed, and
the steps only change what should play. At speed N the cues of N steps arrive within one picture: music changes are
taken in order, and each effect starts on its player and cuts the one before, so at high speeds most effects are cut
short. Pitching was not chosen: music ten times faster is noise, and keeping it in step with the simulation would
mean rendering ten times as many samples a second. Not a setting yet.

## Tests

`tests/game_audio_test.cpp`, with `PT_ROM`: the zones' music read; Route 201's music renders sound; asking for it
again gives the same samples as never asking again; the page sound plays on its own player (4, the music's is 1),
ends, and the music goes on; an unknown sequence is an error. Not heard by a person in this change.
