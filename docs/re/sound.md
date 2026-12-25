# Sound

ROM as in [rom.md](rom.md). The sound archive and what it holds: sequences (music and sound effects as note events),
instrument banks, and wave archives (the samples). Where: [files.md](files.md), Sound.

**Evidence.**

| Part | Evidence |
|---|---|
| The archive and its files ([Archive](#archive-sdat) to [Wave archives](#wave-archives-swar)) | `tools/re/check_sound.py ROM.nds [ARCHIVE]` (static, 2026-12-06) passes every claim marked `confirmed` in these sections, on `data/sound/pl_sound_data.sdat` (309, the default) and on the leftover `data/sound/sound_data.sdat` (310) |
| [Length](#length) | the runs each claim names |
| What the values do when played | a `guess` throughout, unless marked |

- The checker: every byte of the archive and of each of its files must belong to one part named below, or be zero
  padding. Sequences are walked from their start through every track, jump and call.
- The player in `src/audio` is built on the guesses. The [Harness questions](#harness-questions) say what needs the
  running game.
- Names in the archive's symbol block are the makers'. Our tools never print or store them.

## Archive (`SDAT`)

`confirmed`. Little-endian.

| Offset | Size | Field |
|---|---|---|
| 0 | 16 | `SDAT`, FF FE, version 1.0, file size, header size 0x40, block count 4 |
| 16 | 4 × 8 | Offset and size of each block: `SYMB`, `INFO`, `FAT `, `FILE` |
| 48 | 16 | Zero |

- The blocks lie one after another from 0x40 and end at the file's end.
- Each block starts with its tag and its own size, which equals the header's.

### `SYMB`, names

`confirmed` by `tools/re/check_sound.py` (its `strings`, which fails the archive on any break) for steps 1-3 and
the second kind's empty list, in both archives. The counts are printed only.

1. Eight 4-byte offsets (from the block's start), one per kind in the [INFO](#info-records) table, then 24 zero bytes.
2. Each offset leads to a count and that many offsets of names, 0 for none.
3. Then the names, zero-ended, one after another, then zeros.

| Fact | Value |
|---|---|
| The second kind (sequence archives) | an empty list in both archives |
| Entries | 2,133 + 771 + 771 + 8 + 17 |
| Sequences with a name | most have none |

### `INFO`, records

1. Eight 4-byte offsets (from the block's start), then 24 zero bytes.
2. Each offset leads to a list: a count, then that many offsets of records, 0 for an empty slot.
3. Each list's records follow it, in list order. Then the next list.
4. Zero padding under 4 at the end.

| Kind | Entries | Records | Record |
|---|---|---|---|
| Sequences | 2,133 | 1,013 | 12 bytes: 2-byte file, 0, 2-byte bank, volume, channel priority, player priority, player, 2 zero |
| Sequence archives | 0 | 0 | |
| Banks | 771 | 521 | 12 bytes: 2-byte file, 0, four 2-byte wave archive numbers (0xFFFF: none) |
| Wave archives | 771 | 521 | 4 bytes: 2-byte file, 0 |
| Players | 8 | 8 | 8 bytes: guess: sequence count, 0, a 2-byte channel mask, a 4-byte heap size |
| Groups | 17 | 17 | 4-byte count, then 8 bytes a member: guess: kind, flags, a 4-byte record number |
| Stream players, streams | 0 | 0 | |

`confirmed` for the layout and these references:

| Record | Reference |
|---|---|
| Sequence | its file is an `SSEQ` |
| Sequence | its bank exists |
| Sequence | its player exists |
| Sequence | volume and priorities are below 128 |
| Bank | its file is an `SBNK` |
| Wave archive | its file is an `SWAR` |
| Bank | every wave an instrument plays exists in the wave archive that its slot (0-3) names in the bank's record |

### `FAT ` and `FILE`

`confirmed`.

| Block | Layout |
|---|---|
| `FAT ` | tag, size, a 4-byte count (2,009), then 16 bytes a file: offset from the archive's start, size, 8 zero bytes |
| `FILE` | tag, size, the same count, then the files, each at the next multiple of 32 from the last one's end, zeros between |

| Files in this archive | Count |
|---|---|
| Sequences (`SSEQ`) | 967 |
| Banks (`SBNK`) | 521 |
| Wave archives (`SWAR`) | 521 |
| Sequence archives (`SSAR`) | none |
| Streams (`STRM`) | none |

Sound effects are sequences like the music.

Files inside start with the common 16-byte header ([archives.md](archives.md)): tag, FF FE, version 1.0, size, 16,
block count 1. Then one `DATA` block: tag, size (the file's size less 16), then its data.

## Sequences (`SSEQ`)

| Fact | Value |
|---|---|
| `DATA` | a 4-byte offset, 28: the start of the events (from the file's start); the events run from there |
| Tracks | one track plays from the start; it may open others |
| Offsets in commands | from the start of the events, 3 bytes |
| A length | 1-4 bytes, 7 bits each, high bit set on all but the last |

**Commands**, as the walk reads them. `confirmed` for every command that occurs, notes and 21 others, and the prefixes
0xA0 and 0xA1: their lengths read every byte of the 967 files with nothing left over.

| Byte | Arguments | Seen to (guess unless said) |
|---|---|---|
| 0x00-0x7F | velocity (below 128, `confirmed`), a length | a note: the byte is its key |
| 0x80 | a length | rest |
| 0x81 | a length | instrument (program) change |
| 0x93 | track (0-15, `confirmed`), 3-byte offset | open a track there (`confirmed`: its target is always commands) |
| 0x94 | 3-byte offset | jump (`confirmed`: walk continues only there) |
| 0x95 | 3-byte offset | call; 0xFD returns |
| 0xA0 | | prefix: the next command's last argument becomes two 2-byte bounds (random) |
| 0xA1 | | prefix: the next command's last argument becomes one byte (a variable) |
| 0xA2 | | prefix: the next command runs only if a condition holds |
| 0xB0-0xBD | variable, 2-byte value | variable operations |
| 0xC0-0xD7 | 1 byte | track settings: pan, volume, master volume, transpose, pitch bend, bend range, priority, ... |
| 0xE0, 0xE1, 0xE3 | 2 bytes | modulation delay, tempo, sweep pitch |
| 0xFC | | loop end |
| 0xFD | | return |
| 0xFE | 2 bytes | the tracks in use (a mask), at the start |
| 0xFF | | end of the track |

| Commands | Which | Lengths in the table |
|---|---|---|
| Occur | the notes, 0x80, 0x81, 0x93-0x95, 0xC0, 0xC1, 0xC3-0xC7, 0xCA, 0xCB, 0xCD, 0xD5, 0xE1, 0xE3 and 0xFD-0xFF | `confirmed` (above) |
| The others | 0xA2, 0xB0-0xBD, the rest of 0xC0-0xD7, 0xE0, 0xFC | a `guess`: the walk never meets them, and the player refuses them with an error naming the command |

**Unreached bytes**: 2,596 bytes no track reaches, mostly a lone 0xFF after a final jump. Each run decodes as whole
commands (`confirmed`). Then zeros to a multiple of 4.

## Banks (`SBNK`)

`confirmed`.

1. `DATA`: 32 zero bytes, a 4-byte instrument count.
2. Then 4 bytes an instrument: type, a 2-byte offset of its data from the file's start, 0. Type 0 is empty (offset 0).
3. The data follows the table: every byte belongs to one instrument, then zeros to a multiple of 4. The data is not
   in table order.

| Type | Count | Data |
|---|---|---|
| 0 | 882 | none |
| 1 | 1,344 | a sound (10 bytes): a sample |
| 2 | 277 | a sound: a square wave, duty 0-6 in the wave field (`confirmed` range) |
| 3 | 85 | a sound: noise |
| 16 | 58 | drum set: lowest and highest key, then per key a 2-byte type (0-3) and a sound |
| 17 | 900 | key split: 8 top keys rising, then zeros; per non-zero top a 2-byte type and a sound |

**A sound**, 10 bytes, each below 128. `confirmed` layout:

| Bytes | Field | Meaning (`guess`) |
|---|---|---|
| 2 | wave number | |
| 2 | wave archive slot (0-3) | |
| 1 | base key | the base key plays the wave at its own rate |
| 1 each | attack, decay, sustain, release | the four envelope values shape volume from attack to release |
| 1 | pan | pan 64 is centre |

## Wave archives (`SWAR`)

`DATA`: 32 zero bytes, a 4-byte wave count, a 4-byte offset of each wave from the file's start, then the waves one
after another, filling the file. A wave, `confirmed` layout:

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | Encoding: 0 8-bit samples (494), 2 ADPCM (380); 1, 16-bit, never occurs |
| 1 | 1 | Loops: 0 or 1 |
| 2 | 2 | Sample rate |
| 4 | 2 | Timer: 16,756,991 / rate, within 1 (`confirmed`) |
| 6 | 2 | Loop start, in 4-byte words from the data's start |
| 8 | 4 | Loop length, in 4-byte words |
| 12 | | Data: exactly 4 × (loop start + loop length) bytes |

**ADPCM data**:

| Fact | Confidence |
|---|---|
| A 4-byte head: a 2-byte first sample and a step index (0-88), then 0 | `confirmed` |
| The loop start is at least 1 word, past the head | |
| The rest is 4-bit codes, low nibble first: the console's IMA-style ADPCM | `likely`: decoded waves sound right in `pt_listen` |

## Length

How long a sequence plays, as the scripts wait for it (commands 75 and 79,
[script-commands/000-099.md](script-commands/000-099.md), Commands 75, 78 and 79).

### The clock

`confirmed` by `tools/harness/script_sound.py`, 2026-12-07; the explainer's reading of the sound thread pointed at it.

| Fact | Value |
|---|---|
| Sequencer update | every 174,592 cycles of the 33.5 MHz clock (2,728 OS ticks of 64 cycles) |
| Frame | 560,190 cycles: about 3.21 updates a frame |
| Tempo ratio | 256 for 1.0, which no script changes |
| The counter at the start | full, so the first tick comes in the first update |
| A track ends | at the tick it reads its end (`FF`, or `FD` with no call to return to) |
| The sequence ends | at the tick its last track ends: its channels are let go, and the player does not wait for their release |

In each update:

1. A tick runs for every 240 of the counter.
2. Then the tempo is added (times the ratio).

Evidence: 26 sound effects (players 3-6, tempos 120-300, one to several tracks, 15 to 1,440 updates, one with three
tempo changes) and 5 jingles. For every one, the frame the sequence's bit clears in the sound work (`[0x021CEB80] + 4`,
a bit per sequence slot, written by the sound thread) is

```text
ceil((U × 174,592 + K) / 560,190)
```

U is the updates the engine counts and K one constant for the run (810,000-858,000). The order inside an update
(ticks, then the tempo) is what makes that hold: adding the tempo first fits none.

### Players

| Fact | Value | Evidence |
|---|---|---|
| A sequence's player | byte 9 of its INFO record | `confirmed` layout |
| Players 1-7 | hold one sequence each in this game, so a new sound on a player ends the one there | the explainer's reading, `likely` |
| Each player's sequence count | a halfword at 0x021CB3AC + 0x24 × player | `confirmed`: it rises with the sound and falls to 0 at the first even frame at or after the bit clears, in every run of [The clock](#the-clock) |
| The scripts' sounds (73) | players 3, 4 and 5 | |
| The jingles of 78 | player 2 | |
| The page sound of the message box (1500) | player 4 | |

### Cries

`confirmed` within a frame by `tools/harness/script_sound.py`, 2026-12-07; the explainer's reading of the cry routine
at 0x02005844 named the sequence and bank, `likely`. The run plays the engine's sequence 2 with the species' bank
(`pt_listen --sequence 2 --cry S`) and waits on player 0's count: for its 14 species (none 0 or over 0x1EF) the game's
cry ends within a frame of that length. That the game itself picks sequence 2 and that bank stays the explainer's
`likely`; the run does not read them.

| Fact | Value |
|---|---|
| Sequence | 2, on player 0 |
| Bank | the species' number; 0, or a number over 0x1EF, gives bank 1 |
| Wave archive | bank n draws from wave archive n |
| The note | a length of 0 in note-wait mode, so the track waits until the wave has played once |
| The wave's time | 2 × timer × samples cycles, the note's key being the wave's own |

Evidence: 14 species (1-493, 49 to 309 updates). The frame the cry's bit clears is within a frame of the formula of
[The clock](#the-clock) for one K (about 992,000), U the updates the engine counts. The tick count at the end matches
within one tick.

| Species | Against the formula |
|---|---|
| 11 of 14 | exactly |
| 54 and 384 | a frame sooner |
| 493 | a frame later |

The three that are off are not explained (O54).

#### Chatot's recorded cry

`confirmed` by `tools/harness/audio_chatot_cry.py`.

| Fact | Value |
|---|---|
| Save | section 22 (block 0 + 0x64EC): a u32, 1 when there is a recording, then its 1000 bytes |

With a recording:

| Command | Does |
|---|---|
| 76 of species 441 | plays it in place of sequence 2 and draws once from the main LCRNG |
| 77 | goes on 61 to 63 frames later |

| In a battle | Does |
|---|---|
| The player's Chatot, sent out | the same |
| A foe's Chatot | plays sequence 2 with no draw |
| Any Chatot without a recording | plays sequence 2 with no draw |

The explainer's reading (`likely`):

| Fact | Value |
|---|---|
| Samples | 2000 samples of 4 bits, the low half of a byte first |
| A sample's value | (n - 8) x 16, as signed 8 bits |
| Rate | the formula below |
| The mode | no pitch change or cut by the mode |
| In a battle | only modes 0, 1, 5, 11 and 12 play it |

```text
rate = 2000 a second × (0x8000 + the draw mod 0x2000) / 0x8000
```

#### The forms' cries

`confirmed` by `tools/harness/audio_form_cry.py`.

| Fact | Value |
|---|---|
| The routine | takes a form beside the species |
| A battle's Pokémon | its own form |
| The scripts' 76 | form 0 |
| Shaymin's form 1 (Sky) | the only form that changes the cry: it is bank 494's, the last bank of a cry in the archive (62 frames against its form 0's 104) |
| Unown, Deoxys, Burmy, Wormadam, Rotom and Giratina | cry the same in form 1 as in form 0 |

### Which sequences end

| Sequences | Count | Length |
|---|---|---|
| End | 764 of the 967 | |
| Never end | 201 | a track takes the same jump twice with the same calls, so it repeats for ever |
| Hold a random or variable value | 2 | only known as they play |

## In the engine

| Part | Does |
|---|---|
| `src/formats/sound.*` | reads the archive and its records, sequences, banks and wave archives, with bounds checks on every read, and decodes waves to 16-bit samples |
| `updatesToEnd` | walks a sequence's tracks as [the clock](#the-clock) runs them and gives the updates until it ends; none for a sequence that never ends; or an error naming a command whose timing is not known |
| `waveCycles` | given for a bank: a note of length 0 holds its track until the wave ends ([Cries](#cries)) |
| `pt_listen --updates` | prints the updates with the sequence's player |
| `pt_listen --cry SPECIES` | plays a cry |
| `pt_listen` | renders a sequence to a WAV file and can play it on the default device (SDL3) |

### The player (`src/audio`)

`audio::Player` renders a sequence to 16-bit stereo samples at 32,768 Hz offline, with no device or clock: the same
song, seed and calls give the same samples, whatever the buffer sizes.

| Fact | Value |
|---|---|
| Tracks and channels | 16 tracks over 16 channels |
| Played | notes, rests, programs, opening tracks, jumps, calls (3 deep), tempo, volume, expression, pan, transpose, pitch bend and its range, note wait, and the random and variable prefixes |
| Random values | from the player's own seeded generator |
| Samples | play by resampling, looping where the wave says |
| Square waves and noise | made |
| Channel for a note | a free channel, else the oldest released one, else the oldest |
| Read and not applied | modulation (`CA`, `CB`, `CD`) and sweep pitch (`E3`) |
| Track priority | stored and unused |
| Not played, with an error naming the command | everything the ROM's sequences never use, including `A2` |
| Error | a track that runs 4,096 commands without waiting |
| `tune` | shifts a whole sequence's pitch (64 units a semitone, a `guess`) and pan, for a cry's mode ([play-audio.md](../design/play-audio.md), Cries) |
| Speed | the player owns no thread and no device, and the simulation never waits on it. Play's speaker runs it on SDL's audio thread ([play-audio.md](../design/play-audio.md), Speed and The device) |

**Timing.** The sequencer updates every 64 × 2,728 cycles of the 33,513,982 Hz clock (about 192 Hz), counted in whole
numbers so that no error accumulates. Each update adds the tempo to a counter, and a tick passes at every 240: at
tempo 120 that is 96 ticks a second. The player adds the tempo before its ticks, starting from 0, one update later
than the game ([Length](#length)); its sound comes out a few milliseconds late, which no one hears.

**Our own curves**, until the harness:

| Curve | Ours |
|---|---|
| Envelope | attack rises linearly, decay and release fall linearly in dB |
| Volumes | multiplied as squares of their 0-127 values |
| Pan | splitting power |
| Square-wave and noise pitch | from key 69 as 440 Hz |

### Tests

| Test | Checks |
|---|---|
| `tests/sound_test.cpp` | builds archives in the test, truncates and corrupts them, and reads every file of the ROM with `PT_ROM` set. It measures synthetic sequences (tempo, lengths, tracks, calls, note wait, loops, errors) and every sequence of the ROM |
| `tests/audio_test.cpp` | renders synthetic sequences and checks timing, tempo, pan, each kind of sound, calls, tracks, the seeded random prefix, errors, and that the output does not depend on the buffer size. With `PT_ROM` set it plays the first second of every sequence, and none may fail |

## Harness questions

1. Answered: the sequencer's update rate and tempo unit ([Length](#length)).
2. Envelope: the curves for attack, decay, sustain and release from their 0-127 values, and the update rate.
3. Volume: how velocity, track, sequence and master volume combine, and pan.
4. Pitch: the timer for a key away from the base key, bend range units, and sweep.
5. The meaning of every 0xC0-0xD7 command and the variable operations.
6. Players and groups: what the channel masks and group members do.
7. Which archive the game reads (309 or 310): watch the FAT entry.
8. Channels: which hardware channels a sequence may use, and which note loses its channel when all are busy (track
   and channel priorities).
9. Square waves and noise: the duty from the sound's value, their pitch, and the noise generator.
10. Mixing: the output rate, the master volume, and how the 16 channels are summed and clipped.
