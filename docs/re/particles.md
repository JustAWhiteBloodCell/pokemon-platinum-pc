# Particle files

The effects drawn in 3D over a battle and some other screens: the files tagged ` APS` ([files.md](files.md)).

| Claim | Confidence | Evidence |
|---|---|---|
| The layout: sizes, blocks, where each part starts, texture numbers in range | `confirmed` | `tools/re/check_particles.py`: all 626 files of the ROM, each walked to its last byte |
| What a field does, but for the next row | `likely` | the explainer's reading |
| The place at 4, the burst, the first speed at 36, the life, the steps it emits, the pull | `confirmed` | Ember's particles followed in memory step by step, and Tackle's file changed in memory: one still dot where it is put (`tools/harness/move_pictures.py`) |

| Archive | Files | Emitters | Textures |
|---|---|---|---|
| `wazaeffect/effectdata/waza_particle.narc`, the moves' | 485 | 1,468 | 1,437 |
| `wazaeffect/effectdata/ball_particle.narc`, the balls' and the seals' | 117 | 242 | 259 |
| Eight others: eggs, evolution, field encounters, `particledata/`, Wi-Fi | 24 | 162 | 74 |

Little endian. `fx` is a number of which 4096 is 1. An angle of 65536 is a full turn. Colours are 15-bit.

## The file

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | ` APS` |
| 4 | 4 | `12_1` |
| 8 | u16 | Emitters |
| 10 | u16 | Textures |
| 12 | u32 | 0 |
| 16 | u32 | Bytes of all emitters |
| 20 | u32 | Bytes of all textures |
| 24 | u32 | Where the textures start: 32 + the word at 16 |
| 28 | u32 | 0 |

The emitters follow, then the textures. Neither has a table of offsets.

## An emitter

88 bytes, then the blocks its bits name, in the order of their table.

| Offset | Type | Field |
|---|---|---|
| 0 | u32 | Bits, below |
| 4, 8, 12 | s32 fx | Its offset from the place it is given |
| 16 | s32 fx | Particles a burst |
| 20, 24 | fx | Radius; length, of the tubes |
| 28 | 3 x s16 fx | The way its second speed goes, and the shape's axis for axis 3 |
| 34 | u16 | Colour |
| 36, 40 | fx | First speed away from the middle; along the vector at 28 |
| 44 | fx | Size |
| 48 | s16 fx | Width over height |
| 50 | u16 | Steps before it starts |
| 52, 54 | s16 | Least and most turning speed a step |
| 56 | u16 | First angle |
| 60, 62 | u16 | Steps it emits, 0 for ever; steps a particle lives |
| 64, 65, 66 | u8 | Spread of the size, the life, both speeds |
| 68 | u8 | Steps between bursts |
| 69 | u8 | Alpha, 0 to 31 |
| 70 | u8 | Air: the speed is multiplied by (384 + air) / 512 each step |
| 71 | u8 | Texture |
| 72 | u8 | Steps of one round of a looping block |
| 73 | u16 fx, not aligned | How much a particle drawn along its way is stretched |
| 75 | u8 | Bits 0-1, 2-3: the picture repeated 1, 2, 4 or 8 times across, down. 4-6: the size block acts on both (0), the width (1), the height (2). 7: a flat piece looks towards the middle |
| 76 | u8 | Bit 0 mirrored across, bit 1 down |
| 80, 82 | s16 fx | The middle moved, in half widths and half heights, along the sides as they are turned (`confirmed`, Night Slash: its streaks grow to the left from beyond the right edge) |

| Bits of the first word | Meaning |
|---|---|
| 0-3 | Shape, below |
| 4-5 | Drawn 0 facing the viewer, 1 along its way, 2 as a flat piece in space, 3 both |
| 6-7 | The shape's axis: 0 z, 1 y, 2 x, 3 the vector at 28 |
| 8-11, 16, 24-29 | The blocks it has |
| 12, 13 | Turning speed on; a random first angle |
| 14 | Ends by itself |
| 15 | Particles stay with the emitter when it moves |
| 17-18, 19 | A flat piece turns about 0 y, 1 the diagonal; lies in x/z |
| 20 | Looping blocks start at a random phase |
| 21, 22 | Children drawn before the parents; parents not drawn |
| 23 | Drawn from the emitter's own offset (`guess`) |

| Shape | Emitters in the moves' files | Born |
|---|---|---|
| 0 | 689 | at a point |
| 1 | 244 | on a ball |
| 2, 3 | 270, 80 | on a ring, at random; evenly |
| 4 | 17 | in a ball |
| 5 | 32 | on a disc |
| 6, 7 | 120, 9 | on a tube; in it |
| 8, 9 | 6, 1 | on half a ball; in it |

### Blocks

| Bit | Block | Bytes | Fields |
|---|---|---|---|
| 8 | Size | 12 | s16 fx start, middle, end; u8 in, out; u16, bit 0 loops; 2 unused |
| 9 | Colour | 12 | u16 start, end; u8 A, B, C; 1 unused; u16, bit 0 one of the three picked at birth, 1 loops, 2 blends; 2 unused |
| 10 | Alpha | 8 | u16 of three 5-bit values, start, middle, end; u8 spread; u8, bit 0 loops; u8 in, out; 2 unused |
| 11 | Picture | 12 | 8 x u8 texture; u8 how many; u8 length of each; u8, bit 0 one picked at birth, 1 loops; 1 unused |
| 16 | Child | 20 | below |
| 24 | Pull | 8 | 3 x s16 added to the speed each step; 2 unused |
| 25 | Random push | 8 | 3 x s16, the most each way; u16 every so many steps |
| 26 | Magnet | 16 | 3 x s32 a point; s16 fx strength; 2 unused |
| 27 | Orbit | 4 | u16 angle a step; u16 axis, 0 x, 1 y, 2 z |
| 28 | Floor | 8 | s32 y; s16 fx bounce; u16 0 dies there, 1 bounces |
| 29 | Draw together | 16 | 3 x s32 a point; s16 fx share of the way each step; 2 unused |

| Child offset | Type | Field |
|---|---|---|
| 0 | u16 | Bits: 0 the pushes act on it, 1 its size changes, 2 it fades out, 3-4 it takes from the parent nothing, the angle, or the angle and its speed, 5 it stays with the emitter, 6 own colour, 7-8 how drawn |
| 2, 4 | s16 fx | Random speed; end size |
| 6 | u16 | Life |
| 8, 9 | u8 | Share of the parent's speed, of 256; size, (value + 1) / 64 of the parent's now |
| 10 | u16 | Colour |
| 12, 13, 14 | u8 | How many a time; the share of the parent's life, of 256, before the first; steps between |
| 15, 16 | u8 | Texture; bits 0-1, 2-3 repeats, 4, 5 mirrors |

## A texture

| Offset | Type | Field |
|---|---|---|
| 0 | 4 | ` TPS` |
| 4 | u32 | Bits 0-3 the kind, 4-7 and 8-11 the width and height as 8 shifted left, 12-13 repeats across, down, 14-15 mirrors every second repeat, 16 colour 0 is clear, 17 uses another's picture (never set) |
| 8 | u32 | Bytes of the picture, which starts at 32 |
| 12, 16 | u32 | Where its colours start; their bytes |
| 28 | u32 | Bytes of the whole texture |

Kind 1 is 3 bits of alpha over 5 of colour number, and kind 6 is 5 bits of alpha over 3 of colour number, both a byte a
dot. They are all but one: a file of `frontier_particle.narc` has kind 2, 2 bits a dot. Sizes reach 128.

## Where it is on the screen

| What | Confidence | Evidence |
|---|---|---|
| x / 172 dots right of the screen's middle (128, 96), y / 172 up | `confirmed` | `move_pictures.py`: one dot at two places |
| z changes neither the place nor the size | `confirmed` | the same, 10,496 units apart |
| The place of a battler: the table at 0x0223A260, 8 battlers by 12 kinds by 2 columns of x, y, z. A move's emitters use kind 0 of the second column: (-10240, -6400, 64) for the player's and (10240, 3072, -5248) for the foe's in a single battle | `confirmed` | the emitters' places in memory, in Tackle, Scratch, Ember, Growl and Leer |
| In a double battle (-15360, -6272, 64), (13568, 2944, -5248), (-7552, -6912, -1024) and (6912, 4096, -7344) for battlers 0 to 3 | `confirmed` | the emitters' places in memory for 0, 1 and 2, pictures of Tackle and Ember on 3 |

### The eye

`confirmed` from the view and the projection the game had in memory in move 16, by both sides, with the words of its
script changed; `move_pictures_motion_test` holds the numbers.

| | |
|---|---|
| The eye | 4 units (16384) in front of the screen's middle |
| Flat, as every slot starts | 24 dots a unit, at any depth |
| In depth, after 62 SLOT 0 | 96 dots a unit, divided by the units from the eye: the same at the screen. Nothing nearer than one unit |
| Camera 8 | The eye turns to (-6936, -4832, 0) for a move by the player, (9080, 5536, 0) for a foe's. Only 16; a double battle not measured |

A flat piece is a square in the plane of x and y, or of x and z, turned about y or the diagonal the way the clock goes
(`confirmed` by the pictures of 47 and 239; about y `likely`). Only 14, 18, 47, 239 and 430 have them.

### Places and ways

Two tables of overlay 12, read at run time by `apps::readMoveTables`. Rows 0 and 1 are a single battle's player and
foe, 2 to 5 a double battle's battlers 0 to 3, 6 and 7 a contest's.

| Table | In memory | In the overlay | Layout |
|---|---|---|---|
| Places | 0x0223A260 | 0x1A640 | 8 rows by 12 kinds by 2 columns of x, y, z, each an s32; a battle uses the second column |
| Ways | 0x02238FEC | 0x193CC | 8 tables of 0x1B0 bytes, each 6 rows (from) by 6 (to) of x, y, z, each an s32, 4096 for 1; z is halved as it is read |
| Ways of DIRECTION 6 | 0x02238F7C | 0x1935C | 7 records of x, y, z and 0, each an s32: 0 a single battle's player to foe, 3 a double battle's battler 0 to 3, 5 is 2 to 1, 6 is 2 to 3 (`confirmed`); 2 is 0 to 1 (`likely`, by its place and size); 1 and 4 not seen used. The way back is the opposite; z is not halved |

Command 46's third word says where its emitter stands; with 17 the block after it does: `55 6`, then depth, WHO,
START, DIRECTION, BITS and camera. WHO 0 or 2 has the attacker first and the target second, 1 the other way.

| Camera | How the emitter's particles are seen | Confidence |
|---|---|---|
| 0 | From the front: x right, y up | `confirmed` |
| 1 | From 45 degrees to the side and 45 above, without perspective: (x - z) x 0.707 right and y x 0.707 + (x + z) / 2 up, from a point 5.3 dots right of the screen's middle and 5.7 under it. Only 109, 139 and 169 | `confirmed`: a still dot of 109 at ten places, x, y and z each alone and together, each within a dot |
| 4 | Bubble, and a contest's part of three other scripts: flat, from (3638, -12696, 9696) toward the middle | `confirmed` in a battle with move 16's word changed |
| 8 | Turned to the user's side ([the eye](#the-eye)) | `confirmed` |

| Place | Where | Confidence |
|---|---|---|
| 0, 3, 4 | The file's own place, the attacker, the target | `confirmed` |
| 19, 20 | The attacker's and the target's side: in a double battle too, the place of a single battle's Pokémon there | `confirmed` |

| START | Kind of place, by the first and by the second Pokémon |
|---|---|
| 0 | None: (0, 0, 0) |
| 1, 2; 6, 7; 8, 9; 10, 11 | 0; 1; 11; 2 |
| 14, 15; 16, 17; 18, 19; 20, 21 | 3; 4; 5; 6 |
| 22, 23; 24, 25; 26, 27 | 7; 8; 9 |
| 3, 4, 5 | None, 0 and 0, with the offset of a second block |
| 28; 33 | (11488, 0, 0); (-5000, -6000, 0), whoever attacks |
| 30, 31, 32 | In a single battle, by the first: (-11020, -3488) or (10880, 7656); (-5760, -4352) or (9488, -1984); (-4608, -4480) or (7624, 2248) |
| 34 | As 1 |

`confirmed` by one harness run each of Ember with the words of its script changed in memory, in a single battle for
every START, and for 1, 6, 28, 31, 32, 33 and 34 in a double one; 12, 13, 29, 35 and 36 put no emitter to read.

| DIRECTION | The axis an emitter's speed goes along | Confidence |
|---|---|---|
| 0 | The file's | `confirmed` |
| 1 | The way from the first Pokémon to the second, not made one long: in Poison Sting a speed of 3807 along x becomes (3510, 1963, 1423) | `confirmed` for the player's Pokémon and a wild foe, `likely` for the rest of the table |
| 2 | As 1 | `confirmed` in a single battle |
| 4, 5 | As 1, from the first Pokémon's side to the other in a single battle's rows, in a double battle too | 5 `confirmed`; 4 in a single battle only |
| 6, 7 | The records of DIRECTION 6 | `confirmed` but for the records named above |
| 8, 10, 12, 14, 16, 18, 20, each with the next | Tables 0, 1, 3, 5, 2, 6 and 7 of the ways; 1 is table 4. But 10 and 11 have only x from table 1, and y from table 0 | `confirmed` |
| 26 | By the first Pokémon's side: (3776, 2112, 0) from the player's, (-6000, -2200, 0) from the foe's, each within 4 | `confirmed` |
| 24 | By the first Pokémon's side: (2864, 3752, 0) from the player's, (-2945, 1454, 0) from the foe's, each within 4 (Bubble) | `confirmed` in a single battle |
| 3, 22, 25 | Each another way, not understood; 22 is used with a contest's camera | `guess` |
| 23, 27 to 30 | None of its own: toward the viewer | `confirmed` in a single battle |

Each was written into move 40's script in memory, by the player and the foe in a single battle (1 to 30), and by battlers 0 to 3
of a double one (0, 1, 5 to 8, 10, 12, 14, 16, 18, 20 and 26), and its first particle's speed read.

From a Pokémon to itself the way is zero, so its particles have only their speed away from the middle: Howl's bolts stand upright
beside its user (`likely`, by its pictures).

An effect with no speed along its axis is the same with every DIRECTION (Ember). The shape its particles are born on
keeps to the file's axis: Absorb's ring stands across x, and move 131's first particle is born at depth 0 (`confirmed`).

| BITS | The point it sets, if the file has the block | Confidence |
|---|---|---|
| 16 | The magnet's | `confirmed` in Absorb and Giga Drain, by the player and by a foe |
| 4096 | That of draw together | `confirmed` in BubbleBeam and Jump Kick, by the player and by a foe |
| 2 | Not known; move 246 only | |

Each bit has one more block after the others, `55 5`, then what, 0, N, D and 0. Without it the script stands still, as
it does with a bit turned off or on in memory.

| What | The point, less the emitter's place |
|---|---|
| 1 | Move 420 only, whose file has neither block: not seen |
| 2 | The first Pokémon's place; of a magnet z is not lessened: 64 and -5248 in Absorb |
| 3 | The second Pokémon's place |
| 4 | N / D of the second's: 2 / 5 in BubbleBeam |

## A particle's step

One every 2 frames (`confirmed`: Ember's particles in memory). The rest is `likely`.

| Order | What |
|---|---|
| 1 | Its age as 0 to 255 of its life: (65535 / life) x age / 256, whole numbers, at most 255 (`confirmed`, every age of the lives 19 and 28 in Absorb and Giga Drain); or for a looping block (65535 / round) x age / 256, its low 8 bits, with the round at 72: at a round's end it is 255, and not 0 again (`confirmed`, the colours at every age with the rounds 5 and 6, Swallow and Swift) |
| 2 | Size: start to middle until `in`, held until `out`, then to the end, in straight lines; the last is end + (middle - end) x (255 - age) / (255 - `out`) (`confirmed`, the same two moves). Alpha: the same, times (255 - spread x a new random number each step) / 256 (`confirmed`, Jump Kick: 8, 25 and 16). Colour: start until A, to the emitter's own by B, to the end by C; without the blend bit it jumps. Picture: the first whose number x length is over the age |
| 3 | The pushes, in the blocks' order, onto a sum; orbit, floor and draw together change the place itself |
| 4 | The angle turns; speed x (384 + air) / 512, rounded down, then + the sum; place + speed (`confirmed`, Eruption's rocks) |
| 5 | Its children, if it is old enough |
| 6 | Age + 1; over its life it is gone |

| Birth | |
|---|---|
| When | On each step of the emitter's count the burst step divides, while the count is under its emitting steps |
| How many | The whole part of the burst; the rest is kept for the next |
| Room | 200 particles and 20 emitters a slot |
| Speed | Direction from the middle x (36) + the vector at 28 x (40), or DIRECTION's in its place; from the middle itself a random direction, which on a tube is across its axis (`confirmed`, Ember) |
| Child | The air slows it as it does a particle, from its first step on (`confirmed`, Eruption's smoke: 609 values of speed and place in memory). It takes its first step in the step it is born in: one of a single step is seen at its parent only (`confirmed`, Absorb), though the emitter lasts a step longer (moves 33 and 84). F = 256 x its age before the step / life: its size is end + (4096 - end) x (255 - F) / 255, its alpha 31 x (255 - F) / 255, whole numbers, where its bits ask for them (`confirmed`, the ten ages of 117's). So one of a single step is seen whole |
| Spread S | Size and speeds x (255 + S - 2S x r) / 256 (`confirmed` for a size with no spread: 4080 for 4096), life x (1 - S/256 x r), r new each time. A particle with no spread lives the steps at 62 (`confirmed`, Ember) |

| Drawing | |
|---|---|
| Size | A square of twice the size; 24 dots are a unit of 4096 (`confirmed`, [the eye](#the-eye)) |
| Along its way | Its height lies along its speed on the screen, and its angle is not used |
| Colour | The particle's x the emitter's tint x the picture's; no light; blended by the picture's alpha x its own |
| Order | The newest first within an emitter, the last emitter started first |
| Layer | The particles, the Pokémon and their shadows are on the 3D layer, the background and the platforms are not. On an empty dot of the layer a particle's colour is taken unmixed and its alpha kept; the next is mixed by its own alpha, and the dot's alpha is the larger of the two. Then the layer is mixed over the background by that alpha. So particles over each other add up over a Pokémon only (`confirmed`, Dragon Pulse) |

Evidence for the layer, in Dragon Pulse: each particle has a polygon ID of its own, the last one's + 1, and no bit to
write its depth, so neither keeps one from another. With the 3D layer's clear colour (0x04000350) written solid, alpha
31, before each frame, the bubbles of the beam add up to a smooth cone; with it as the game has it, alpha 0, each
one's edge is seen.

Evidence for the vector at 28 (`confirmed`), in Swallow's two rising emitters, each changed in memory before it starts:

| Changed | The bubbles |
|---|---|
| Nothing: axis bits 0, the vector up | rise, from places side by side |
| The vector, to the right | go to the right |
| The axis bits, to 2 | rise as before, all from one column: the ring they are born on is seen from its edge |

Of the moves' 1,468 emitters 692 have a speed along the vector, and in 568 of them it is not the shape's axis.

The random numbers are the effects' own, at 0x021C3A38: x 0x5EEDF715 + 0x1B0CB173. They are apart from the battle's
([rng.md](rng.md)), so a picture may differ from the game's with no effect on play.
