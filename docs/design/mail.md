# Mail and the PC's mailbox

Command 435 ([script-commands/400-499.md](../re/script-commands/400-499.md)) opens the player's PC's mailbox. A letter's
bytes are in [saves.md](../re/saves.md#the-mailbox). `tools/harness/mail_mailbox.py` runs it from a real PC.

| Part | Files |
|---|---|
| A letter's fields | `src/formats/mail.*` |
| What ERASE and GIVE do | `src/sim/mailbox.*`, `src/apps/play_mail.cpp` |
| The screen: stages, keys, mouse | `src/apps/mailbox_menu.*` |
| The pictures | `src/apps/mailbox_view.*` |
| Tests | `tests/mailbox_test.cpp`, `tests/play_mail_test.cpp` |

The records and the letters given are in the saved script state (`ScriptState::mailbox`, `letters`), so a rewind takes
them back. Play writes both into the save.

## What it does

Entries are bank 408's of `msgdata/pl_msg.narc`, unless another bank is named.

| Choice | Effect | Confidence |
|---|---|---|
| A on a letter | Asks what to do with it (entry 6), with READ, ERASE, GIVE, CANCEL; no key works until the question is out | `confirmed` |
| READ | The letter, until A or B; nothing changes | `confirmed` |
| ERASE, NO | Nothing changes | `likely` |
| ERASE, YES | Entry 8, a second question: whether a Pokémon gets the paper; the save is still as before | `confirmed` |
| then NO | One paper goes to the bag and the record is emptied; with no room for it the paper is lost | `confirmed` |
| then YES | The party screen, then a new letter on the same paper: **not made** (O305); play does as for NO | seen in a scratch run |
| GIVE, a member with empty hands | It holds the letter and its paper; the record is emptied, the bag stays | `confirmed` |
| GIVE, a member with an item | Refused (bank 453 entry 128), then as for B | `confirmed` |
| GIVE, an egg | The buzzer, 0x5F2, and the party screen stays | `likely` |
| GIVE, B | Entry 11, then the list; nothing changes | `confirmed` |
| B on the list, or CANCEL | The script goes on 6 frames after the sound | `confirmed` |

- The papers are items 137 to 148 in the kinds' order (`confirmed`: the game's table).
- An emptied record keeps its place: the other letters do not move up (`confirmed`).
- A letter that a Pokémon holds is the record's 0x38 bytes at battle value + 0x14 of its party entry (`confirmed`).
- In play a member's letter goes when its held item changes: the save then has the empty record there. So the same
  paper given again has no words, until there is a screen to write them (O305). What the game leaves is not measured.
- A record of zeros alone is not a letter for play: a save made by play from a new game can have them here.

## The pictures

| Part | Place | Art |
|---|---|---|
| Title | window at tile (1, 1), 9 x 2; text at x 10 | bank 408 entry 0 |
| List | window at tile (19, 1), 12 x 16; seven rows, 17 pixels apart from y 14; text at x 162, cursor at 153 | names in the window's colours 7 and 8 (a boy) or 3 and 4 (a girl) |
| Scroll arrows | (200, 10) and (200, 138), while rows are left that way | `graphic/fld_comact.narc` |
| A letter's menu | window at tile (1, 1), 14 x 8; rows 17 pixels apart from y 8; text at x 18, cursor at 9 | entries 1 to 4 |
| Paper | the whole screen | `graphic/mail_gra.narc` members kind (colours), 12 + kind (tiles), 24 + kind (screen) |
| Phrases | (24, 24), (24, 64), (24, 104); a second line 16 lower | colours 1 and 2 of the paper's second palette row |
| Writer's name | (168, 162) | the same |
| Icons | 32 x 32, their left at 112, 72 and 32, top at 144 | `pl_poke_icon.narc` by the icon's number, colour row by bits 12 to 15 |

The list keeps two rows under the cursor on the way down (`confirmed`), and over it on the way up (`likely`). It does not
wrap.

| Compared with the game, on the same letters | Pixels that differ |
|---|---|
| A letter on each of the twelve papers, the whole screen | 0 |
| The list with CANCEL below, and a letter's menu with its question, where our picture covers the field | 0 |
| ERASE's questions | only the page arrow, caught at another point of its blink, and YES/NO, which the comparison left out |

The comparison was a scratch run, not kept: the pictures are the game's. GIVE's party screen was not compared.

READ fades out in six steps of two frames, is black for 37 frames, and shows the letter at once. After the press it goes
black 13 frames later, stays so for 101, and fades in. Those are the game's times for loading; play keeps them. GIVE uses
the same fades (`guess`: its own were not measured).

## Keys, gamepad and mouse

Keys and gamepad as in the game. The mouse is ours: moving over a row puts the cursor there, a click takes it, and a
click goes on from a message or a letter. The mouse does not scroll the list.

## Not made or not verified

- Writing a letter: ERASE's second YES, and GIVE on a Mail in the bag (O305).
- The party screen's MAIL entry: reading and taking a letter from its holder (O49).
- The Day Care does not keep a letter given in play (O213).
- Icons of the special forms show the number the letter has, without its form bits.
